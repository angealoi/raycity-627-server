"""Bridge the test LocalDB named pipe to a loopback TCP port."""

import asyncio
import json
from pathlib import Path
import re


RUN = Path(__file__).resolve().parent
PORT = 14330


async def run():
    pipe = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
    if not re.fullmatch(r"np:\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", pipe):
        raise ValueError("Expected an isolated LocalDB named pipe")
    loop = asyncio.get_running_loop()

    async def relay(client_reader, client_writer):
        counts = [0, 0]
        local_writer = None
        errors = []

        async def forward(reader, writer, direction):
            while buf := await reader.read(16384):
                writer.write(buf)
                await writer.drain()
                counts[direction] += len(buf)

        try:
            local_reader = asyncio.StreamReader()
            local_protocol = asyncio.StreamReaderProtocol(local_reader)
            transport, _ = await asyncio.wait_for(loop.create_pipe_connection(lambda: local_protocol, pipe[3:]), 4)
            local_writer = asyncio.StreamWriter(transport, local_protocol, local_reader, loop)
            feeds = [asyncio.create_task(forward(client_reader, local_writer, 0)),
                     asyncio.create_task(forward(local_reader, client_writer, 1))]
            done, pending = await asyncio.wait(feeds, return_when=asyncio.FIRST_COMPLETED)
            for task in pending:
                task.cancel()
            errors.extend(str(task.exception()) for task in done if task.exception())
        except (TimeoutError, OSError) as error:
            errors.append(str(error))
        finally:
            client_writer.close()
            if local_writer:
                local_writer.close()
            print(json.dumps({"tcp_source": client_writer.get_extra_info("peername"),
                              "to_sql": counts[0], "from_sql": counts[1], "errors": errors}), flush=True)

    server = await asyncio.start_server(relay, "127.0.0.1", PORT)
    print(f"Loopback relay ready on 127.0.0.1:{PORT}", flush=True)
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    asyncio.run(run())
