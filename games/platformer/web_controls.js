// Platformer controls are state snapshots, with a monotonic jump edge counter.
const platformKeys=new Set(),platformPointers=new Map();let platformJump=0,lastPlatformSend=0;
function platformSnapshot(){const held=new Set([...platformKeys,...platformPointers.values()]);return {move:Number(held.has('right'))-Number(held.has('left')),jumpSeq:platformJump};}
function releasePlatform(resetSequence=false){platformKeys.clear();platformPointers.clear();if(resetSequence)platformJump=0;document.querySelectorAll('[data-platform]').forEach(b=>b.setAttribute('aria-pressed','false'));}
function platformPress(action){if(action==='jump')platformJump=(platformJump+1)>>>0;}
for(const button of document.querySelectorAll('[data-platform]')){
 button.addEventListener('pointerdown',e=>{e.preventDefault();if(!active||gameMode!=='platformer')return;button.setPointerCapture(e.pointerId);platformPointers.set(e.pointerId,button.dataset.platform);platformPress(button.dataset.platform);button.setAttribute('aria-pressed','true');});
 const up=e=>{platformPointers.delete(e.pointerId);button.setAttribute('aria-pressed','false');};
 for(const name of ['pointerup','pointercancel','lostpointercapture'])button.addEventListener(name,up);
}
function platformKey(e,down){if(gameMode!=='platformer'||!active||/INPUT|SELECT|TEXTAREA/.test(e.target.tagName))return;const action={ArrowLeft:'left',ArrowRight:'right',ArrowUp:'jump',' ':'jump'}[e.key];if(!action)return;e.preventDefault();if(down){if(!platformKeys.has(action))platformPress(action);platformKeys.add(action);}else platformKeys.delete(action);}
document.addEventListener('keydown',e=>platformKey(e,true));document.addEventListener('keyup',e=>platformKey(e,false));
function platformReleaseOnBlur(){releasePlatform();if(gameMode==='platformer'&&active)pending=platformSnapshot();}
window.addEventListener('blur',platformReleaseOnBlur);document.addEventListener('visibilitychange',()=>{if(document.hidden)platformReleaseOnBlur();});
