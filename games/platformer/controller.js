// The dedicated controller shares input ownership/release handling with Play Lab.
const $ = id => document.getElementById(id);
const gameMode = 'platformer';
let active = false;
let socket = null;
let ready = false;
let flight = null;
let sequence = 0;
let retry = null;
let debugPending = null;
let restartPending = false;
let lastState = {};

function controlsEnabled(enabled) {
  document.querySelectorAll('[data-platform]').forEach(button => button.disabled = !enabled);
}

function observe(state) {
  lastState = state;
  active = Boolean(state.active && state.game === gameMode);
  syncPlatformJump(state.jumpSeq, Boolean(flight));
  if (debugPending === null) $('debug-ui').checked = Boolean(state.debugUi);
  controlsEnabled(ready && active);
  if (ready) $('status').textContent = active ? 'Ready when you are.' : 'Open Settings to start your game.';
}

function command(body) {
  if (!ready || flight) return Promise.reject(Error('Screen is reconnecting'));
  const seq = ++sequence;
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      if (flight?.seq !== seq) return;
      flight = null;
      reject(Error('Screen did not reply'));
      socket?.close();
    }, 4000);
    flight = { seq, resolve, reject, timer };
    try { socket.send(JSON.stringify({ ...body, seq })); }
    catch (error) { clearTimeout(timer); flight = null; reject(error); }
  });
}

async function startGame(restart = false) {
  releasePlatform(true);
  const state = await command({ active: true, game: gameMode, restart });
  platformJump = Number(state.jumpSeq) >>> 0;
  observe(state);
}

async function connect() {
  clearTimeout(retry);
  ready = false;
  active = false;
  controlsEnabled(false);
  $('status').textContent = 'Connecting to your screen…';
  $('connection').textContent = 'Connecting…';
  try {
    const response = await fetch('/api/live-ticket', { method: 'POST', signal: AbortSignal.timeout(4000) });
    if (!response.ok) throw Error(`Connection refused (${response.status})`);
    const ticket = await response.json();
    const ws = new WebSocket(`ws://${location.hostname}:${ticket.port}/live`);
    socket = ws;
    const handshake = setTimeout(() => ws.close(), 5000);
    ws.onopen = () => ws.send(JSON.stringify({ ticket: ticket.ticket }));
    ws.onmessage = async event => {
      let state;
      try { state = JSON.parse(event.data); } catch { return; }
      if (state.event === 'ready') {
        clearTimeout(handshake);
        ready = true;
        $('connection').textContent = 'Connected directly to GeekTV · WebSocket';
        try {
          // Read before sending input, so opening another page cannot create a jump.
          const current = await command({});
          platformJump = Number(current.jumpSeq) >>> 0;
          if (!current.active || current.game !== gameMode) await startGame();
          else observe(current);
        } catch (error) { $('status').textContent = error.message; }
      } else if (flight && state.seq === flight.seq) {
        const pending = flight;
        clearTimeout(pending.timer);
        flight = null;
        if (state.error) pending.reject(Error(state.error));
        else { observe(state); pending.resolve(state); }
      } else if (state.event === 'stats') observe(state);
    };
    ws.onerror = () => ws.close();
    ws.onclose = () => {
      clearTimeout(handshake);
      ready = false;
      active = false;
      releasePlatform();
      controlsEnabled(false);
      if (flight) {
        clearTimeout(flight.timer);
        flight.reject(Error('Connection lost'));
        flight = null;
      }
      $('status').textContent = 'Reconnecting to your screen…';
      $('connection').textContent = 'Connection lost · retrying automatically';
      retry = setTimeout(connect, 1500);
    };
  } catch (error) {
    $('status').textContent = 'Screen unavailable. Retrying…';
    $('connection').textContent = error.message;
    retry = setTimeout(connect, 2500);
  }
}

async function pump() {
  if (!ready || flight) return;
  try {
    if (restartPending) {
      restartPending = false;
      await startGame(true);
    } else if (debugPending !== null) {
      const wanted = debugPending;
      await command({ debugUi: wanted });
      if (debugPending === wanted) debugPending = null;
      $('debug-ui').checked = debugPending ?? Boolean(lastState.debugUi);
    } else if (active) {
      const input = nextPlatformInput(performance.now());
      if (input) await command(input);
    }
  } catch (error) { $('status').textContent = error.message; }
}
setInterval(pump, 50);

$('settings-open').onclick = () => {
  platformReleaseControls();
  $('settings').showModal();
  // Avoid Space on the focused cog immediately activating a game action.
  $('settings-close').focus();
};
$('settings-close').onclick = () => $('settings').close();
$('settings').addEventListener('close', () => { releasePlatform(); $('settings-open').focus(); });
$('restart').onclick = () => { platformReleaseControls(); restartPending = true; $('settings').close(); };
$('debug-ui').onchange = () => { debugPending = $('debug-ui').checked; };
for (const event of ['selectstart', 'contextmenu']) document.addEventListener(event, e => e.preventDefault());

// Safari can still rubber-band a non-overflowing document. Keep game gestures
// local, while allowing vertical scrolling inside the modal settings panel.
document.addEventListener('touchmove', event => {
  const target = event.target;
  if (!$('settings').open || !target.closest?.('#settings')) {
    if (event.cancelable) event.preventDefault();
  }
}, { passive: false });
