#!/usr/bin/env python3
"""Measure actual scene paints and renderer phases while walking right.

Takes over /play. Close other controllers first. Pure stdlib, no dependencies.
Counters include all scene paints, whether triggered by HTTP or the game loop.
"""
import argparse
import json
import time
import urllib.request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', default='192.168.0.27')
    parser.add_argument('--seconds', type=float, default=10)
    parser.add_argument('--output')
    args = parser.parse_args()
    if not 1 <= args.seconds <= 15:
        parser.error('--seconds must be 1–15 to stay inside the demo world')
    url = f'http://{args.host}/api/live'

    def command(body=None):
        data = json.dumps(body).encode() if body is not None else None
        request = urllib.request.Request(url, data=data,
                                         headers={'Content-Type': 'application/json'})
        with urllib.request.urlopen(request, timeout=10) as response:
            return json.load(response)

    command({'active': True, 'game': 'platformer', 'restart': True,
             'move': 1, 'jumpSeq': 0})
    try:
        # Enter camera scrolling before sampling; ignore first-frame/header work.
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline:
            command({'move': 1, 'jumpSeq': 0})
            time.sleep(.03)
        before = command()
        started = time.monotonic()
        commands = 0
        while time.monotonic() - started < args.seconds:
            command({'move': 1, 'jumpSeq': 0})
            commands += 1
            time.sleep(.03)
        after = command()
        elapsed = time.monotonic() - started
        a, b = before['renderProfile'], after['renderProfile']
        paints = b['scenePaints'] - a['scenePaints']
        if paints == 0:
            raise RuntimeError('No scene paints: another controller may be interfering')
        result = {
            'seconds': elapsed,
            'commands': commands,
            'framesPerSecond': (after['frames'] - before['frames']) / elapsed,
            'scenePaintsPerSecond': paints / elapsed,
            'positionDelta': after['playerX'] - before['playerX'],
            'meanMsPerPaint': {key: (b[key] - a[key]) / paints / 1000 for key in
                               ['terrainUs', 'objectsUs', 'transferUs', 'yieldUs']},
            'end': after,
        }
        text = json.dumps(result, indent=2) + '\n'
        print(text, end='')
        if args.output:
            with open(args.output, 'w') as output:
                output.write(text)
    finally:
        command({'move': 0, 'jumpSeq': 0})


if __name__ == '__main__':
    main()
