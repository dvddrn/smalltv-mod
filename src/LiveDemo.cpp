#include "LiveDemo.h"
#include "Gfx.h"
#include <Arduino_GFX_Library.h>

namespace {
bool enabled = false, dirty = true;
int x = 120, y = 140, oldX = -1, oldY = -1, oldBall = -1;
uint32_t nextFrame = 0, started = 0, frames = 0, maxDraw = 0, lastDraw = 0;
uint64_t totalDraw = 0;
uint32_t lastFrame = 0, maxGap = 0;
uint32_t fpsWindowStart = 0, fpsWindowFrames = 0;
float recentFps = 0;
bool fpsDirty = true;
char text[33] = "Drag on your phone";
}
bool liveActive() { return enabled; }
void liveResetStats() {
  started = millis(); frames = maxDraw = lastDraw = maxGap = lastFrame = 0; totalDraw = 0;
  fpsWindowStart = started; fpsWindowFrames = 0; recentFps = 0; fpsDirty = true;
}
void liveSetEnabled(bool value) {
  if (value && !enabled) { dirty = true; oldX = oldY = oldBall = -1; nextFrame = 0; liveResetStats(); }
  enabled = value;
}
void liveSetPosition(int nx, int ny) { x = constrain(nx, 16, 224); y = constrain(ny, 65, 204); }
void liveSetText(const char* value) {
  size_t n = 0;
  for (; *value && n < sizeof(text)-1; ++value) if (*value >= 32 && *value <= 126) text[n++] = *value;
  text[n] = 0; dirty = true;
}
void liveRender() {
  if (!enabled) return;
  const uint32_t begin = micros(), now = millis();
  auto* g = gfxDev();
  if (dirty) {
    g->fillScreen(C_BLACK);
    gfxDrawCentered("GEEKTV PLAY LAB", 10, 2, C_GREEN);
    g->drawRect(8, 55, 224, 157, C_DGRAY);
    gfxDrawCentered(text, 225, 1, C_WHITE);
    dirty = false; oldX = oldY = oldBall = -1; fpsDirty = true;
  }
  // A short-window render rate, calculated here without any browser polling.
  ++fpsWindowFrames;
  const uint32_t windowMs = now - fpsWindowStart;
  if (windowMs >= 1000) {
    recentFps = fpsWindowFrames * 1000.0f / windowMs;
    fpsWindowStart = now; fpsWindowFrames = 0; fpsDirty = true;
  }
  if (fpsDirty) {
    char label[40];
    if (recentFps > 0) snprintf(label, sizeof(label), "%.1f FPS / 30 target", double(recentFps));
    else snprintf(label, sizeof(label), "FPS measuring... / 30 target");
    g->fillRect(0, 32, 240, 16, C_BLACK);
    gfxDrawCentered(label, 34, 1, C_GRAY);
    fpsDirty = false;
  }
  // Only redraw the moving objects, not a 115 KB full-screen framebuffer.
  if (oldX >= 0) g->fillRect(oldX-6, oldY-6, 13, 13, C_BLACK);
  if (oldBall >= 0) g->fillRect(oldBall-4, 111, 9, 9, C_BLACK);
  const uint32_t phase = (now / 8) % 416;
  const int ball = 16 + (phase <= 208 ? phase : 416-phase);
  g->fillCircle(ball, 115, 4, C_YELLOW);
  g->fillRect(x-6, y-6, 13, 13, C_GREEN);
  oldX = x; oldY = y; oldBall = ball;
  lastDraw = micros() - begin;
  totalDraw += lastDraw; if (lastDraw > maxDraw) maxDraw = lastDraw;
  if (lastFrame && now-lastFrame > maxGap) maxGap = now-lastFrame;
  lastFrame = now; ++frames; nextFrame = millis() + 33;
}
void liveService() { if (enabled && int32_t(millis()-nextFrame) >= 0) liveRender(); }
void liveStats(JsonObject out) {
  const uint32_t elapsed = millis()-started;
  out["active"] = enabled; out["frames"] = frames; out["elapsedMs"] = elapsed;
  out["fps"] = elapsed ? frames*1000.0/elapsed : 0;
  out["recentFps"] = recentFps;
  out["lastDrawUs"] = lastDraw; out["meanDrawUs"] = frames ? double(totalDraw)/frames : 0;
  out["maxDrawUs"] = maxDraw; out["maxFrameGapMs"] = maxGap;
  out["heap"] = ESP.getFreeHeap(); out["x"] = x; out["y"] = y;
}
