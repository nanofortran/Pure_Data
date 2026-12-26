"""Local, non-publishing netChimes v2 fixture for the Pd help patch."""
import argparse
import asyncio
import json
from datetime import datetime, timezone

import websockets

SENSOR = "nrf52840:0123456789abcdef"
CHANNELS = ["wind", "heartbeat", "serendipity"]


def event(kind, chime=None):
    message = {"type": "event", "kind": kind,
               "received_at": datetime.now(timezone.utc).isoformat()}
    message["data"] = [SENSOR, chime, 9.2, 79, 97.22, 3.84]
    return message


async def handler(ws, cycle):
    sensors, channels = [], []
    subscribed = asyncio.Event()

    async def send(m):
        await ws.send(json.dumps(m, separators=(",", ":")))

    async def live():
        await subscribed.wait()
        count = 0
        while True:
            await asyncio.sleep(1)
            count += 1
            if SENSOR in sensors or "*" in sensors:
                if "wind" in channels:
                    await send(event("wind", 1 + count % 6))
                if "heartbeat" in channels:
                    await send(event("heartbeat"))
            if "serendipity" in channels:
                await send({"type": "serendipity",
                            "received_at": datetime.now(timezone.utc).isoformat()})
            if cycle and count >= 3:
                await ws.close(code=1000, reason="mock reconnect")
                return

    task = asyncio.create_task(live())
    try:
        async for raw in ws:
            try:
                req = json.loads(raw)
                rid = req.get("request_id")
                if req.get("type") == "subscribe" and req.get("mode") == "set":
                    sensors, channels = req["sensors"], req["channels"]
                    if not all(s in (SENSOR, "*") for s in sensors):
                        await send({"type": "error", "code": "unknown_sensor", "request_id": rid})
                        continue
                    await send({"type": "subscriptions", "sensors": sensors,
                                "channels": channels, "manifest_version": 1, "request_id": rid})
                    subscribed.set()
                elif req.get("type") == "request" and req.get("request") == "manifest":
                    await send({"type": "manifest", "protocol": "2.0", "version": 1,
                                "sensors": [{"id": SENSOR, "name": "Buffalo test",
                                             "latitude": 42.8864, "longitude": -78.8784}],
                                "collections": [{"id": "buffalo", "name": "Buffalo",
                                                 "category": "place", "members": [SENSOR]}],
                                "request_id": rid})
                elif req.get("type") == "request" and req.get("request") == "latest":
                    await send({"type": "latest", "request_id": rid,
                                "readings": [{"sensor_id": s, "observation": event("wind", 3)
                                              if s == SENSOR else None} for s in req["sensors"]]})
                else:
                    await send({"type": "error", "code": "invalid_message", "request_id": rid})
            except (ValueError, KeyError, AttributeError, TypeError):
                await send({"type": "error", "code": "invalid_message"})
    finally:
        task.cancel()
        await asyncio.gather(task, return_exceptions=True)


async def main(args):
    async def connection(ws):
        await handler(ws, args.cycle)
    protocol = None if args.no_subprotocol else ["netchimes.v2"]
    async with websockets.serve(connection, "127.0.0.1", 8766, subprotocols=protocol):
        print("Mock netChimes at ws://127.0.0.1:8766/", flush=True)
        await asyncio.Future()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cycle", action="store_true")
    parser.add_argument("--no-subprotocol", action="store_true")
    asyncio.run(main(parser.parse_args()))
