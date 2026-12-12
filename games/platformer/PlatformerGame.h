#pragma once
#include "Simulation.h"
#include "Sprite.h"
#include "Gfx.h"
#include "FpsGraph.h"
#include <algorithm>
#include <ArduinoJson.h>
namespace platformer {
class Game {
public:
  Simulation sim;
  void reset(uint32_t now) {
    sim.reset();
    lastTime = now;
    lastInput = now;
    move = 0;
    lastJump = 0;
    painted = false;
    paints = overlayPaints = 0;
    previousGraphRevision = 0;
    paintUs = terrainUs = objectsUs = transferUs = yieldUs = 0;
    paintWindowStart = now;
    paintWindowCount = 0;
    paintFps = 0;
  }
  void input(int direction, uint32_t jumpSequence, uint32_t now) {
    move = direction;
    lastInput = now;
    if (jumpSequence != lastJump) {
      lastJump = jumpSequence;
      sim.jump();
    }
  }
  uint32_t jumpSequence() const {
    return lastJump;
  }
  int inputDirection() const {
    return move;
  }
  uint32_t inputAge(uint32_t now) const {
    return now - lastInput;
  }
  void release() {
    move = 0;
  }
  void update(uint32_t now) {
    uint32_t elapsed = now - lastTime;
    lastTime = now;
    if (now - lastInput > 500)
      move = 0;
    if (elapsed > 100)
      elapsed = 100;
    while (elapsed) {
      uint32_t t = elapsed > 8 ? 8 : elapsed;
      sim.step(t / 1000.f, move);
      elapsed -= t;
    }
  }
  void invalidate() {
    painted = false;
  }
  float sceneFps() const {
    return paintFps;
  }
  void profile(JsonObject out) const {
    out["scenePaints"] = paints;
    out["overlayPaints"] = overlayPaints;
    out["sceneFps"] = paintFps;
    out["paintUs"] = double(paintUs);
    out["terrainUs"] = double(terrainUs);
    out["objectsUs"] = double(objectsUs);
    out["transferUs"] = double(transferUs);
    out["yieldUs"] = double(yieldUs);
  }
  void draw(const FpsGraph* graph = nullptr) {
    const uint32_t now = millis(), windowMs = now - paintWindowStart;
    if (windowMs >= 1000) {
      paintFps = paintWindowCount * 1000.f / windowMs;
      paintWindowCount = 0;
      paintWindowStart = now;
    }
    const int camera = int(fmaxf(0, sim.x - 84));
    const int px = int(sim.x) - camera, py = int(sim.y);
    const int frame = sim.grounded && fabsf(sim.vx) > 8 ? int(sim.walk / 7) % 2 : 0;
    const bool sceneChanged = !painted || px != previousX || py != previousY ||
                              camera != previousCamera || frame != previousFrame;
    const uint32_t graphRevision = graph ? graph->visibleRevision() : 0;
    if (!sceneChanged && graphRevision == previousGraphRevision)
      return;
    // Restore/recompose just the graph rectangle while the game is stationary,
    // including when it is hidden. These writes are not scene FPS samples.
    const int left = sceneChanged ? 0 : FpsGraph::left, width = sceneChanged ? 240 : FpsGraph::size;
    const int firstRow = sceneChanged ? 0 : FpsGraph::top,
              lastRow = sceneChanged ? 240 : FpsGraph::top + FpsGraph::size;
    uint32_t terrainTime = 0, objectsTime = 0, transferTime = 0, yieldTime = 0;
    const uint32_t paintStarted = micros();
    // Four rows at a time: 1,920 bytes, no full framebuffer and no black erase flicker.
    static uint16_t band[240 * 4];
    uint32_t t = micros();
    // Correct each palette colour once, not once for every pixel.
    const uint16_t sky = gfxTint(0x0843), ridge = gfxTint(0x10e7), grass = gfxTint(0x76a8);
    const uint16_t dirt0 = gfxTint(0x6243), dirt1 = gfxTint(0x51c2), star = gfxTint(0x6bb2);
    uint16_t palette[128] = {};
    for (char c : {'H', 'S', 'E', 'B', 'D', 'K'})
      palette[int(c)] = gfxTint(colour(c));
    // The ridge depends on x/camera, never on the row. Previously its divisions
    // were repeated for every row in the column, even in the flat sky and ground.
    uint8_t ridgeTop[240];
    for (int sx = 0; sx < 240; ++sx)
      ridgeTop[sx] = 190 - abs(((sx + camera / 2) % 96) - 48) / 3;
    terrainTime += micros() - t;
    t = micros();
    gfxBlitRegionBegin(left, firstRow, width, lastRow - firstRow);
    transferTime += micros() - t;
    for (int top = firstRow; top < lastRow; top += 4) {
      int rows = 4;
      for (int r = 0; r < rows; ++r) {
        int sy = top + r;
        uint16_t* row = band + r * width;
        t = micros();
        if (sy < 174)
          std::fill_n(row, width, sky);
        else if (sy < 190) {
          for (int sx = left; sx < left + width; ++sx)
            row[sx - left] = sy >= ridgeTop[sx] ? ridge : sky;
        } else if (sy < Simulation::ground)
          std::fill_n(row, width, ridge);
        else if (sy < Simulation::ground + 4)
          std::fill_n(row, width, grass);
        else {
          // Fill checkerboard runs; integer division once per row/run, not pixel.
          int sx = 0, wx = camera + left;
          const int parity = (sy - Simulation::ground) / 6;
          while (sx < width) {
            int run = std::min(12 - wx % 12, width - sx);
            std::fill_n(row + sx, run, ((wx / 12 + parity) & 1) ? dirt1 : dirt0);
            sx += run;
            wx += run;
          }
        }
        terrainTime += micros() - t;
        t = micros();
        // Composite sparse objects onto the row, rather than testing all objects per pixel.
        for (int cell = camera / 4 / 24; cell <= (239 + camera / 4) / 24; ++cell) {
          int starX = cell * 24 + ((cell * 17 + 7) % 21) - camera / 4,
              starY = 11 + ((cell * 37 + 19) % 149);
          if (abs(sy - starY) <= 1)
            for (int dx = -1; dx <= 1; ++dx)
              if ((dx == 0 || sy == starY) && starX + dx >= left && starX + dx < left + width)
                row[starX + dx - left] = star;
        }
        for (const auto& p : platforms)
          if (sy >= p.y && sy < p.y + 7) {
            int start = p.x - camera, end = start + p.w;
            start = std::max(start, left);
            end = std::min(end, left + width);
            for (int sx = start; sx < end; ++sx)
              row[sx - left] = (sy < p.y + 3 ? grass : dirt0);
          }
        int hy = sy - py;
        if (hy >= 0 && hy < 32)
          for (int hx = 0; hx < 24; ++hx) {
            int sx = px + hx;
            if (sx < left || sx >= left + width)
              continue;
            int sourceX = hx / 2;
            if (hy >= 24 && frame) {
              if (sourceX < 6)
                --sourceX;
              else
                ++sourceX;
            }
            if (sourceX >= 0 && sourceX < 12) {
              char v = pgm_read_byte(&hero[hy / 2][sourceX]);
              if (v != '.')
                row[sx - left] = palette[int(v)];
            }
          }
        if (graph && graph->enabled() && sy >= FpsGraph::top &&
            sy < FpsGraph::top + FpsGraph::size) {
          // Compose before tinting the graph's few pixels; scene colors above
          // have already passed through the display's color correction.
          graph->compositeRow(row, left, sy, width);
          for (int sx = std::max(left, int(FpsGraph::left));
               sx < std::min(left + width, FpsGraph::left + FpsGraph::size); ++sx)
            row[sx - left] = gfxTint(row[sx - left]);
        }
        objectsTime += micros() - t;
      }
      t = micros();
      gfxBlitRow(band, rows * width);
      transferTime += micros() - t;
      t = micros();
      yield();
      yieldTime += micros() - t;
    }
    t = micros();
    gfxBlitEnd();
    transferTime += micros() - t;
    if (sceneChanged) {
      paintUs += micros() - paintStarted;
      terrainUs += terrainTime;
      objectsUs += objectsTime;
      transferUs += transferTime;
      yieldUs += yieldTime;
      ++paints;
      ++paintWindowCount;
    } else
      ++overlayPaints;
    previousGraphRevision = graphRevision;
    painted = true;
    previousX = px;
    previousY = py;
    previousCamera = camera;
    previousFrame = frame;
  }

private:
  int move = 0, previousX = -1, previousY = -1, previousCamera = -1, previousFrame = -1;
  uint32_t lastInput = 0, lastTime = 0, lastJump = 0;
  uint32_t paints = 0, overlayPaints = 0, previousGraphRevision = 0, paintWindowStart = 0,
           paintWindowCount = 0;
  float paintFps = 0;
  uint64_t paintUs = 0, terrainUs = 0, objectsUs = 0, transferUs = 0, yieldUs = 0;
  bool painted = false;
};
} // namespace platformer
