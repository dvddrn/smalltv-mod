#!/usr/bin/env python3
"""Hardware integration test; takes over the live session for up to 12 seconds."""
import json,time,urllib.request,urllib.error
import argparse
parser=argparse.ArgumentParser()
parser.add_argument('--host',default='192.168.0.27')
args=parser.parse_args()
base='http://'+args.host
def get():
 with urllib.request.urlopen(base+'/api/live',timeout=5) as r:return json.load(r)
def cmd(body):
 request=urllib.request.Request(base+'/api/live',data=json.dumps(body).encode(),headers={'Content-Type':'application/json'})
 with urllib.request.urlopen(request,timeout=5) as r:return json.load(r)
s=cmd({'active':True,'game':'pong','restart':True,'x':120,'y':-100,'seq':1})
assert s['game']=='pong' and s['paddleY']==76 and s['you']==0 and s['cpu']==0
try:cmd({'game':'bad','seq':2});raise AssertionError('Invalid game accepted')
except urllib.error.HTTPError as e:assert e.code==400
# Holding the paddle at the top deliberately misses: simulation must score itself.
deadline=time.monotonic()+12
while time.monotonic()<deadline:
 time.sleep(.5);s=get()
 if s['cpu']>0:break
assert s['cpu']>0,s
s=cmd({'game':'pong','restart':True,'seq':3});assert s['you']==0 and s['cpu']==0 and not s['finished']
s=cmd({'game':'debug','x':180,'y':100,'seq':4});assert s['game']=='debug' and s['x']==180 and s['y']==100
print('Pong selection, clamping, invalid-mode rejection, local scoring, restart and Debug restoration passed.')
