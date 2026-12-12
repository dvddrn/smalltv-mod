#!/usr/bin/env python3
"""Profile existing on-device phase counters; does not install firmware.

Takes control of Platformer and leaves it active with movement released.
Other open controllers may stay idle, but do not press their buttons during a run.
WebSocket mode needs the same `websockets` Python package as the existing WS tools.
"""
import argparse
import asyncio
import json
from pathlib import Path
import time
import urllib.request


def http(host, path, body=None):
    data = json.dumps(body).encode() if body is not None else None
    request = urllib.request.Request(f'http://{host}{path}', data=data,
                                     headers={'Content-Type': 'application/json'})
    with urllib.request.urlopen(request, timeout=8) as response:
        return json.load(response)


async def profile(args):
    socket = None
    sequence = 0
    rtts = []
    telemetry = 0
    initial = await asyncio.to_thread(http, args.host, '/api/live')
    version = (await asyncio.to_thread(http, args.host, '/api/status'))['version']
    if args.transport == 'ws':
        import websockets
        ticket = await asyncio.to_thread(http, args.host, '/api/live-ticket', {})
        socket = await websockets.connect(f"ws://{args.host}:{ticket['port']}/live",
                                           ping_interval=None, open_timeout=8)
        await socket.send(json.dumps({'ticket': ticket['ticket']}))
        ready = json.loads(await asyncio.wait_for(socket.recv(), 8))
        if ready.get('event') != 'ready':
            raise RuntimeError(f'Authorization failed: {ready}')

    async def command(body):
        nonlocal sequence, telemetry
        sequence += 1
        packet = {**body, 'seq': sequence}
        started = time.perf_counter()
        if socket:
            await socket.send(json.dumps(packet))
            while True:
                state = json.loads(await asyncio.wait_for(socket.recv(), 8))
                if state.get('event') == 'stats':
                    telemetry += 1
                    continue
                if state.get('seq') != sequence:
                    raise RuntimeError(f'Unexpected acknowledgement: {state}')
                break
        else:
            state = await asyncio.to_thread(http, args.host, '/api/live', packet)
        if state.get('error'):
            raise RuntimeError(state['error'])
        return state, (time.perf_counter() - started) * 1000

    jump = 0
    move = 1 if args.workload == 'scroll' else 0
    try:
        await command({'active': True, 'game': 'platformer', 'restart': True,
                       'move': move, 'jumpSeq': jump, 'debugUi': False,
                       **({'selectiveRedraw': args.redraw == 'selective'} if args.redraw else {})})
        # Enter the scrolling section before sampling; idle/jump warm up in place.
        deadline = time.perf_counter() + 2
        while time.perf_counter() < deadline:
            await command({'move': move, 'jumpSeq': jump})
            await asyncio.sleep(.1)
        before, _ = await command({})
        started = time.perf_counter()
        next_jump = started
        commands = 0
        while time.perf_counter() - started < args.seconds:
            if args.workload == 'idle':
                await asyncio.sleep(.1)
                continue
            tick = time.perf_counter()
            if args.workload == 'jump' and tick >= next_jump:
                jump += 1
                next_jump = tick + .9
            _, rtt = await command({'move': move, 'jumpSeq': jump})
            rtts.append(rtt)
            commands += 1
            # Match the phone's ~100 ms held-input refresh, one request in flight.
            await asyncio.sleep(max(0, .1 - (time.perf_counter() - tick)))
        after, _ = await command({})
        elapsed = time.perf_counter() - started
        a, b = before['renderProfile'], after['renderProfile']
        paints = b['scenePaints'] - a['scenePaints']
        mean = {key: (b[key] - a[key]) / paints / 1000 if paints else None
                for key in ['paintUs', 'terrainUs', 'objectsUs', 'transferUs', 'yieldUs']}
        if 'compareUs' in b:
            mean['compareUs'] = (b['compareUs'] - a['compareUs']) / paints / 1000 if paints else None
        frame_ms = elapsed * 1000 / paints if paints else None
        if paints:
            mean['insidePaintOtherMs'] = mean['paintUs'] - sum(mean[k] for k in
                ['terrainUs', 'objectsUs', 'transferUs', 'yieldUs'] + (['compareUs'] if 'compareUs' in mean else []))
            mean['outsidePaintMs'] = frame_ms - mean['paintUs']
        sorted_rtts = sorted(rtts)
        report = {
            'version': version, 'transport': args.transport, 'workload': args.workload,
            'seconds': elapsed, 'commands': commands, 'telemetryMessages': telemetry,
            'inputRefreshMs': 100, 'debugUi': False, 'scenePaints': paints,
            'sceneFps': paints / elapsed, 'frameMs': frame_ms,
            'renderCallsPerSecond': (after['frames'] - before['frames']) / elapsed,
            'positionDelta': after['playerX'] - before['playerX'],
            'meanMsPerPaint': mean,
            'ackMedianMs': sorted_rtts[len(sorted_rtts) // 2] if rtts else None,
            'before': before, 'after': after,
            'selectiveRedraw': b.get('selectiveRedraw'),
            'pixelsPerPaint': (b['pixelsSent'] - a['pixelsSent']) / paints if paints and 'pixelsSent' in b else None,
            'windowsPerPaint': (b['windowsSent'] - a['windowsSent']) / paints if paints and 'windowsSent' in b else None,
        }
        if args.workload != 'idle' and not paints:
            raise RuntimeError('No paints; another controller may be interfering')
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + '\n')
        print(json.dumps({k: v for k, v in report.items() if k not in ('before', 'after')}, indent=2))
    finally:
        try:
            await command({'move': 0, 'jumpSeq': jump, 'debugUi': bool(initial['debugUi'])})
        finally:
            if socket:
                await socket.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', default='192.168.0.27')
    parser.add_argument('--transport', choices=['http', 'ws'], default='ws')
    parser.add_argument('--redraw', choices=['full', 'selective'], help='Experimental runtime A/B switch')
    parser.add_argument('--workload', choices=['scroll', 'jump', 'idle'], default='scroll')
    parser.add_argument('--seconds', type=float, default=10)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if not 1 <= args.seconds <= 15:
        parser.error('--seconds must be between 1 and 15 (stay inside the world)')
    asyncio.run(profile(args))
