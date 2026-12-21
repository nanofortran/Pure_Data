#!/usr/bin/env python3
"""Loopback synthetic bidirectional test server. Requires python websockets."""
import argparse
import asyncio
import json
import ssl
import websockets

parser = argparse.ArgumentParser()
parser.add_argument("--port", type=int, default=8765)
parser.add_argument("--host", default="127.0.0.1")
parser.add_argument("--cert")
parser.add_argument("--key")
parser.add_argument("--scenario", action="store_true")
args = parser.parse_args()
context = None
if args.cert or args.key:
    if not (args.cert and args.key):
        parser.error("--cert and --key must be supplied together")
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(args.cert, args.key)

async def reader(ws):
    try:
        async for message in ws:
            print("RECEIVED", repr(message), flush=True)
            await ws.send(json.dumps({"echo": message}))
    except websockets.exceptions.ConnectionClosed:
        pass

async def handler(ws, path=None):
    print("CONNECTED", flush=True)
    receive = asyncio.create_task(reader(ws))
    try:
        if args.scenario:
            await ws.send(json.dumps({"data":[1,2,3,4,5,6,7], "temperature":22.4}))
            await ws.send('{"data":[1,2],"humidity":61}')
            await ws.send('{"unmatched":42}')
            await ws.send("not JSON")
            await ws.send(b"binary")
            await ws.send(['{"data":[11,12,13', ',14,15,16,17]}'])
            await ws.send(json.dumps({"data":["alpha", True, False, None, 0.25,
                                              1700000000000, [8,"nine"]]}))
            await asyncio.sleep(3)
            await ws.close()
            return
        i = 0
        while True:
            await ws.send(json.dumps({"data":[i, i+1, i+2, i+3, i+4, i+5, i+6]}))
            i += 1
            await asyncio.sleep(1)
    except websockets.exceptions.ConnectionClosed:
        pass
    finally:
        receive.cancel()
        await asyncio.gather(receive, return_exceptions=True)
        print("DISCONNECTED", flush=True)

async def main():
    scheme = "wss" if context else "ws"
    async with websockets.serve(handler, args.host, args.port, ssl=context):
        print(f"Mock server listening on {scheme}://{args.host}:{args.port}", flush=True)
        await asyncio.Future()

asyncio.run(main())
