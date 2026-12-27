"""Forward the two boards' HTTP traffic to the app on a local Android emulator."""
import argparse
import asyncio
import ipaddress
import subprocess


async def copy(reader, writer):
    while chunk := await asyncio.wait_for(reader.read(8192), timeout=8):
        writer.write(chunk)
        await writer.drain()


async def serve(args, port):
    seen = set()
    async def relay(reader, writer):
        upstream = None
        tasks = []
        try:
            peer = writer.get_extra_info("peername")[0]
            if peer not in args.boards:
                return
            if peer not in seen:
                seen.add(peer)
                print("board", peer, flush=True)
            source, upstream = await asyncio.open_connection("127.0.0.1", port)
            tasks = [asyncio.create_task(copy(reader, upstream)),
                     asyncio.create_task(copy(source, writer))]
            await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
        except OSError:
            pass
        finally:
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            writer.close()
            if upstream:
                upstream.close()

    async with await asyncio.start_server(relay, args.host, 8080) as server:
        print(f"{args.host}:8080 -> localhost:{port} -> {args.serial}:8080", flush=True)
        await server.serve_forever()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", help="PC hotspot interface IPv4")
    parser.add_argument("boards", nargs="+", help="allowed S3 and C3 IPv4 addresses")
    parser.add_argument("--adb", default="adb")
    parser.add_argument("--serial", default="emulator-5554")
    opts = parser.parse_args()
    if not ipaddress.IPv4Address(opts.host).is_private or opts.host == "0.0.0.0":
        parser.error("bind to a private interface address")
    adb = [opts.adb, "-s", opts.serial, "forward"]
    port = int(subprocess.check_output(adb + ["tcp:0", "tcp:8080"]))
    try:
        asyncio.run(serve(opts, port))
    except KeyboardInterrupt:
        pass
    finally:
        subprocess.run(adb + ["--remove", f"tcp:{port}"], check=False)
