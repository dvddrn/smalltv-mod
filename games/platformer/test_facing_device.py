#!/usr/bin/env python3
"""Check direction-aware facing on games20+. Takes over Platformer; leaves it idle facing left."""
import argparse
import json
import time
import urllib.request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', default='192.168.0.27')
    args = parser.parse_args()
    url = f'http://{args.host}/api/live'

    def command(body=None):
        data = json.dumps(body).encode() if body is not None else None
        request = urllib.request.Request(url, data=data,
                                         headers={'Content-Type': 'application/json'})
        with urllib.request.urlopen(request, timeout=5) as response:
            return json.load(response)

    def walk(direction, seconds=.65, jump=0):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            command({'move': direction, 'jumpSeq': jump})
            time.sleep(.06)
        # An acknowledgement can arrive late; inspect the current device pose
        # rather than returning the last input snapshot from earlier in the hold.
        return command()

    state = command({'active': True, 'game': 'platformer', 'restart': True,
                     'move': 0, 'jumpSeq': 0})
    assert state['facingRight'], state
    jump = 0
    try:
        start = state['playerX']
        state = walk(1)
        assert state['playerX'] > start + 25 and state['facingRight'], state
        right_x = state['playerX']
        state = walk(-1, .9)
        assert state['playerX'] < right_x - 20 and not state['facingRight'], state
        command({'move': 0, 'jumpSeq': jump})
        time.sleep(.35)
        state = command()
        assert abs(state['velocityX']) < 1 and not state['facingRight'], state
        jump = 1
        command({'move': 0, 'jumpSeq': jump})
        time.sleep(.15)
        state = command()
        assert not state['grounded'] and not state['facingRight'], state
        time.sleep(.8)
        state = command()
        assert state['grounded'] and not state['facingRight'], state
        print('Facing: default right, right/left travel, stopped pose and vertical jump passed.')
    finally:
        command({'move': 0, 'jumpSeq': jump})


if __name__ == '__main__':
    main()
