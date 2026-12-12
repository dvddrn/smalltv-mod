// Exercise the real control module with two independent pages and touch events.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const source=fs.readFileSync(new URL('./web_controls.js',import.meta.url),'utf8');
function controller(captureFails=false){
 const buttons={};
 for(const action of ['left','right','jump'])buttons[action]={
  dataset:{platform:action},handlers:{},setAttribute(){},setPointerCapture(){if(captureFails)throw Error('capture unavailable');},
  addEventListener(name,fn){this.handlers[name]=fn;}
 };
 const events={},windowEvents={},output={textContent:''},releaseButton={handlers:{},addEventListener(name,fn){this.handlers[name]=fn;}};
 const context=vm.createContext({active:true,gameMode:'platformer',
  document:{getElementById:id=>id==='platform-input-debug'?output:id==='platform-release'?releaseButton:null,querySelectorAll:()=>Object.values(buttons),addEventListener:(name,fn)=>events[name]=fn,hidden:false},
  window:{addEventListener:(name,fn)=>windowEvents[name]=fn}
 });
 vm.runInContext(source,context);
 return {
  next:now=>JSON.parse(JSON.stringify(vm.runInContext(`nextPlatformInput(${now})`,context))),
  touch:(action,name,id,extra={})=>buttons[action].handlers[name]({pointerId:id,pointerType:'touch',preventDefault(){},...extra}),
  diagnostics:()=>JSON.parse(output.textContent),
  outsideUp:id=>windowEvents.pointerup({pointerId:id}),
  outsideCancel:id=>windowEvents.pointercancel({pointerId:id}),
  allTouchesEnded:()=>windowEvents.touchend({touches:[]}),
  release:()=>releaseButton.handlers.pointerdown({preventDefault(){}}),
  releaseClick:()=>releaseButton.handlers.click(),
  blur:()=>windowEvents.blur(),
  sync:(sequence,inFlight=false)=>vm.runInContext(`syncPlatformJump(${sequence},${inFlight})`,context),
  key:(key,down,extra={})=>events[down?'keydown':'keyup']({key,target:{tagName:'BODY'},preventDefault(){},...extra})
 };
}
// Recovery must not depend on isPrimary. Browsers can report a fresh finger as
// secondary while another contact (or a lost contact) is still primary.
const stuck=controller();
stuck.touch('right','pointerdown',100,{isPrimary:true});stuck.next(0);
stuck.touch('right','pointerdown',101,{isPrimary:false});stuck.next(100);
stuck.touch('right','pointerup',101);
assert.equal(stuck.next(110).move,0,'re-pressing and releasing Right must clear stale Right');
stuck.touch('right','pointerdown',102,{isPrimary:true});stuck.next(200);
stuck.touch('left','pointerdown',103,{isPrimary:false});
assert.equal(stuck.next(300).move,-1,'Left must override stale Right even without isPrimary');
stuck.touch('right','pointerup',102);
assert.equal(stuck.next(310),null,'old Right release must not cancel newer Left');
stuck.touch('left','pointerup',103);assert.equal(stuck.next(320).move,0);
const phone=controller(),viewer=controller();
// An idle viewer must remain silent indefinitely, even while the game is active.
for(let t=0;t<5000;t+=50)assert.equal(viewer.next(t),null);
phone.touch('right','pointerdown',1);
assert.deepEqual(phone.next(5),{move:1,jumpSeq:0});
assert.equal(phone.next(50),null);
assert.deepEqual(phone.next(105),{move:1,jumpSeq:0});
for(let t=205;t<3000;t+=100){
 assert.equal(viewer.next(t),null); // no neutral packet can cancel the phone
 assert.equal(phone.next(t).move,1);
}
phone.touch('right','pointerup',1);
assert.equal(phone.next(3005).move,0); // one release, then silence
phone.touch('right','lostpointercapture',1);
assert.equal(phone.next(3105),null);
phone.touch('left','pointerdown',2);
assert.equal(phone.next(3110).move,-1);
phone.touch('jump','pointerdown',3); // multitouch retains the held direction
assert.deepEqual(phone.next(3120),{move:-1,jumpSeq:1});
phone.touch('jump','pointerup',3);
assert.deepEqual(phone.next(3130),{move:-1,jumpSeq:1});
phone.blur();
assert.equal(phone.next(3140).move,0);
assert.equal(phone.next(4000),null);
// The newest direction wins; releasing it stops rather than reviving an old hold.
phone.touch('left','pointerdown',4);phone.touch('right','pointerdown',5);
assert.equal(phone.next(4010).move,1);
phone.touch('right','pointercancel',5);
assert.equal(phone.next(4020).move,0);
phone.touch('left','lostpointercapture',4);
assert.equal(phone.next(4030),null);
// Late capture loss on Right must not erase a newer Left touch with the same ID.
phone.touch('right','pointerdown',6);phone.next(4040);
phone.touch('right','pointerup',6);phone.next(4050);
phone.touch('left','pointerdown',6);phone.touch('right','lostpointercapture',6);
assert.equal(phone.next(4060).move,-1);
phone.touch('left','pointerup',6);assert.equal(phone.next(4070).move,0);
// Keyboard repeat cannot create extra jumps; keyboard release also goes silent.
phone.key('ArrowRight',true);assert.equal(phone.next(4100).move,1);
phone.key(' ',true);const jump=phone.next(4110).jumpSeq;
phone.key(' ',true);assert.equal(phone.next(4120),null);
phone.key(' ',false);assert.equal(phone.next(4130).jumpSeq,jump);
phone.key('ArrowRight',false);assert.equal(phone.next(4140).move,0);
assert.equal(phone.next(5000),null);
// An idle page can follow another controller without emitting a command or
// turning its first direction press into a jump from a stale counter.
viewer.sync(17);assert.equal(viewer.next(6000),null);
viewer.touch('left','pointerdown',1);assert.deepEqual(viewer.next(6010),{move:-1,jumpSeq:17});
viewer.touch('jump','pointerdown',2);viewer.sync(17);assert.equal(viewer.next(6020).jumpSeq,18);
viewer.touch('jump','pointerup',2);viewer.touch('left','pointerup',1);viewer.next(6030);
viewer.sync(19,true);viewer.touch('right','pointerdown',3);assert.equal(viewer.next(6040).jumpSeq,18);
// A browser may omit the release/cancel after a long hold. Its next PRIMARY
// touch proves that no old touch remains active. A ghost Right must not cancel
// a new Left at the world edge, or unexpectedly move during a new Jump.
const recovery=controller();
recovery.touch('right','pointerdown',10,{isPrimary:true});assert.equal(recovery.next(0).move,1);
// Intentionally no pointerup/cancel for pointer 10.
recovery.touch('left','pointerdown',11,{isPrimary:true});assert.equal(recovery.next(25000).move,-1);assert.deepEqual(recovery.diagnostics().held,['left']);
recovery.touch('left','pointerup',11);assert.equal(recovery.next(25010).move,0);
recovery.touch('right','pointerdown',12,{isPrimary:true});recovery.next(25100);
// A real secondary touch must preserve the direction for simultaneous Jump.
recovery.touch('jump','pointerdown',13,{isPrimary:false});assert.equal(recovery.next(25110).move,1);
recovery.touch('jump','pointerup',13);recovery.next(25120);
// Both old fingers have actually lifted, but the browser omitted Right's end.
recovery.touch('jump','pointerdown',14,{isPrimary:true});assert.equal(recovery.next(26000).move,0);
// Global releases still work when capture failed or release missed the button.
const fallback=controller(true);
fallback.touch('right','pointerdown',30);assert.equal(fallback.next(0).move,1);
fallback.outsideUp(30);assert.equal(fallback.next(10).move,0);
fallback.touch('left','pointerdown',31);fallback.next(100);
fallback.outsideCancel(31);assert.equal(fallback.next(110).move,0);
fallback.touch('right','pointerdown',32);fallback.next(200);
fallback.allTouchesEnded();assert.equal(fallback.next(210).move,0);
// An explicit release is always a neutral packet, even if the local state was
// already empty. It is the user's recovery path without restarting the game.
fallback.touch('right','pointerdown',33);fallback.next(300);
fallback.release();assert.equal(fallback.next(310).move,0);
assert.equal(fallback.next(1000),null);
fallback.releaseClick();assert.equal(fallback.next(1010).move,0);
// Touch can override a stale keyboard hold; repeat from an old key cannot steal
// movement back. Keyup must clear a held key even after focus enters a select.
const keyboard=controller();
keyboard.key('ArrowRight',true);keyboard.next(0);
keyboard.touch('left','pointerdown',1);assert.equal(keyboard.next(10).move,-1);
keyboard.key('ArrowRight',true,{repeat:true});assert.equal(keyboard.next(20),null);
keyboard.touch('left','pointerup',1);assert.equal(keyboard.next(30).move,0);
keyboard.key('ArrowRight',true);keyboard.next(100);
keyboard.key('ArrowRight',false,{target:{tagName:'SELECT'}});assert.equal(keyboard.next(110).move,0);
keyboard.key(' ',true,{target:{tagName:'BUTTON',dataset:{}}});assert.equal(keyboard.next(120),null);
console.log('Platformer controls: idle viewers, touch direction changes, multitouch jump, cancellation, blur, keyboard repeat and lost-release recovery passed.');
