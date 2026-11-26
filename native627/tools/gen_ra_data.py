"""RaceAgent data files for the 627 KR client: what the server folder lacks, and the files that can be made mechanically.

usage: python tools\\gen_ra_data.py [--client-tracks DIR] [--server DIR] [--out DIR] [--country kr]

Reads (never writes):
  --client-tracks  the XML members of the 627 KR client's track\\track.jmd, already extracted
                   (default: analysis-v2\\_work\\cl-data-jmd\\m627\\track\\track.jmd)
  --server         the RaceAgent folder to compare with (default: ..\\server\\Agent\\Race)
Writes only below --out (default: dist\\ra-data): the generated files and report.txt. Placing them in the server
folder is the integrator's step.

What RaceAgent opens and how (analysis-v2 10-server580\\RaceAgent\\files\\files.csv, 627-requirements.md):
  every read tries <stem>@<cc>.<ext> first and <stem>.<ext> second; cc = the Center's countryCode (kr by default)
  track lists    track, track_n1, track_b1..b5, track_f1..f6  (.xml, start-up; a track with id 0, an empty name or
                 groupid 0 fails the start; a room started on a track id the list lacks ends the process)
  start-up       config.xml, channel.xml, damage.xml, matchConfig.xml, Data\\script\\race.xml + its Lua modules,
                 Data\\road_*.bin
  on schedule    the match templates the Center's event.xml names: match.xml, matchtour.xml, match_guildBattle.xml,
                 match_zone.xml
Generated:
  <track list>@<cc>.xml   byte copies of the client's members (the client and the server then agree on ids, lengths
                          and checkpoint counts)
  match@<cc>.xml, matchtour@<cc>.xml   byte copies of match@sg.xml / matchtour@sg.xml when the folder has neither
                          the @<cc> nor the plain name (the 580 package only ships the @sg names)
"""
import argparse
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
WORK = ROOT.parent
RAY = WORK.parent

TRACK_STEMS = (["track", "track_n1"] + ["track_b%d" % i for i in range(1, 6)] + ["track_f%d" % i for i in range(1, 7)])
STARTUP_FILES = ["config.xml", "channel.xml", "damage.xml", "matchConfig.xml"]
OPTIONAL_FILES = ["matchSetting.xml", "ZoneAgitPortals.xml", "ZoneMasterAdv.xml"]
MATCH_TEMPLATES = ["match", "matchtour", "match_guildBattle", "match_zone"]
DATA_FILES = ["Data/road_kr.bin", "Data/road_n1.bin", "Data/road_dist_kr.bin", "Data/road_dist_n1.bin",
              "Data/script/race.xml"]
FOLDERS = ["rank", "matchLog", "log"]


