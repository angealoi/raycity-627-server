"""Expose verified Korean track data under the names read by the local RaceAgent."""

import hashlib
import json
import os
from pathlib import Path
import sys
from tempfile import NamedTemporaryFile
import xml.etree.ElementTree as ET

RUN = Path(__file__).resolve().parent
RACE = RUN / "server/Agent/Race"
REFERENCE = RUN.parent / "590/590SERVER/Game/Agent/Race"
KR_TRACKS = RUN.parent / "627-original-analysis/resources/extracted/Data/track/track.jmd"
FILES = ("track", "track_n1", *(f"track_b{i}" for i in range(1, 6)), *(f"track_f{i}" for i in range(1, 7)))


def align_main_track_metadata(root):
    client_root = ET.parse(KR_TRACKS / "track.xml").getroot()
    client_tracks = client_root.findall("track")
    by_id = {int(track.attrib["id"]): track for track in client_tracks}
    server_tracks = root.findall("track")
    if client_root.tag != "tracklist" or not by_id or len(by_id) != len(client_tracks):
        raise ValueError("Invalid 627 track catalog")
    if by_id.keys() - {int(track.attrib["id"]) for track in server_tracks}:
        raise ValueError("The copied RaceAgent is missing 627 track IDs")

    changes = []
    for track in server_tracks:
        track_id = int(track.attrib["id"])
        client_track = by_id.get(track_id)
        if client_track is None:
            continue
        if track.attrib["filename"].casefold() != client_track.attrib["filename"].casefold():
            raise ValueError(f"Track {track_id} maps to a different route")
        for name in ("released", "velocity"):
            previous = track.get(name)
            expected = client_track.get(name)
            if previous == expected:
                continue
            if expected is None:
                track.attrib.pop(name, None)
            else:
                int(expected)
                track.set(name, expected)
            changes.append({"track_id": track_id, "attribute": name, "before": previous, "client_627": expected})
    return changes


def match_main_track_catalog(root):
    client_tracks = {int(track.attrib["id"]): track for track in ET.parse(KR_TRACKS / "track.xml").getroot()}
    excluded_ids = []
    for track in root.findall("track"):
        track_id = int(track.attrib["id"])
        client_track = client_tracks.get(track_id)
        if client_track is None:
            excluded_ids.append(track_id)
            root.remove(track)
        else:
            # Match the 627 resource name exactly while preserving the server's track options.
            track.set("filename", client_track.attrib["filename"])
    return sorted(excluded_ids)


def main():
    report = (RUN / sys.argv[1] / "race-kr-files.json").resolve()
    if report.parent.parent != RUN or not report.parent.is_dir():
        raise ValueError("Expected a local attempt directory")
    rows = []
    for name in FILES:
        source = RACE / f"{name}@sg.xml"
        data = source.read_bytes()
        original = REFERENCE / source.name
        if data != original.read_bytes():
            raise ValueError(f"Unexpected contents of the copied {source.name}")
        root = ET.fromstring(data)
        tracks = root.findall("track")
        ids = {int(track.attrib["id"]) for track in tracks}
        if root.tag != "tracklist" or not tracks or len(ids) != len(tracks):
            raise ValueError(f"Bad track list in {source.name}")
        if any(not track.get("filename") or not any("\uac00" <= char <= "\ud7a3" for char in track.get("name", ""))
               for track in tracks):
            raise ValueError(f"Missing map or Korean track name in {source.name}")
        changes = align_main_track_metadata(root) if name == "track" else []
        previous_install = ET.tostring(root, encoding="utf-16", xml_declaration=True) if changes else data
        excluded = match_main_track_catalog(root) if name == "track" else []
        installed = ET.tostring(root, encoding="utf-16", xml_declaration=True) if name == "track" else previous_install
        target = RACE / f"{name}@kr.xml"
        current = target.read_bytes() if target.exists() else None
        if current is not None and current not in (data, previous_install, installed):
            raise FileExistsError(f"An independent Korean track list already exists for {name}")
        rows.append((source, target, current, installed, len(ids) - len(excluded), changes, excluded))
    for _, target, current, installed, _, _, _ in rows:
        if current == installed:
            continue
        with NamedTemporaryFile(dir=target.parent, delete=False) as output:
            pending = Path(output.name)
            output.write(installed)
        try:
            os.replace(pending, target)
        finally:
            pending.unlink(missing_ok=True)
    report.write_text(json.dumps([{
        "reference": str(REFERENCE / source.name),
        "installed": str(target),
        "tracks": tracks,
        "sha256": hashlib.sha256(installed).hexdigest(),
        "metadata_627": changes,
        "excluded_server_only_ids": excluded,
    } for source, target, _, installed, tracks, changes, excluded in rows], indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
