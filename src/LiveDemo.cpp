#include "LiveDemo.h"
#include "Pong.h"
#include "FpsGraph.h"
#include "../games/platformer/PlatformerGame.h"
#include "Gfx.h"
#include <Arduino_GFX_Library.h>

namespace {
bool enabled = false, dirty = true, idleDirty = true;
int x = 120, y = 140, oldX = -1, oldY = -1, oldBall = -1;
uint32_t nextFrame = 0, started = 0, frames = 0, maxDraw = 0, lastDraw = 0;
uint64_t totalDraw = 0;
uint32_t lastFrame = 0, maxGap = 0;
uint32_t fpsWindowStart = 0, fpsWindowFrames = 0;
float recentFps = 0;
bool fpsDirty = true;
bool pongMode = false, platformMode = false;
platformer::Game platformGame;
Pong pong;
FpsGraph fpsGraph;
int oldPaddle = -1, oldCpu = -1, oldPX = -1, oldPY = -1;
uint32_t physicsAt = 0;
char text[33] = "Drag on your phone";
void drawFpsGraph() {
  uint16_t band[FpsGraph::size * 4];
  gfxBlitRegionBegin(FpsGraph::left, FpsGraph::top, FpsGraph::size, FpsGraph::size);
  for (int y = FpsGraph::top; y < FpsGraph::top + FpsGraph::size; y += 4) {
    for (int r = 0; r < 4; ++r)
      for (int x = 0; x < FpsGraph::size; ++x)
        band[r * FpsGraph::size + x] = gfxTint(fpsGraph.pixel(FpsGraph::left + x, y + r));
    gfxBlitRow(band, FpsGraph::size * 4);
  }
  gfxBlitEnd();
}
} // namespace
void livePlatformInput(int move, uint32_t jumpSequence) {
  if (platformMode)
    platformGame.input(move, jumpSequence, millis());
}
bool liveActive() {
  return enabled;
}
void liveSetSelectiveRedraw(bool value) {
  platformGame.setSelectiveRedraw(value);
}
void liveSetDebugUi(bool value) {
  if (value == fpsGraph.enabled())
    return;
  fpsGraph.setEnabled(value);
  // Platformer recomposes its rectangle; the other demos need a clean redraw.
  if (!platformMode)
    dirty = true;
}
void liveSetGame(const char* game, bool restart) {
  const bool wanted = strcmp(game, "pong") == 0;
  const bool platformWanted = strcmp(game, "platformer") == 0;
  if (wanted != pongMode || platformWanted != platformMode || restart) {
    platformMode = platformWanted;
    platformGame.reset(millis());
    fpsGraph.reset();
    pongMode = wanted;
    pong.reset();
    physicsAt = millis();
    dirty = true;
  }
}
void liveResetStats() {
  fpsGraph.reset();
  started = millis();
  frames = maxDraw = lastDraw = maxGap = lastFrame = 0;
  totalDraw = 0;
  fpsWindowStart = started;
  fpsWindowFrames = 0;
  recentFps = 0;
  fpsDirty = true;
}
void liveSetEnabled(bool value) {
  if (value && !enabled) {
    dirty = true;
    oldX = oldY = oldBall = -1;
    nextFrame = 0;
    liveResetStats();
  }
  if (value && !enabled) {
    physicsAt = millis();
    platformGame.reset(millis());
  }
  if (enabled && !value) {
    idleDirty = true;
    platformGame.release();
  }
  enabled = value;
}
void liveSetPosition(int nx, int ny) {
  x = constrain(nx, 16, 224);
  y = constrain(ny, 65, 204);
  pong.target(y);
}
void liveSetText(const char* value) {
  size_t n = 0;
  for (; *value && n < sizeof(text) - 1; ++value)
    if (*value >= 32 && *value <= 126)
      text[n++] = *value;
  text[n] = 0;
  dirty = true;
}
void liveRender() {
  if (!enabled)
    return;
  const uint32_t begin = micros(), now = millis();
  auto* g = gfxDev();
  if (platformMode)
    platformGame.update(now);
  if (pongMode) {
    // Bound catch-up after a stall; fixed substeps make physics independent of requests.
    uint32_t elapsed = now - physicsAt;
    physicsAt = now;
    if (elapsed > 100)
      elapsed = 100;
    const uint8_t oldYou = pong.you, oldOpponent = pong.opponent;
    while (elapsed) {
      uint32_t part = elapsed > 8 ? 8 : elapsed;
      pong.step(part / 1000.0f);
      elapsed -= part;
    }
    if (pong.you != oldYou || pong.opponent != oldOpponent)
      dirty = true;
  }
  if (dirty) {
    if (!platformMode)
      g->fillScreen(C_BLACK);
    if (platformMode) {
      platformGame.invalidate();
    } else if (pongMode) {
      char score[32];
      snprintf(score, sizeof(score), "YOU %u : %u CPU", pong.you, pong.opponent);
      gfxDrawCentered(score, 10, 2, C_GREEN);
      g->drawFastHLine(8, 56, 224, C_DGRAY);
      g->drawFastHLine(8, 212, 224, C_DGRAY);
      gfxDrawCentered(pong.finished
                          ? (pong.you >= 7 ? "YOU WIN! Tap New game" : "CPU WINS! Tap New game")
                          : "Drag up/down / first to 7",
                      225, 1, C_WHITE);
      oldPaddle = oldCpu = oldPX = oldPY = -1;
    } else {
      gfxDrawCentered("GEEKTV PLAY LAB", 10, 2, C_GREEN);
      g->drawRect(8, 55, 224, 157, C_DGRAY);
      gfxDrawCentered(text, 225, 1, C_WHITE);
    }
    dirty = false;
    oldX = oldY = oldBall = -1;
    fpsDirty = true;
  }
  bool fpsWindowUpdated = false;
  // A short-window render rate, calculated here without any browser polling.
  ++fpsWindowFrames;
  const uint32_t windowMs = now - fpsWindowStart;
  if (windowMs >= 1000) {
    fpsWindowUpdated = true;
    recentFps = fpsWindowFrames * 1000.0f / windowMs;
    fpsWindowStart = now;
    fpsWindowFrames = 0;
    fpsDirty = true;
  }
  if (fpsDirty) {
    // Platformer owns the full panel. Keep all rate calculations and telemetry,
    // but draw the local overlay only for Debug/Pong.
    if (!platformMode) {
      char label[40];
      if (recentFps > 0)
        snprintf(label, sizeof(label), "%.1f FPS / 30 target", double(recentFps));
      else
        snprintf(label, sizeof(label), "FPS measuring... / 30 target");
      g->fillRect(0, 32, 240, 16, C_BLACK);
      gfxDrawCentered(label, 34, 1, C_GRAY);
    }
    fpsDirty = false;
  }
  if (platformMode) {
    platformGame.draw(&fpsGraph);
  } else if (pongMode) {
    if (oldPaddle >= 0)
      g->fillRect(16, oldPaddle - 16, 6, 33, C_BLACK);
    if (oldCpu >= 0)
      g->fillRect(218, oldCpu - 16, 6, 33, C_BLACK);
    if (oldPX >= 0)
      g->fillRect(oldPX - 3, oldPY - 3, 7, 7, C_BLACK);
    int py = int(pong.player), cy = int(pong.cpu), bx = int(pong.bx), by = int(pong.by);
    g->fillRect(16, py - 16, 6, 33, C_GREEN);
    g->fillRect(218, cy - 16, 6, 33, C_WHITE);
    if (!pong.finished)
      g->fillCircle(bx, by, 3, C_YELLOW);
    oldPaddle = py;
    oldCpu = cy;
    oldPX = bx;
    oldPY = by;
  } else {
    // Only redraw the moving objects, not a 115 KB full-screen framebuffer.
    if (oldX >= 0)
      g->fillRect(oldX - 6, oldY - 6, 13, 13, C_BLACK);
    if (oldBall >= 0)
      g->fillRect(oldBall - 4, 111, 9, 9, C_BLACK);
    const uint32_t phase = (now / 8) % 416;
    const int ball = 16 + (phase <= 208 ? phase : 416 - phase);
    g->fillCircle(ball, 115, 4, C_YELLOW);
    g->fillRect(x - 6, y - 6, 13, 13, C_GREEN);
    oldX = x;
    oldY = y;
    oldBall = ball;
  }
  // Sample the scene's own counter after its window update. Drawing the graph
  // never increments that counter; a new sample appears on the next scene pass.
  if (fpsWindowUpdated)
    fpsGraph.record(platformMode ? platformGame.sceneFps() : recentFps);
  if (!platformMode && fpsGraph.enabled())
    drawFpsGraph();
  lastDraw = micros() - begin;
  totalDraw += lastDraw;
  if (lastDraw > maxDraw)
    maxDraw = lastDraw;
  if (lastFrame && now - lastFrame > maxGap)
    maxGap = now - lastFrame;
  lastFrame = now;
  ++frames;
  nextFrame = platformMode ? now + 33 : millis() + 33;
}
void liveService() {
  if (enabled && int32_t(millis() - nextFrame) >= 0)
    liveRender();
}
void liveStats(JsonObject out) {
  const uint32_t elapsed = millis() - started;
  out["active"] = enabled;
  out["frames"] = frames;
  out["elapsedMs"] = elapsed;
  out["fps"] = elapsed ? frames * 1000.0 / elapsed : 0;
  out["recentFps"] = recentFps;
  out["lastDrawUs"] = lastDraw;
  out["meanDrawUs"] = frames ? double(totalDraw) / frames : 0;
  out["maxDrawUs"] = maxDraw;
  out["maxFrameGapMs"] = maxGap;
  out["debugUi"] = fpsGraph.enabled();
  out["fpsGraphSamples"] = fpsGraph.count();
  out["fpsGraphFps"] = fpsGraph.latest();
  out["game"] = platformMode ? "platformer" : pongMode ? "pong" : "debug";
  if (platformMode) {
    platformGame.profile(out["renderProfile"].to<JsonObject>());
    out["inputMove"] = platformGame.inputDirection();
    out["inputAgeMs"] = platformGame.inputAge(millis());
    out["playerX"] = platformGame.sim.x;
    out["playerY"] = platformGame.sim.y;
    out["grounded"] = platformGame.sim.grounded;
    out["facingRight"] = platformGame.sim.facingRight;
    out["velocityX"] = platformGame.sim.vx;
    out["jumpSeq"] = platformGame.jumpSequence();
  }
  if (pongMode) {
    out["you"] = pong.you;
    out["cpu"] = pong.opponent;
    out["finished"] = pong.finished;
    out["paddleY"] = pong.player;
    out["ballX"] = pong.bx;
    out["ballY"] = pong.by;
  }
  out["heap"] = ESP.getFreeHeap();
  out["x"] = x;
  out["y"] = y;
}

void liveInvalidate() {
  dirty = true;
  idleDirty = true;
  fpsDirty = true;
}
void liveShowIdle(const char* ip) {
  static char lastIP[16] = "";
  if (!idleDirty && strcmp(lastIP, ip) == 0)
    return;
  strlcpy(lastIP, ip, sizeof(lastIP));
  idleDirty = false;
  gfxDev()->fillScreen(C_BLACK);
  const uint8_t size = gfxFitSize(ip, TFT_WIDTH - 16, 2);
  gfxDrawCentered(ip, (TFT_HEIGHT - GFX_FONT_H * size) / 2, size, C_WHITE);
}
