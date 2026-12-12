#!/usr/bin/env python3
"""Hardware integration checks; requires websockets and one free socket slot."""
import asyncio,json,urllib.request,urllib.error
import websockets
import argparse
parser=argparse.ArgumentParser()
parser.add_argument('--host',default='192.168.0.27')
args=parser.parse_args()
base='http://'+args.host
socket_url='ws://'+args.host+':81/live'
def ticket():
 with urllib.request.urlopen(urllib.request.Request(base+'/api/live-ticket',method='POST'),timeout=5) as r:return json.load(r)['ticket']
async def rejected(value):
 async with websockets.connect(socket_url,ping_interval=None) as ws:
  await ws.send(json.dumps(value))
  try:
   data=await asyncio.wait_for(ws.recv(),3)
   raise AssertionError('Unauthorized connection accepted: '+data)
  except websockets.exceptions.ConnectionClosed: pass
async def main():
 try:
  urllib.request.urlopen(urllib.request.Request(base+'/api/live-ticket',method='POST',headers={'Origin':'https://example.com'}))
  raise AssertionError('Foreign origin accepted')
 except urllib.error.HTTPError as e: assert e.code==403
 print('Foreign-origin ticket request rejected')
 await rejected({'active':True,'seq':1});print('Unauthorized command rejected')
 t=ticket()
 async with websockets.connect(socket_url,ping_interval=None) as ws:
  await ws.send(json.dumps({'ticket':t}));assert json.loads(await ws.recv())['event']=='ready'
 await rejected({'ticket':t});print('Consumed ticket replay rejected')
 t=ticket()
 async with websockets.connect(socket_url,ping_interval=None) as ws:
  await ws.send(json.dumps({'ticket':t}));assert json.loads(await ws.recv())['event']=='ready'
  await ws.ping(b'check')
  s=json.loads(await asyncio.wait_for(ws.recv(),3));assert s['event']=='stats'
 print('Reconnect with fresh ticket, ping/pong and pushed telemetry passed')
asyncio.run(main())
