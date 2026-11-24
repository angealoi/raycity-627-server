"""Convert the server's data08 cache to the Korean client's stock format."""

import hashlib
import struct
import sys
from pathlib import Path
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "627-original-analysis/tools"))
from decode_resources import decode_wrapper, wrapper_mask
from export_db_seeds import Reader
from export_remaining_caches import stocks

LEGACY_SLOTS = 42
KR_SLOTS = 48
EMPTY_KR_SLOTS = bytes((KR_SLOTS - LEGACY_SLOTS) * 4)
KR_REFERENCE = Path(__file__).resolve().parent.parent / "627 original clients/RayCity/DataSub/data08.0m"
KR_REFERENCE_SHA256 = "7d994231fa7973f146864b9be92043c83c2c2e3ed72fabd6337e3b70cae64fc9"


def decode_stock(payload, equipment_slots, on_equipment_end=None):
    reader = Reader(payload)
    rows = stocks(reader, equipment_slots=equipment_slots, on_equipment_end=on_equipment_end)
    reader.check_end()
    return rows


def reference_stock_preview():
    """Load the immutable KR catalog for local display validation."""
    encoded = KR_REFERENCE.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != KR_REFERENCE_SHA256:
        raise ValueError("Unexpected 627 stock archive")
    size, = struct.unpack_from("<I", encoded)
    wire = encoded[4:]
    if size != len(wire):
        raise ValueError("627 stock archive length prefix does not match")
    decoded = decode_stock(decode_wrapper(wire, 0)[0], KR_SLOTS)
    counts = {key: len(decoded[key]) for key in ("stock_index", "car_refs", "groups", "offers")}
    if counts != {"stock_index": 7244, "car_refs": 196, "groups": 262, "offers": 56}:
        raise ValueError("Unexpected 627 stock catalog dimensions")
    return wire, {**counts, "catalog": "627-reference"}


def convert_stock(wire):
    """Accept one native compressed cache (the disk length prefix is separate)."""
    source, wrapper, _ = decode_wrapper(wire, 0)
    insertions = []
    legacy = decode_stock(source, LEGACY_SLOTS, insertions.append)
    parts = []
    previous = 0
    for offset in insertions:
        parts.extend((source[previous:offset], EMPTY_KR_SLOTS))
        previous = offset
    parts.append(source[previous:])
    target = b"".join(parts)

    # The independent KR read must consume the entire cache while preserving
    # every existing product, group, offer, variation and object reference.
    decoded = decode_stock(target, KR_SLOTS)
    for item in legacy["objects"].values():
        if item["class"] == "StockCarDef":
            for variant in item["record"]["variations"]:
                values = variant["values"]
                variant["values"] = (*values[:-1], *((0,) * (KR_SLOTS - LEGACY_SLOTS)), values[-1])
    if decoded != legacy:
        raise ValueError("Stock data changed outside the six empty equipment slots")

    checksum = zlib.adler32(target, 0)
    data = zlib.compress(target, level=9) if wrapper & 1 else target
    header = struct.pack("<BBI", 0x53, wrapper, checksum)
    if wrapper & 2:
        seed, = struct.unpack_from("<I", wire, 6)
        data = wrapper_mask(data, seed)
        header += struct.pack("<I", seed)
    if wrapper & 1:
        header += struct.pack("<I", len(target))
    result = header + data
    if decode_wrapper(result, 0)[0] != target:
        raise ValueError("Stock output container failed its own checksum and size validation")
    metrics = {name: len(records) for name, records in decoded.items()}
    return result, {**metrics, "variations": len(insertions), "old_bytes": len(wire), "new_bytes": len(result),
                    "checksum": f"0x{checksum:08X}"}
