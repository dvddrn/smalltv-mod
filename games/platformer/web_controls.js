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
