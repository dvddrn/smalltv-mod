#pragma once
#include <Arduino.h>
static const char LIVE_UI[] PROGMEM = R"LIVEHTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="theme-color" content="#111916"><title>GeekTV Play Lab</title>
<style>
:root{color-scheme:dark;font:16px system-ui,sans-serif;background:#111916;color:#ecf6ef}*{box-sizing:border-box}[hidden]{display:none!important}body{margin:0;-webkit-user-select:none;user-select:none;-webkit-touch-callout:none}input,textarea,select,#platform-input-debug{-webkit-user-select:text;user-select:text;-webkit-touch-callout:default}main{max-width:540px;padding:24px;margin:auto}header{display:flex;justify-content:space-between;align-items:center}a{color:#a8f2c6}h1{font-size:2.2rem;letter-spacing:-1px;margin:28px 0 8px}p{color:#aabcb1;line-height:1.5}.pad{position:relative;aspect-ratio:1.45;background:#1e2e25;border:1px solid #47634e;border-radius:20px;touch-action:none;overflow:hidden;user-select:none;display:grid;place-items:center;color:#8ca996;margin:22px 0;outline-offset:4px}.cursor{position:absolute;width:20px;height:20px;background:#a8f2c6;border-radius:4px;left:50%;top:50%;transform:translate(-50%,-50%);pointer-events:none}.row [data-platform]{touch-action:none;user-select:none;-webkit-touch-callout:none;min-height:80px;font-size:1.3rem}.row [aria-pressed=true]{background:#a8f2c6;color:#111916}.pad span{pointer-events:none}.row{display:flex;gap:10px;margin:14px 0}button,input{font:inherit;border-radius:12px;padding:13px;border:1px solid #45644f;min-width:0}button{cursor:pointer;background:#283f31;color:#edf9f0}button.primary{background:#a8f2c6;color:#142c1e;font-weight:700}button:disabled{opacity:.5;cursor:wait}.row>*{flex:1}input{background:#1e2e25;color:white;width:100%}label{display:block;margin:20px 0 8px}.metrics{display:grid;grid-template-columns:1fr 1fr;gap:10px}.metric{padding:16px;background:#1e2e25;border-radius:14px}.metric strong{font-size:1.6rem;display:block}.metric span{font-size:.85rem;color:#aabcb1}.small{font-size:.85rem}#status{min-height:48px}button:focus-visible,input:focus-visible,.pad:focus-visible{outline:2px solid #a8f2c6;outline-offset:3px}@media(max-width:370px){main{padding:16px}.row{flex-wrap:wrap}.row button{font-size:.9rem}}
.toggle{display:flex;align-items:center;gap:10px;margin:16px 0}.toggle input{width:20px;height:20px;flex:none;margin:0;padding:0;accent-color:#a8f2c6}
</style></head><body><main><header><b>geektv / play lab</b><a href="/play">Play Star Walk</a></header><h1>A tiny screen.<br>A live connection.</h1><p id="instructions">Drag to move the green square. The yellow ball runs on the GeekMagic itself.</p>
<label for="game">Game</label><select id="game" style="font:inherit;padding:12px;width:100%;background:#1e2e25;color:white;border-radius:12px"><option value="debug">Debug</option><option value="pong">Pong</option><option value="platformer">Platformer</option></select><p id="score" hidden></p>
<label for="transport">Control connection</label><select id="transport" style="font:inherit;padding:12px;width:100%;background:#1e2e25;color:white;border-radius:12px"><option value="ws">WebSocket</option><option value="http">HTTP (comparison)</option></select><p id="connection" role="status">Connecting…</p>
<label class="toggle"><input type="checkbox" id="debug-ui">Debug UI</label>
<div class="row"><button class="primary" id="start">Start demo</button><button id="stop">Exit demo</button></div>
<div class="pad" id="pad" tabindex="0" role="application" aria-label="Move the square: drag here or use arrow keys"><span>Drag here · or use arrow keys</span><div class="cursor" id="cursor"></div></div>
<div id="platform-controls" hidden><div class="row"><button type="button" data-platform="left" aria-label="Walk left" aria-pressed="false">◀</button><button type="button" data-platform="right" aria-label="Walk right" aria-pressed="false">▶</button><button type="button" data-platform="jump" aria-label="Jump" aria-pressed="false">Jump</button></div><p class="small">Hold an arrow to walk. Tap Jump, or use keyboard arrows and Space.</p></div>
<button type="button" class="small" id="platform-release" hidden>Release controls</button>
<details id="platform-input-details" hidden><summary>Input diagnostics</summary><pre id="platform-input-debug" style="white-space:pre-wrap"></pre></details>
<section id="caption-controls"><label for="text">Live caption (replaces immediately)</label><div class="row"><input id="text" maxlength="32" value="Hello, tiny world!" aria-label="Live caption"><button id="caption">Show</button></div>
</section><p id="status" role="status" aria-live="polite">Start the demo to take over the screen.</p>
<div class="metrics"><div class="metric"><strong id="fps">—</strong><span>Device render FPS</span></div><div class="metric"><strong id="draw">—</strong><span>Mean draw time</span></div><div class="metric"><strong id="p50">—</strong><span>Render-ack RTT · p50</span></div><div class="metric"><strong id="p95">—</strong><span>Render-ack RTT · p95</span></div></div>
<div class="row"><button id="bench">Run 30-second benchmark</button><button id="download">Save results</button></div><p class="small">RTT includes Wi-Fi, command processing, display writes and the return trip. WebSocket keeps one connection open and pushes statistics once a second. It is not touch-to-photon latency. Rendering targets 30 FPS; Platformer counts scene paints (0 when still). The panel scanout is not measured. Only one command is in flight; old drag positions are replaced, never queued.</p><p class="small">Served directly by your GeekMagic. Your Mac can be off.</p>
</main><script>
const $=id=>document.getElementById(id);let debugUiPending=null;let active=false,busy=false,pending=null,seq=0,drag=false,x=120,y=140,benchmark=null,samples=[],errors=0,lastStats={},deviceStart={},deviceEnd={},report=null,commandTimer=null;
// The controller is a touch surface; keep native selection/callouts for the
// editable caption and copyable diagnostics only.
for(const type of ['selectstart','contextmenu'])document.addEventListener(type,e=>{
 const target=e.target.nodeType===1?e.target:e.target.parentElement;
 if(!target?.closest('input,textarea,select,#platform-input-debug'))e.preventDefault();
});
function cursor(){ $('cursor').style.left=(gameMode==='pong'?8:(x-16)/208*100)+'%';$('cursor').style.top=((y-65)/139*100)+'%'; }
function percentile(values,p){const a=[...values].sort((a,b)=>a-b);return a.length?a[Math.ceil(a.length*p)-1]:null;}
function metrics(s){lastStats=s;if(debugUiPending===null)$('debug-ui').checked=Boolean(s.debugUi);if(s.game&&s.game!==gameMode){gameMode=s.game;gameUI();if(gameMode==='platformer')platformJump=Number(s.jumpSeq)||0;}if(s.game==='platformer'){syncPlatformJump(s.jumpSeq,Boolean(flight));platformDiagnostics(s);}if(s.game==='pong')$('score').textContent=`You ${s.you} : ${s.cpu} CPU${s.finished?(s.you>=7?' · You win!':' · CPU wins!'):''}`;$('fps').textContent=Number(s.renderProfile?.sceneFps ?? s.recentFps ?? s.fps ?? 0).toFixed(1);$('draw').textContent=(Number(s.renderProfile ? s.renderProfile.paintUs/Math.max(1,s.renderProfile.scenePaints) : s.meanDrawUs||0)/1000).toFixed(2)+' ms';const r=samples.map(s=>s.rttMs);$('p50').textContent=r.length?percentile(r,.5).toFixed(1)+' ms':'—';$('p95').textContent=r.length?percentile(r,.95).toFixed(1)+' ms':'—';}
let gameMode='debug';
function gameUI(){const pong=gameMode==='pong',platform=gameMode==='platformer';
$('game').value=gameMode;$('instructions').textContent=platform?'Walk through a tiny star-lit world. Hold left or right, and jump onto the platforms.':pong?'You are the green paddle on the left. Drag up and down to return the ball. First to 7 wins.':'Drag to move the green square. The yellow ball runs on the GeekMagic itself.';
$('caption-controls').hidden=pong||platform;$('score').hidden=!pong;$('bench').hidden=pong||platform;
$('pad').hidden=platform;$('platform-controls').hidden=!platform;$('platform-input-details').hidden=!platform;$('platform-release').hidden=!platform;
$('start').textContent=platform?'Restart demo':pong?'New game':'Start demo';$('stop').textContent=pong?'Exit game':'Exit demo';
$('pad').setAttribute('aria-label',pong?'Move paddle: drag up and down or use arrow keys':'Move the square: drag here or use arrow keys');$('pad').querySelector('span').textContent=pong?'Drag up / down':'Drag here · or use arrow keys';$('cursor').style.width=pong?'8px':'20px';$('cursor').style.height=pong?'40px':'20px';cursor();releasePlatform();}
$('game').onchange=async()=>{if(busy||benchmark){$('game').value=gameMode;return;}const selected=$('game').value;pending=null;drag=false;releasePlatform(true);const result=await send({active:true,game:selected,restart:true,x,y,move:0,jumpSeq:0});if(result){gameMode=result.game;gameUI();$('status').textContent=gameMode==='platformer'?'Ready. Hold an arrow to walk, and tap Jump.':gameMode==='pong'?'Game on. First to 7 wins.':'Debug mode ready.';}else $('game').value=gameMode;};
$('debug-ui').onchange=()=>{
 if(benchmark){$('debug-ui').checked=Boolean(lastStats.debugUi);return;}
 debugUiPending=$('debug-ui').checked;pump();
};
let transportMode='ws';
let socket=null,ready=false,reconnectTimer=null,flight=null,generation=0;
function connection(text){$('connection').textContent=text;}
function rejectFlight(reason){if(flight){clearTimeout(flight.timer);const f=flight;flight=null;f.reject(Error(reason));}}
async function connectSocket(){
  const gen=++generation;
  if(socket){socket.onclose=null;socket.close();socket=null;}ready=false;
  if($('transport').value!=='ws')return;
  connection('WebSocket · connecting…');
  try{
    const response=await fetch('/api/live-ticket',{method:'POST',signal:AbortSignal.timeout(4000)});
    if(!response.ok)throw Error('Could not authorize WebSocket: HTTP '+response.status);
    const ticket=await response.json();if(gen!==generation)return;
    const ws=new WebSocket(`ws://${location.hostname}:${ticket.port}/live`);socket=ws;
    const handshake=setTimeout(()=>{if(gen===generation&&!ready)ws.close();},5000);
    ws.onopen=()=>ws.send(JSON.stringify({ticket:ticket.ticket}));
    ws.onmessage=e=>{if(gen!==generation)return;let s;try{s=JSON.parse(e.data);}catch{return;}
      if(s.event==='ready'){clearTimeout(handshake);ready=true;connection('WebSocket · connected');return;}
      if(s.event==='stats'){active=s.active;metrics(s);return;}
      if(flight&&s.seq===flight.seq){const f=flight;flight=null;clearTimeout(f.timer);s.error?f.reject(Error(s.error)):f.resolve(s);}
    };
    ws.onerror=()=>ws.close();
    ws.onclose=()=>{clearTimeout(handshake);if(gen!==generation)return;ready=false;pending=null;drag=false;releasePlatform();rejectFlight('WebSocket disconnected');connection('WebSocket · reconnecting…');reconnectTimer=setTimeout(connectSocket,1500);};
  }catch(error){if(gen!==generation)return;connection(error.message+' · retrying');reconnectTimer=setTimeout(connectSocket,2500);}
}
$('transport').onchange=()=>{if(busy||benchmark){$('transport').value=transportMode;return;}transportMode=$('transport').value;releasePlatform();pending=null;samples=[];errors=0;report=null;clearTimeout(reconnectTimer);rejectFlight('Transport changed');if($('transport').value==='ws')connectSocket();else{generation++;ready=false;if(socket){socket.onclose=null;socket.close();socket=null;}connection('HTTP · request/response');poll();}};
async function request(body){
  const id=++seq,t0=performance.now();let s;
  if($('transport').value==='ws'){
    if(!ready||!socket||socket.readyState!==WebSocket.OPEN)throw Error('WebSocket is reconnecting. Try again when connected.');
    s=await new Promise((resolve,reject)=>{
      flight={seq:id,resolve,reject,timer:setTimeout(()=>{rejectFlight('WebSocket acknowledgement timed out');if(socket)socket.close();},4000)};
      try{socket.send(JSON.stringify({...body,seq:id}));}catch(e){rejectFlight(e.message);}
    });
  }else{
    const response=await fetch('/api/live',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({...body,seq:id}),signal:AbortSignal.timeout(4000)});
    if(!response.ok)throw Error(await response.text());s=await response.json();
  }
  const rtt=performance.now()-t0;if(s.seq!==id)throw Error('Unexpected acknowledgement');
  if(s.rendered&&(body.x!==undefined||body.move!==undefined)){samples.push({seq:id,rttMs:rtt,receiveToDrawUs:s.receiveToDrawUs,drawUs:s.lastDrawUs});if(samples.length>2000)samples.shift();}
  active=s.active;metrics(s);return s;
}
async function send(body){if(busy)return;busy=true;try{return await request(body);}catch(e){errors++;$('status').textContent='Connection error: '+e.message;return null;}finally{busy=false;}}
async function pump(){if(busy)return;
if(debugUiPending!==null){
 const wanted=debugUiPending,body={debugUi:wanted};
 if(active&&gameMode==='platformer'){const input=nextPlatformInput(performance.now());if(input)Object.assign(body,input);}
 const result=await send(body);
 if(debugUiPending===wanted){debugUiPending=null;$('debug-ui').checked=Boolean((result||lastStats).debugUi);}
 return;
}
if(!active)return;
if(gameMode==='platformer'){const input=nextPlatformInput(performance.now());if(input)pending=input;}
if(!pending)return;const p=pending;pending=null;await send(p);}
setInterval(pump,50);
function position(event){const r=$('pad').getBoundingClientRect();x=Math.round(16+208*Math.max(0,Math.min(1,(event.clientX-r.left)/r.width)));y=Math.round(65+139*Math.max(0,Math.min(1,(event.clientY-r.top)/r.height)));cursor();pending={x,y};}
$('pad').addEventListener('pointerdown',e=>{if(!active||benchmark)return;drag=true;$('pad').setPointerCapture(e.pointerId);position(e);});$('pad').addEventListener('pointermove',e=>{if(drag)position(e);});$('pad').addEventListener('pointerup',()=>drag=false);$('pad').addEventListener('pointercancel',()=>drag=false);
$('pad').addEventListener('keydown',e=>{if(!active||benchmark||!['ArrowLeft','ArrowRight','ArrowUp','ArrowDown'].includes(e.key))return;e.preventDefault();x=Math.max(16,Math.min(224,x+(e.key==='ArrowLeft'?-8:e.key==='ArrowRight'?8:0)));y=Math.max(65,Math.min(204,y+(e.key==='ArrowUp'?-8:e.key==='ArrowDown'?8:0)));cursor();pending={x,y};});
$('start').onclick=async()=>{if(busy||benchmark)return;pending=null;releasePlatform(true);const s=await send({active:true,game:gameMode,restart:gameMode!=='debug',x,y,move:0,jumpSeq:0,reset:true});if(s)$('status').textContent=gameMode==='platformer'?'Ready. Walk and jump with the controls below.':gameMode==='pong'?'Game on. Move up and down to return the ball.':'Live. Move your finger and watch the screen.';};
$('stop').onclick=async()=>{if(busy||benchmark)return;pending=null;releasePlatform();const s=await send({active:false});if(s)$('status').textContent='Demo stopped. Previous display mode restored.';};
$('caption').onclick=async()=>{if(busy||benchmark)return;const text=$('text').value;if(/[^\x20-\x7e]/.test(text)){$('status').textContent='Use English letters, numbers and punctuation.';return;}const s=await send({active:true,text});if(s)$('status').textContent='Caption replaced immediately.';};
function lock(value){['start','stop','caption','bench','transport','game','debug-ui'].forEach(id=>$(id).disabled=value);}
$('bench').onclick=async()=>{if(busy||benchmark)return;pending=null;lock(true);const start=await send({active:true,game:'debug',reset:true,x:120,y:140});if(!start){lock(false);return;}samples=[];errors=0;deviceStart=start;const t0=performance.now();benchmark={start:t0};$('status').textContent='Benchmark running for 30 seconds. Leave this tab visible.';let next=t0;while(performance.now()-t0<30000){const elapsed=performance.now()-t0;const angle=elapsed/1000;await send({x:Math.round(120+95*Math.sin(angle*2)),y:Math.round(134+60*Math.cos(angle*2))});next+=50;await new Promise(r=>setTimeout(r,Math.max(0,next-performance.now())));if(performance.now()-next>50)next=performance.now();}const finish=performance.now();try{const r=await fetch('/api/live',{signal:AbortSignal.timeout(4000)});if(!r.ok)throw Error('Final stats unavailable');deviceEnd=await r.json();metrics(deviceEnd);}catch(e){errors++;deviceEnd=lastStats;}const rtts=samples.map(s=>s.rttMs);report={createdAt:new Date().toISOString(),durationMs:finish-t0,transport:$('transport').value+'; one command in flight; nominal 20 Hz',latencyDefinition:'Browser POST start to acknowledgement after display writes; not photon latency',visibility:document.visibilityState,errors,commands:samples.length,p50Ms:percentile(rtts,.5),p95Ms:percentile(rtts,.95),deviceStart,deviceEnd,samples:[...samples]};benchmark=null;lock(false);$('status').textContent=`Finished: ${samples.length} commands, ${errors} errors. Save results to compare runs.`;};
$('download').onclick=()=>{const data=report||{createdAt:new Date().toISOString(),device:lastStats,samples,errors};const url=URL.createObjectURL(new Blob([JSON.stringify(data,null,2)],{type:'application/json'}));const a=document.createElement('a');a.href=url;a.download='geektv-benchmark.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);};
async function poll(){if(busy||benchmark||$('transport').value==='ws')return;busy=true;try{const r=await fetch('/api/live',{signal:AbortSignal.timeout(4000)});if(!r.ok)throw Error('Display unavailable');const s=await r.json();active=s.active;metrics(s);}catch(e){$('status').textContent=e.message;}finally{busy=false;}}setInterval(poll,2000);
// Send changes plus held-direction heartbeats. Idle pages must not send neutral
// snapshots: another open controller may be actively driving the device.
const platformKeys=new Set(),platformPointers=new Map();
let platformJump=0,lastPlatformSend=0,platformChanged=false,platformDevice={};
function platformDiagnostics(state){
 if(state)platformDevice=state;
 const output=document.getElementById('platform-input-debug');if(!output)return;
 const held=[...platformKeys,...[...platformPointers.values()].map(p=>p.action)];
 output.textContent=JSON.stringify({controls:'games14',held,requestedMove:platformSnapshot().move,
  receivedMove:platformDevice.inputMove,inputAgeMs:platformDevice.inputAgeMs,
  playerX:platformDevice.playerX,velocityX:platformDevice.velocityX},null,2);
}
function platformSnapshot(){const held=new Set([...platformKeys,...[...platformPointers.values()].map(p=>p.action)]);return {move:Number(held.has('right'))-Number(held.has('left')),jumpSeq:platformJump};}
function syncPlatformJump(sequence,inFlight=false){
 // An idle viewer follows the device counter without sending an input packet.
 // Do not replace a local jump that is queued, held, or awaiting acknowledgement.
 if(!inFlight&&!platformChanged&&!platformKeys.size&&!platformPointers.size)platformJump=Number(sequence)>>>0;
}
function nextPlatformInput(now){
 const state=platformSnapshot();
 if(!platformChanged&&(state.move===0||now-lastPlatformSend<100))return null;
 platformChanged=false;lastPlatformSend=now;platformDiagnostics();return state;
}
function releasePlatform(resetSequence=false){
 const wasMoving=platformSnapshot().move!==0;
 platformKeys.clear();platformPointers.clear();
 if(wasMoving)platformChanged=true;
 if(resetSequence){platformJump=0;platformChanged=false;}
 document.querySelectorAll('[data-platform]').forEach(b=>b.setAttribute('aria-pressed','false'));platformDiagnostics();
}
function refreshPlatformButtons(){
 const held=new Set([...platformKeys,...[...platformPointers.values()].map(p=>p.action)]);
 document.querySelectorAll('[data-platform]').forEach(b=>b.setAttribute('aria-pressed',String(held.has(b.dataset.platform))));platformDiagnostics();
}
// Only the newest horizontal press owns movement. Dropping superseded holds
// means a missing release cannot trap the opposite arrow, and re-press/release
// of the same arrow always returns to neutral. Jump remains independent.
function replacePlatformDirection(){
 platformKeys.delete('left');platformKeys.delete('right');
 for(const [id,p] of platformPointers)if(p.action==='left'||p.action==='right')platformPointers.delete(id);
}
function platformReleaseControls(){releasePlatform();platformChanged=true;platformDiagnostics();}
function platformPress(action){if(action==='jump')platformJump=(platformJump+1)>>>0;platformChanged=true;}
for(const button of document.querySelectorAll('[data-platform]')){
 button.addEventListener('pointerdown',e=>{
  e.preventDefault();if(!active||gameMode!=='platformer')return;
  // A new primary pointer starts with no other active pointers of its type.
  // Recover from a lost terminal event after a long hold; preserve real
  // secondary touches (direction + Jump) and other input-device types.
  if(e.isPrimary)for(const [id,p] of platformPointers)if(p.type===e.pointerType)platformPointers.delete(id);
  if(button.dataset.platform!=='jump')replacePlatformDirection();
  platformPointers.set(e.pointerId,{action:button.dataset.platform,type:e.pointerType});
  platformPress(button.dataset.platform);refreshPlatformButtons();
  try{button.setPointerCapture(e.pointerId);}catch{} // input still works if capture is unavailable
 });
 button.addEventListener('contextmenu',e=>e.preventDefault());
 // A delayed lost-capture event from a previous button must not release a
 // newer touch that reused the same pointer ID on a different button.
 const up=e=>{if(platformPointers.get(e.pointerId)?.action===button.dataset.platform){platformPointers.delete(e.pointerId);platformChanged=true;}refreshPlatformButtons();};
 for(const name of ['pointerup','pointercancel','lostpointercapture'])button.addEventListener(name,up);
}
// Listen above the buttons too: release can happen elsewhere when capture
// fails, a finger moves off the control, or an overlay intercepts the event.
function platformPointerEnd(e){
 if(platformPointers.delete(e.pointerId)){platformChanged=true;refreshPlatformButtons();}
}
window.addEventListener('pointerup',platformPointerEnd,true);
window.addEventListener('pointercancel',platformPointerEnd,true);
function platformTouchEnd(e){
 if(e.touches.length!==0)return;
 let removed=false;
 for(const [id,p] of platformPointers)if(p.type==='touch'){platformPointers.delete(id);removed=true;}
 if(removed){platformChanged=true;refreshPlatformButtons();}
}
window.addEventListener('touchend',platformTouchEnd,{capture:true,passive:true});
window.addEventListener('touchcancel',platformTouchEnd,{capture:true,passive:true});
const platformReleaseButton=document.getElementById('platform-release');
if(platformReleaseButton){
 platformReleaseButton.addEventListener('pointerdown',e=>{e.preventDefault();platformReleaseControls();});
 platformReleaseButton.addEventListener('click',platformReleaseControls); // keyboard / assistive activation
}
function platformKey(e,down){
 if(gameMode!=='platformer'||!active)return;
 const action={ArrowLeft:'left',ArrowRight:'right',ArrowUp:'jump',' ':'jump'}[e.key];
 if(!action)return;
 if(down&&(/INPUT|SELECT|TEXTAREA/.test(e.target.tagName)||e.repeat))return;
 if(down&&e.target.tagName==='BUTTON'&&!e.target.dataset?.platform)return;
 if(!down&&!platformKeys.has(action))return;
 e.preventDefault();
 if(down){
  if(action!=='jump')replacePlatformDirection();
  if(!platformKeys.has(action))platformPress(action);
  platformKeys.add(action);
 }else if(platformKeys.delete(action))platformChanged=true;
 refreshPlatformButtons();
}
document.addEventListener('keydown',e=>platformKey(e,true));document.addEventListener('keyup',e=>platformKey(e,false));
function platformReleaseOnBlur(){releasePlatform();}
window.addEventListener('blur',platformReleaseOnBlur);document.addEventListener('visibilitychange',()=>{if(document.hidden)platformReleaseOnBlur();});

connectSocket();
</script></body></html>
)LIVEHTML";
