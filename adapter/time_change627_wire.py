"""Carry the current game phase in the native 627 channel list."""

import json
from pathlib import Path
from struct import error as StructError, pack
from threading import Event
import zlib

from repack_config import binary_xml, decode_wrapper, encode_node


RUN = Path(__file__).resolve().parent


def encode_channel_time(source, phase):
    if phase not in (1, 2, 3, 4):
        raise ValueError("Invalid channel time phase")
    plain, mode, _ = decode_wrapper(source, 0)
    root, size = binary_xml(plain)
    channels = root.findall("server/channel")
    if mode != 1 or size != len(plain) or root.tag != "serverlist" or not channels:
        raise ValueError("Unexpected native channel list")
    for channel in channels:
        channel.set("timeEnvironment", str(phase))
    payload = encode_node(root)
    encoded = b"\x53\x01" + pack("<II", zlib.adler32(payload, 0), len(payload)) + zlib.compress(payload, 9)
    if len(encoded) > 65520:
        raise ValueError("Channel list exceeds the native frame")
    return encoded


def start_wire(session, durations, record):
    declarations = f"const timeChangeDurations = {json.dumps(durations)};"
    source = "\n".join([declarations, *(
        (RUN / name).read_text(encoding="utf-8")
        for name in ("time-change627-clock.js", "time-change627-wire.js")
    )])
    script = session.create_script(source)
    ready = Event()

    def handle(message, data):
        payload = message.get("payload", {"script_error": message})
        if payload.get("point") == "encode_channel_time":
            response = {"type": f"channel-time-{payload['request']}"}
            encoded = None
            try:
                encoded = encode_channel_time(data, payload["phase"])
            except (TypeError, ValueError, StructError, zlib.error) as error:
                record({"point": "channel_time_encode_error", "error": str(error)})
            finally:
                script.post(response, encoded)
        else:
            record(payload)
            if payload.get("state") == "time_change_wire_ready":
                ready.set()

    script.on("message", handle)
    script.load()
    if not ready.wait(4):
        raise RuntimeError("Game-time serializer did not become ready")
    return script
