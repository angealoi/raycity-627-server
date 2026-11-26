"""Golden cases for the channel list timeEnvironment conversion.

Reference: time_change627_wire.encode_channel_time (unmodified, imported from the work folder). Only the payload
transform is compared (the native side inflates/deflates with the server's own zlib); the container is built here with
Python's zlib so the reference runs end to end. Output: cases_channel.tsv next to this script.

Line format (tab separated): channel  case  inputHex  status  payload
  inputHex = one byte phase + the plain (inflated) binary XML payload
  status   = ok -> payload = transformed plain payload (hex);  error -> payload = Python's message (not compared)
"""
import sys
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path
from struct import pack

HERE = Path(__file__).resolve().parent
WORK = HERE.parents[2]
sys.path.insert(0, str(WORK))
from time_change627_wire import encode_channel_time  # noqa: E402
from repack_config import decode_wrapper, encode_node  # noqa: E402


def wrapper(payload, flag=1):
    return b"\x53" + bytes([flag]) + pack("<II", zlib.adler32(payload, 0), len(payload)) + zlib.compress(payload, 9)


def tree(channels_per_server=(2, 3), extra_attr=False, root_tag="serverlist", text="", dup=False):
    root = ET.Element(root_tag, {"version": "1"})
    for s, count in enumerate(channels_per_server):
        server = ET.SubElement(root, "server", {"name": f"server{s}", "id": str(s)})
        server.text = text or None
        for c in range(count):
            attrs = {"name": f"ch{s}{c}", "ip": f"10.0.{s}.{c}", "port": str(7000 + c)}
            if extra_attr:
                attrs["timeEnvironment"] = "9"
                attrs["z"] = "last"
            channel = ET.SubElement(server, "channel", attrs)
            ET.SubElement(channel, "note").text = "한글 é"
    ET.SubElement(root, "other", {"a": "b"})
    return root


def raw_dup():
    """Hand-built tree with a duplicate attribute key on the channel (dict() keeps the first position, last value)."""
    def s(v):
        b = v.encode("utf-16-le")
        return pack("<I", len(b) // 2) + b
    channel = s("channel") + s("") + pack("<I", 3) + s("a") + s("1") + s("b") + s("2") + s("a") + s("3") + pack("<I", 0)
    server = s("server") + s("") + pack("<I", 0) + pack("<I", 1) + channel
    return s("serverlist") + s("") + pack("<I", 0) + pack("<I", 1) + server


cases = []


def add(name, phase, payload):
    cases.append((name, phase, payload))


base = encode_node(tree())
for phase in (1, 2, 3, 4):
    add(f"base-phase{phase}", phase, base)
add("phase0", 0, base)
add("phase5", 5, base)
add("existing-attr", 3, encode_node(tree(extra_attr=True)))
add("one-channel", 2, encode_node(tree((1,))))
add("text-on-server", 4, encode_node(tree(text="hello")))
add("no-channels", 1, encode_node(tree((0, 0))))
add("wrong-root", 1, encode_node(tree(root_tag="other")))
add("dup-attr", 2, raw_dup())
add("trailing-byte", 1, base + b"\x00")
add("empty", 1, b"")
for n in range(0, 400, 7):
    add(f"prefix{n}", 2, base[:n])
big = encode_node(tree((8,) * 6))
add("big", 3, big)

lines = []
for name, phase, payload in cases:
    try:
        # phases outside 1..4 are rejected before the wrapper is read; encode_channel_time checks them first
        out = encode_channel_time(wrapper(payload), phase)
        got = decode_wrapper(out, 0)[0]
        lines.append("\t".join(["channel", name, (bytes([phase]) + payload).hex(), "ok", got.hex()]))
    except Exception as error:  # reference rejected it: the native side must reject it too
        lines.append("\t".join(["channel", name, (bytes([phase]) + payload).hex(), "error", type(error).__name__]))
(HERE / "cases_channel.tsv").write_text("\n".join(lines) + "\n", encoding="ascii")
print(len(lines), "cases;", sum(1 for line in lines if line.split("\t")[3] == "ok"), "ok")
