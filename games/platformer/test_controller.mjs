// Exercise startup/resume, queued actions and reconnect against the real controller.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const read = file => fs.readFileSync(new URL(file, import.meta.url), 'utf8');
async function controller(state) {
  const elements = new Map();
  const buttons = ['left', 'right', 'jump'].map(action => ({
    dataset: { platform: action }, disabled: true,
    addEventListener() {}, setAttribute() {}
  }));
  const element = id => {
    if (!elements.has(id)) elements.set(id, {
      checked: false, textContent: '', addEventListener() {}, focus() {},
      showModal() {}, close() {}
    });
    return elements.get(id);
  };
  const sockets = [], sent = [], timers = [];
  const context = vm.createContext({
    document: { getElementById: element, querySelectorAll: () => buttons, addEventListener() {} },
    window: { addEventListener() {} }, performance: { now: () => 1000 },
    location: { hostname: 'geektv' }, AbortSignal,
    setInterval() {}, setTimeout: fn => { timers.push(fn); return timers.length; }, clearTimeout() {},
    fetch: async () => ({ ok: true, json: async () => ({ ticket: 'test', port: 81 }) }),
    WebSocket: class {
      constructor() { sockets.push(this); }
      send(message) {
        const body = JSON.parse(message);
        if (body.ticket) return;
        sent.push(body);
        if (body.active) state = { ...state, active: true, game: body.game };
        if (body.restart) state = { ...state, playerX: 24, jumpSeq: 0 };
        if ('debugUi' in body) state.debugUi = body.debugUi;
        queueMicrotask(() => this.onmessage({ data: JSON.stringify({ ...state, seq: body.seq, event: 'ack' }) }));
      }
      close() { this.onclose(); }
    }
  });
  vm.runInContext(read('./controller.js') + '\n' + read('./web_controls.js'), context);
  await vm.runInContext('connect()', context);
  const socket = sockets.at(-1);
  socket.onopen();
  await socket.onmessage({ data: JSON.stringify({ event: 'ready' }) });
  return { context, buttons, sent, socket, element, timers, run: code => vm.runInContext(code, context) };
}
const resumed = await controller({ active: true, game: 'platformer', jumpSeq: 17, playerX: 800 });
assert.equal(resumed.sent.length, 1, 'opening a controller only reads current active game');
assert.equal(resumed.run('platformJump'), 17);
assert.ok(resumed.buttons.every(b => !b.disabled));
await resumed.run('pump()');
assert.equal(resumed.sent.length, 1, 'idle viewers do not send neutral input');
resumed.run("platformPress('jump')");
await resumed.run('pump()');
assert.equal(resumed.sent.at(-1).jumpSeq, 18);
resumed.element('settings-open').onclick();
await resumed.run('pump()');
resumed.element('restart').onclick();
await resumed.run('pump()');
assert.equal(resumed.sent.at(-1).restart, true);
assert.equal(resumed.run('platformJump'), 0);
resumed.element('debug-ui').checked = true;
resumed.element('debug-ui').onchange();
await resumed.run('pump()');
assert.equal(resumed.sent.at(-1).debugUi, true);
resumed.socket.close();
assert.ok(resumed.buttons.every(b => b.disabled));
assert.equal(resumed.run('active'), false);
assert.equal(resumed.run('platformPointers.size'), 0);
assert.ok(resumed.timers.length > 0);
const started = await controller({ active: false, game: 'debug', jumpSeq: 0 });
assert.equal(started.sent[1].game, 'platformer');
assert.equal(started.sent[1].restart, false);
assert.ok(started.buttons.every(b => !b.disabled));
console.log('Dedicated controller: resume, jump baseline, silent idle, restart, Debug UI and disconnect passed.');
