#!/usr/bin/env python3
"""Hardware integration test. Takes control of the device and leaves Debug UI on."""
import argparse
import json
import time
import urllib.error
import urllib.request

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--host', default='192.168.0.27')
args = parser.parse_args()
url = f'http://{args.host}/api/live'


def command(body=None):
    request = urllib.request.Request(url, data=json.dumps(body).encode() if body is not None else None,
                                     headers={'Content-Type': 'application/json'})
    with urllib.request.urlopen(request, timeout=5) as response:
        return json.load(response)


command({'active': False, 'debugUi': False})
s = command({'debugUi': True})
assert s['debugUi'] and not s['active'], s
command({'active': True, 'game': 'platformer', 'restart': True})
command({'move': 1, 'jumpSeq': 0})
time.sleep(.3)
command({'move': 0, 'jumpSeq': 0})
time.sleep(2.3)
a = command()
assert a['debugUi'] and a['fpsGraphSamples'] >= 2 and a['playerX'] > 48, a
time.sleep(1.2)
b = command()
assert b['renderProfile']['sceneFps'] == 0, b
assert b['renderProfile']['scenePaints'] == a['renderProfile']['scenePaints'], (a, b)
assert b['renderProfile']['overlayPaints'] > a['renderProfile']['overlayPaints'], (a, b)
s = command({'debugUi': False})
assert not s['debugUi'] and s['playerX'] == b['playerX'], s
assert s['renderProfile']['scenePaints'] == b['renderProfile']['scenePaints'], s
try:
    command({'debugUi': 'true', 'move': 1})
    raise AssertionError('Invalid Debug UI type accepted')
except urllib.error.HTTPError as error:
    assert error.code == 400
assert not command()['debugUi']
s = command({'game': 'pong', 'restart': True, 'debugUi': True})
assert s['debugUi'] and s['game'] == 'pong', s
command({'debugUi': False})
s = command({'game': 'debug', 'debugUi': True})
assert s['game'] == 'debug' and s['debugUi'], s
command({'game': 'platformer', 'restart': True, 'debugUi': True})
print('Debug UI: inactive toggle, scene-FPS isolation, overlay refresh, hide without restart, validation and game switching passed.')
