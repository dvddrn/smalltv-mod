#!/usr/bin/env python3
"""Measure LAN command-to-render-ack RTT, not physical touch-to-photon delay."""
import argparse
import datetime
import http.client
import json
import math
from pathlib import Path
import time

parser = argparse.ArgumentParser()
parser.add_argument('--host', default='192.168.0.27')
parser.add_argument('--seconds', type=float, default=30)
parser.add_argument('--hz', type=float, default=20)
parser.add_argument('--output', default='benchmarks/mac-http.json')
args = parser.parse_args()
assert 0 < args.seconds <= 120 and 0 < args.hz <= 60
conn = http.client.HTTPConnection(args.host, timeout=5)
def call(method='GET', value=None):
    # ESP8266 closes idle keep-alive sockets; use a fresh connection per sample.
    conn = http.client.HTTPConnection(args.host, timeout=5)
    start = time.perf_counter()
    conn.request(method, '/api/live', json.dumps(value) if value is not None else None,
                 {'Content-Type': 'application/json'} if value is not None else {})
    response = conn.getresponse()
    raw = response.read()
    conn.close()
    if response.status != 200:
        raise RuntimeError(f'HTTP {response.status}: {raw.decode()}')
    result = json.loads(raw)
    return result, (time.perf_counter()-start)*1000

call('POST', {'active': True, 'x': 120, 'y': 140})
time.sleep(1)
idleStart, _ = call('POST', {'reset': True})
time.sleep(5)
idleEnd, _ = call()
call('POST', {'reset': True})
samples = []; errors = []; t0 = time.perf_counter(); deadline = t0
while time.perf_counter()-t0 < args.seconds:
    seq = len(samples)+len(errors)+1
    angle = (time.perf_counter()-t0)*2
    try:
        result, rtt = call('POST', {'seq': seq, 'x': round(120+95*math.sin(angle)), 'y': round(134+60*math.cos(angle))})
        assert result['seq'] == seq and result['rendered']
        samples.append({'seq': seq, 'rttMs': rtt, 'receiveToDrawUs': result['receiveToDrawUs'], 'drawUs': result['lastDrawUs']})
    except Exception as error:
        errors.append(str(error)); conn.close(); conn = http.client.HTTPConnection(args.host, timeout=5)
    deadline += 1/args.hz
    time.sleep(max(0, deadline-time.perf_counter()))
    if time.perf_counter()-deadline > 1/args.hz: deadline = time.perf_counter()
duration = time.perf_counter()-t0
stats, _ = call()
rtts = sorted(s['rttMs'] for s in samples)
percentile = lambda p: rtts[math.ceil(len(rtts)*p)-1] if rtts else None
report = {'createdAt': datetime.datetime.now(datetime.timezone.utc).isoformat(), 'host': args.host,
          'transport': 'Mac Python HTTP/1.1, sequential, render-before-ack', 'targetHz': args.hz,
          'durationSeconds': duration, 'commands': len(samples), 'achievedHz': len(samples)/duration,
          'latencyDefinition': 'HTTP request start to response after display writes; not physical photon latency',
          'p50Ms': percentile(.5), 'p95Ms': percentile(.95), 'p99Ms': percentile(.99),
          'idleDevice': idleEnd, 'loadedDevice': stats, 'errors': errors, 'samples': samples}
path = Path(args.output); path.parent.mkdir(exist_ok=True, parents=True)
path.write_text(json.dumps(report, indent=2))
print(json.dumps({k:v for k,v in report.items() if k != 'samples'}, indent=2))
print(f'Saved {path}')