def load(path):
    data = path.read_bytes()
    if data[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return data.decode("utf-16")
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        return data.decode("cp949", "replace")


def attributes(text):
    return dict(re.findall(r"([\w.]+)\s*=\s*['\"]([^'\"]*)['\"]", text))


def tracks_of(path):
    """[(id, attributes)] of a track list file."""
    result = []
    for m in re.finditer(r"<track\s([^>]*?)/?>", load(path)):
        a = attributes(m.group(1))
        result.append((int(a.get("id", "0") or 0), a))
    return result


def track_problems(stem, tracks):
    """The rules of RaceAgent's track loader 0x40CEB0 plus the checkpoint count the client compares."""
    problems = []
    seen = set()
    for track_id, a in tracks:
        tag = "%s id %s" % (stem, a.get("id"))
        if track_id == 0 or not a.get("name") or int(a.get("groupid", "0") or 0) == 0:
            problems.append("%s: id 0, empty name or groupid 0 (RaceAgent refuses to start)" % tag)
        if track_id in seen:
            problems.append("%s: listed twice" % tag)
        seen.add(track_id)
        cdist = [x for x in re.split(r"[\s,]+", a.get("cdist", "").strip()) if x]
        if "ccnt" in a and int(a["ccnt"] or 0) != len(cdist):
            problems.append("%s: ccnt %s but %d cdist values" % (tag, a["ccnt"], len(cdist)))
    return problems


def opened(server, stem, ext, country):
    """The file RaceAgent would open for <stem>.<ext>, or None."""
    for name in ("%s@%s.%s" % (stem, country, ext), "%s.%s" % (stem, ext)):
        if (server / name).is_file():
            return server / name
    return None


def find_case_insensitive(server, relative):
    current = server
    for part in relative.split("/"):
        if not current.is_dir():
            return None
        matches = [p for p in current.iterdir() if p.name.lower() == part.lower()]
        if not matches:
            return None
        current = matches[0]
    return current


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--client-tracks", type=Path,
                        default=RAY / "analysis-v2" / "_work" / "cl-data-jmd" / "m627" / "track" / "track.jmd")
    parser.add_argument("--server", type=Path, default=WORK / "server" / "Agent" / "Race")
    parser.add_argument("--out", type=Path, default=ROOT / "dist" / "ra-data")
    parser.add_argument("--country", default="kr")
    args = parser.parse_args()
    cc = args.country.lower()
    server = args.server
    out = args.out.resolve()
    if server.resolve() == out or server.resolve() in out.parents:
        sys.exit("--out must not be inside the server folder")
    if not args.client_tracks.is_dir():
        sys.exit("client track members not found: %s" % args.client_tracks)
    out.mkdir(parents=True, exist_ok=True)

    lines = []
    lacking = []   # things the server folder lacks or has wrong
    generated = []

    def say(text=""):
        lines.append(text)

    say("RaceAgent data files for the 627 KR client")
    say("client track members: %s" % args.client_tracks)
    say("server folder (read only): %s" % server)
    say("country code: %s" % cc)
    say()
    say("== track lists ==")
    client_ids = {}
    total_client = 0
    for stem in TRACK_STEMS:
        source = args.client_tracks / (stem + ".xml")
        if not source.is_file():
            say("%-10s client member missing: nothing generated" % stem)
            lacking.append("%s: the client's %s.xml was not found, cannot compare" % (stem, stem))
            continue
        tracks = tracks_of(source)
        ids = {i for i, _ in tracks}
        client_ids[stem] = ids
        total_client += len(ids)
        problems = track_problems(stem, tracks)
        target = out / ("%s@%s.xml" % (stem, cc))
        if problems:
            say("%-10s client member has %d problem(s), NOT generated:" % (stem, len(problems)))
            for p in problems:
                say("             " + p)
            lacking.append("%s: the client's list breaks a loader rule (%s)" % (stem, problems[0]))
            continue
        shutil.copyfile(source, target)
        generated.append(target.name)
        have = opened(server, stem, "xml", cc)
        if have is None:
            say("%-10s client %3d tracks | server: no %s@%s.xml and no %s.xml" % (stem, len(ids), stem, cc, stem))
            lacking.append("%s@%s.xml (or %s.xml) is missing: RaceAgent loads no track of this list" % (stem, cc, stem))
            continue
        server_tracks = tracks_of(have)
        server_ids = {i for i, _ in server_tracks}
        same_bytes = have.read_bytes() == source.read_bytes()
        only_client = sorted(ids - server_ids)
        only_server = sorted(server_ids - ids)
        differing = []
        by_id = dict(server_tracks)
        for track_id, a in tracks:
            b = by_id.get(track_id)
            if b is None:
                continue
            for key in ("length", "ccnt", "cdist", "groupid"):
                if a.get(key) != b.get(key):
                    differing.append("%d.%s" % (track_id, key))
        say("%-10s client %3d tracks | server opens %s: %3d tracks, %s" % (
            stem, len(ids), have.name, len(server_ids),
            "byte identical" if same_bytes else "only in client %d, only in server %d, differing fields %d" % (
                len(only_client), len(only_server), len(differing))))
        if only_client:
            say("             ids only in the client: %s" % only_client)
            lacking.append("%s: %d track id(s) of the client are not in %s: %s (starting a room on one ends RaceAgent)"
                           % (stem, len(only_client), have.name, only_client))
        if differing:
            say("             length / ccnt / cdist / groupid differ: %s" % differing[:40])
            lacking.append("%s: %d field(s) differ from the client in %s (checkpoint or speed checks can fail)"
                           % (stem, len(differing), have.name))
        problems = track_problems(stem, server_tracks)
        for p in problems:
            say("             server file: " + p)
            lacking.append("server " + p)
    say("client track ids in total: %d" % total_client)
    say()

    say("== files RaceAgent needs at start-up ==")
    for name in STARTUP_FILES:
        stem, ext = name.rsplit(".", 1)
        have = opened(server, stem, ext, cc) or find_case_insensitive(server, name)
        say("%-24s %s" % (name, have.name if have else "MISSING"))
        if not have:
            lacking.append("%s is missing (start-up fails)" % name)
    for relative in DATA_FILES:
        have = find_case_insensitive(server, relative)
        say("%-24s %s" % (relative, "present" if have else "MISSING"))
        if not have:
            lacking.append("%s is missing" % relative)
    for name in OPTIONAL_FILES:
        have = find_case_insensitive(server, name)
        say("%-24s %s" % (name, "present" if have else "absent (optional)"))
    for name in FOLDERS:
        have = find_case_insensitive(server, name)
        say("%-24s %s" % (name + "\\", "present" if have else "absent"))
        if not have and name != "log":
            lacking.append("folder %s\\ is absent (rank / match schedule records are not kept)" % name)
    say()

    say("== match templates (opened when the Center's event.xml schedules them) ==")
    channel_ids = set()
    channel_file = opened(server, "channel", "xml", cc)
    if channel_file:
        for m in re.finditer(r"<channel\s([^>]*?)/?>", load(channel_file), re.I):
            a = attributes(m.group(1))
            if "id" in a:
                channel_ids.add(a["id"])
    say("channel.xml ids: %s" % sorted(channel_ids))
    n1_names = [a.get("filename", "") for _, a in tracks_of(args.client_tracks / "track_n1.xml")] \
        if (args.client_tracks / "track_n1.xml").is_file() else []
    for stem in MATCH_TEMPLATES:
        have = opened(server, stem, "xml", cc)
        if have is None:
            source = server / ("%s@sg.xml" % stem)
            if source.is_file():
                target = out / ("%s@%s.xml" % (stem, cc))
                shutil.copyfile(source, target)
                generated.append(target.name)
                say("%-18s MISSING as %s@%s.xml / %s.xml; generated %s from %s" % (
                    stem, stem, cc, stem, target.name, source.name))
                lacking.append("%s@%s.xml (or %s.xml) is missing: only %s exists, which country code %s never opens"
                               % (stem, cc, stem, source.name, cc))
                have = source
            else:
                say("%-18s MISSING (no @sg source either)" % stem)
                lacking.append("%s.xml is missing" % stem)
                continue
        else:
            say("%-18s %s" % (stem, have.name))
        text = load(have)
        used = sorted(set(re.findall(r"channelId\s*=\s*['\"](\d+)['\"]", text)))
        missing_channels = [c for c in used if c not in channel_ids]
        if missing_channels:
            say("                   channelId %s not defined in channel.xml" % missing_channels)
            lacking.append("%s: channelId %s is not defined in channel.xml (the room may not be created)"
                           % (have.name, missing_channels))
        for m in re.finditer(r"<track_auto\s([^>]*?)/?>", text):
            a = attributes(m.group(1))
            prefix, wanted = a.get("prefix", ""), int(a.get("n", "0") or 0)
            available = sum(1 for name in n1_names if name.startswith(prefix))
            if available < wanted:
                note = "%s: track_auto prefix %s wants %d tracks, the 627 n1 list has %d" % (
                    have.name, prefix, wanted, available)
                if note not in lacking:
                    say("                   " + note)
                    lacking.append(note)
    say()

    say("== generated in %s ==" % out)
    for name in generated:
        say("  " + name)
    say()
    say("== what the server folder lacks (%d) ==" % len(lacking))
    for item in lacking:
        say("  - " + item)
    if not lacking:
        say("  nothing")
    (out / "report.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    sys.stdout.reconfigure(encoding="utf-8")
    print("\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
