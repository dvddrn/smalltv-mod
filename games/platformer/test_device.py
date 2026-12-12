#!/usr/bin/env python3
"""Hardware integration test; takes over the live session for several seconds."""
import argparse,json,time,urllib.request,urllib.error
parser=argparse.ArgumentParser();parser.add_argument('--host',default='192.168.0.27');parser.add_argument('--endurance',action='store_true',help='Walk to the right boundary, then verify reversing; keep idle viewers open but do not use them');args=parser.parse_args();base='http://'+args.host

def command(value):
 request=urllib.request.Request(base+'/api/live',data=json.dumps(value).encode(),headers={'Content-Type':'application/json'})
 with urllib.request.urlopen(request,timeout=5) as r:return json.load(r)
def status():
 with urllib.request.urlopen(base+'/api/live',timeout=5) as r:return json.load(r)
s=command({'active':True,'game':'platformer','restart':True,'move':0,'jumpSeq':0})
assert s['game']=='platformer' and s['grounded']
start=s['playerX'];deadline=time.monotonic()+1
while time.monotonic()<deadline:s=command({'move':1,'jumpSeq':0});time.sleep(.08)
assert s['playerX']>start+35,s
standing_y=s['playerY']
s=command({'move':0,'jumpSeq':1});time.sleep(.15);s=status();assert not s['grounded'] and s['playerY']<standing_y-10,s
# Input expiry stops movement without needing a release packet.
command({'move':1,'jumpSeq':1});time.sleep(1);s=status();x=s['playerX'];time.sleep(.3);s=status();assert abs(s['playerX']-x)<1 and abs(s['velocityX'])<1,s
try:command({'move':2});raise AssertionError('Invalid move accepted')
except urllib.error.HTTPError as error:assert error.code==400
command({'game':'pong','restart':True});assert status()['game']=='pong'
command({'game':'debug'});assert status()['game']=='debug'
command({'game':'platformer','restart':True,'move':0,'jumpSeq':0})
print('Platformer: movement, jump, grounded state, expired input, validation, and game switching passed.')
print(json.dumps(status()))

if args.endurance:
 # Leave the browser controller open but untouched to catch idle neutral packets.
 command({'game':'platformer','active':True,'restart':True,'move':0,'jumpSeq':0})
 time.sleep(1.2);s=status();assert s['inputAgeMs']>=1000,s
 deadline=time.monotonic()+32
 while time.monotonic()<deadline:
  s=command({'move':1,'jumpSeq':0})
  if s['playerX']>=2200:break
  time.sleep(.07)
 assert s['playerX']==2200,s
 command({'move':0,'jumpSeq':0});time.sleep(.12)
 start=s['playerX'];deadline=time.monotonic()+1.3
 while time.monotonic()<deadline:
  s=command({'move':-1,'jumpSeq':0});time.sleep(.07)
 assert s['playerX']<start-70 and s['inputMove']==-1,s
 command({'move':0,'jumpSeq':1});time.sleep(.15);s=status();assert not s['grounded'],s
 command({'move':0,'jumpSeq':1});time.sleep(2.2);s=status()
 assert s['inputAgeMs']>=2000 and s['renderProfile']['sceneFps']==0,s
 print('Endurance: idle-viewer silence, sustained walking, reversal from world edge, jump and release passed.')
