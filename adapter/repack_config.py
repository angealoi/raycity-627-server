"""Repack Raycity.0m: report config, optionally clear nprotect, keep channels."""
import struct, sys, zlib, shutil, json
from pathlib import Path

TOOLS = Path(r"C:\Users\sadisty\Downloads\DEV\ray\627-original-analysis\tools")
sys.path.insert(0, str(TOOLS))
from decode_resources import binary_xml, decode_wrapper


def xml_string(value):
    raw = (value or "").encode("utf-16-le")
    return struct.pack("<I", len(raw) // 2) + raw


def encode_node(node):
    attrs = b"".join(xml_string(k) + xml_string(v) for k, v in node.attrib.items())
    return (xml_string(node.tag) + xml_string(node.text)
            + struct.pack("<I", len(node.attrib)) + attrs
            + struct.pack("<I", len(node)) + b"".join(map(encode_node, node)))


def load(path):
    blob = Path(path).read_bytes()
    raw, flag, _ = decode_wrapper(blob, 8)
    node, extent = binary_xml(raw, 14)
    assert flag == 1 and extent == len(raw) - 14, (flag, extent, len(raw))
    return blob, raw, node


def save(path, blob, raw, node):
    payload = raw[:14] + encode_node(node)
    wrapper = b"\x53\x01" + struct.pack("<II", zlib.adler32(payload, 0), len(payload)) + zlib.compress(payload, 9)
    out = blob[:4] + struct.pack("<I", len(wrapper)) + wrapper
    assert decode_wrapper(out, 8)[0] == payload
    Path(path).write_bytes(out)
    return len(out)


def main():
    src = Path(sys.argv[1])
    mode = sys.argv[2] if len(sys.argv) > 2 else "report"
    blob, raw, node = load(src)
    info = {
        "file": str(src),
        "size": len(blob),
        "nprotect": node.get("nprotect"),
        "channels": [(c.get("name"), c.get("ip"), c.get("port")) for c in node.iter("channel")],
        "hosturl_attrs": {k: v for k, v in node.attrib.items() if k.lower().endswith("hosturl")},
        "http_attrs": {k: v for k, v in node.attrib.items() if str(v).lower().startswith("http")},
    }
    print(json.dumps(info, ensure_ascii=False, indent=1))
    if mode == "noguard":
        backup = src.with_suffix(".0m.bak")
        if not backup.exists():
            shutil.copy2(src, backup)
        if "nprotect" in node.attrib:
            node.set("nprotect", "")
        size = save(src, blob, raw, node)
        blob2, raw2, node2 = load(src)
        print(json.dumps({"repacked": str(src), "size": size,
                          "nprotect_after": node2.get("nprotect"),
                          "channels_after": [(c.get("ip"), c.get("port")) for c in node2.iter("channel")][:3]},
                         ensure_ascii=False, indent=1))


if __name__ == "__main__":
    main()
