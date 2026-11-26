#!/usr/bin/env python3
"""make_patched.py - build patched\\<name>.exe for the stage-0 DLLs from the server copies (read-only) and
write patched\\hashes.json. Refuses to overwrite existing patched files unless --force.

  python tools\\make_patched.py [--force]

Originals are located under WORK\\server\\ (read only). Their sha256 must equal the known original builds
(same as 580server\\ and raycity-627-server\\server\\), otherwise nothing is written.
"""
import datetime
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pe_add_import as pai  # noqa: E402

NATIVE = os.path.dirname(HERE)
WORK = os.path.dirname(NATIVE)

TARGETS = [
    # name, original (relative to WORK), dll, expected original sha256
    ("GameServer", r"server\GameServer\GameServer.exe", "rc627gs.dll",
     "b92aadda01e59039ea66f0120c71350c9e916ad988883cfb02be40b7de3431ce"),
    ("RaceAgent", r"server\Agent\Race\RaceAgent.exe", "rc627ra.dll",
     "80906b3b30b7c797feca8814faf8d312f94d4480c4d1a913c160924c47c1c410"),
    ("AuctionAgent", r"server\Agent\Auction\AuctionAgent.exe", "rc627aa.dll",
     "bf9794b283b449e908eb6f6152cbdb1fe222d82a90da0e901a2ca350d00f2e1a"),
]
FUNC = "rc627_anchor"


def main():
    force = "--force" in sys.argv
    outdir = os.path.join(NATIVE, "patched")
    os.makedirs(outdir, exist_ok=True)
    result = {"generated": datetime.datetime.now().isoformat(timespec="seconds"), "import_function": FUNC, "files": {}}
    built = {}
    for name, rel, dll, want in TARGETS:
        src = os.path.join(WORK, rel)
        dst = os.path.join(outdir, name + ".exe")
        data = open(src, "rb").read()
        if pai.sha256(data) != want:
            print("ERROR: %s sha256 %s is not the known original" % (src, pai.sha256(data)), file=sys.stderr)
            return 2
        if os.path.exists(dst) and not force:
            print("ERROR: %s exists (use --force)" % dst, file=sys.stderr)
            return 2
        out = pai.build_patch(data, dll, FUNC, want)
        problems, info = pai.verify(data, out, dll, FUNC)
        if problems:
            print("ERROR: verify failed for %s: %s" % (name, problems), file=sys.stderr)
            return 2
        built[name] = (dst, out)
        result["files"][name] = {
            "dll": dll,
            "original_source": rel.replace("\\", "/"),
            "original_sha256": want,
            "original_size": len(data),
            "patched_sha256": pai.sha256(out),
            "patched_size": len(out),
        }
    for name, (dst, out) in built.items():
        with open(dst, "wb") as f:
            f.write(out)
        print("wrote %s sha256 %s" % (dst, result["files"][name]["patched_sha256"]))
    with open(os.path.join(outdir, "hashes.json"), "w", encoding="utf-8") as f:
        json.dump(result, f, indent=2)
        f.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
