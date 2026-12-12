#!/usr/bin/env python3
"""Compare render-ack RTT using one authorized WebSocket. pip install websockets."""
import argparse
import asyncio
import json
import math
from pathlib import Path
import time
import urllib.request
import websockets

parser = argparse.ArgumentParser()
parser.add_argument('--host', default='192.168.0.27')
parser.add_argument('--seconds', type=float, default=30)
parser.add_argument('--output', default='benchmarks/websocket.json')
args = parser.parse_args()
async def main():
    req = urllib.request.Request(f'http://{args.host}/api/live-ticket', method='POST')
    with urllib.request.urlopen(req, timeout=5) as r: ticket = json.load(r)['ticket']
    async with websockets.connect(f'ws://{args.host}:81/live', ping_interval=None, open_timeout=5) as ws:
        await ws.send(json.dumps({'ticket': ticket}))
        assert json.loads(await asyncio.wait_for(ws.recv(), 5))['event'] == 'ready'
        telemetry = 0
        async def command(body):
            nonlocal telemetry
            start = time.perf_counter()
            await ws.send(json.dumps(body))
            while True:
                s = json.loads(await asyncio.wait_for(ws.recv(), 5))
                if s.get('event') == 'stats': telemetry += 1; continue
                assert s.get('seq') == body['seq'], s
                return s, (time.perf_counter()-start)*1000
        bad, _ = await command({'seq': 1, 'x': 'invalid'})
        assert 'error' in bad
        initial, _ = await command({'seq': 2, 'active': True, 'reset': True, 'x': -100, 'y': 999})
        assert initial['x'] == 16 and initial['y'] == 204 and initial['rendered']
        samples = []; start = time.perf_counter(); next_time = start
        while time.perf_counter()-start < args.seconds:
            elapsed = time.perf_counter()-start
            s, rtt = await command({'seq': len(samples)+3, 'x': round(120+95*math.sin(elapsed*2)), 'y': round(134+60*math.cos(elapsed*2))})
            assert s['rendered']
            samples.append({'rttMs': rtt, 'drawUs': s['lastDrawUs'], 'receiveToDrawUs': s['receiveToDrawUs']})
            next_time += .05
            await asyncio.sleep(max(0, next_time-time.perf_counter()))
            if time.perf_counter()-next_time > .05: next_time = time.perf_counter()
        values = sorted(x['rttMs'] for x in samples)
        report = {'transport': 'WebSocket', 'durationSeconds': time.perf_counter()-start, 'commands': len(samples), 'telemetryMessages': telemetry,
                  'p50Ms': values[math.ceil(len(values)*.5)-1], 'p95Ms': values[math.ceil(len(values)*.95)-1], 'device': s, 'samples': samples}
        p=Path(args.output);p.parent.mkdir(parents=True,exist_ok=True);p.write_text(json.dumps(report,indent=2))
        print(json.dumps({k:v for k,v in report.items() if k!='samples'},indent=2))
asyncio.run(main())
