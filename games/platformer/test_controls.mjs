// Exercise the real control module with two independent pages and touch events.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const source=fs.readFileSync(new URL('./web_controls.js',import.meta.url),'utf8');
function controller(){
 const buttons={};
 for(const action of ['left','right','jump'])buttons[action]={
  dataset:{platform:action},handlers:{},setAttribute(){},setPointerCapture(){},
  addEventListener(name,fn){this.handlers[name]=fn;}
 };
 const events={},windowEvents={},output={textContent:""};
 const context=vm.createContext({active:true,gameMode:'platformer',
  document:{getElementById:id=>id==='platform-input-debug'?output:null,querySelectorAll:()=>Object.values(buttons),addEventListener:(name,fn)=>events[name]=fn,hidden:false},
  window:{addEventListener:(name,fn)=>windowEvents[name]=fn}
 });
 vm.runInContext(source,context);
 return {
  next:now=>JSON.parse(JSON.stringify(vm.runInContext(`nextPlatformInput(${now})`,context))),
  touch:(action,name,id,extra={})=>buttons[action].handlers[name]({pointerId:id,pointerType:'touch',preventDefault(){},...extra}),
  diagnostics:()=>JSON.parse(output.textContent),
  blur:()=>windowEvents.blur(),
  sync:(sequence,inFlight=false)=>vm.runInContext(`syncPlatformJump(${sequence},${inFlight})`,context),
  key:(key,down)=>events[down?'keydown':'keyup']({key,target:{tagName:'BODY'},preventDefault(){}})
 };
}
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
// Both directions cancel, but releasing Right while holding Left restores Left.
phone.touch('left','pointerdown',4);phone.touch('right','pointerdown',5);
assert.equal(phone.next(4010).move,0);
phone.touch('right','pointercancel',5);
assert.equal(phone.next(4020).move,-1);
phone.touch('left','lostpointercapture',4);
assert.equal(phone.next(4030).move,0);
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
console.log('Platformer controls: idle viewers, touch direction changes, multitouch jump, cancellation, blur, keyboard repeat and lost-release recovery passed.');
