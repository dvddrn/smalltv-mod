#pragma once
#include "Simulation.h"
#include "Sprite.h"
#include "render/TileHistory.h"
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
    tileHistory.invalidate();
    pixelsSent = windowsSent = 0;
    compareUs = 0;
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
  void setSelectiveRedraw(bool enabled) {
    if (selectiveRedraw != enabled) {
      selectiveRedraw = enabled;
      invalidate();
    }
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
    out["compareUs"] = double(compareUs);
    out["pixelsSent"] = pixelsSent;
    out["windowsSent"] = windowsSent;
    out["tileCacheBytes"] = sizeof(tileHistory);
    out["selectiveRedraw"] = selectiveRedraw;
    out["tilesChecked"] = tileHistory.checked;
    out["uncacheableTiles"] = tileHistory.uncacheable;
    out["tileEvictions"] = tileHistory.evictions;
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
    uint32_t terrainTime = 0, objectsTime = 0, transferTime = 0, yieldTime = 0, compareTime = 0;
    const bool force = !painted;
    const bool streamingWindow = !sceneChanged || !selectiveRedraw;
    if (!sceneChanged)
      tileHistory.invalidateRegion(left, firstRow, width, lastRow - firstRow);
    const uint32_t paintStarted = micros();
    // Four rows at a time: 1,920 bytes, no full framebuffer and no black erase flicker.
    static uint16_t band[240 * 4];
    uint32_t t = micros();
    // Correct each palette colour once, not once for every pixel.
    const uint16_t sky = gfxTint(SKY), ridge = gfxTint(HILL), grass = gfxTint(GRASS);
    const uint16_t dirt0 = gfxTint(EARTH), dirt1 = gfxTint(EARTH_SHADE);
    const uint16_t cloud = gfxTint(CLOUD), sun = gfxTint(SUN);
    uint16_t palette[128] = {};
    for (char c : {'P', 'N', 'C', 'M', 'W', 'E', 'R', 'K'})
      palette[int(c)] = gfxTint(colour(c));
    // Smooth distant hills move at half the world's speed. Compute once per column.
    uint8_t ridgeTop[240];
    for (int sx = 0; sx < 240; ++sx) {
      const int distance = ((sx + camera / 2) % 192) - 96;
      ridgeTop[sx] = 146 + distance * distance / 210;
    }
    terrainTime += micros() - t;

    if (streamingWindow) {
      t = micros();
      gfxBlitRegionBegin(left, firstRow, width, lastRow - firstRow);
      ++windowsSent;
      transferTime += micros() - t;
    }
    for (int top = firstRow; top < lastRow; top += 4) {
      int rows = 4;
      for (int r = 0; r < rows; ++r) {
        int sy = top + r;
        uint16_t* row = band + r * width;
        t = micros();
        if (sy < 146)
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
        // A sunny daytime sky with gently parallaxing, three-lobed clouds.
        // Fill spans into the same stripe buffer; no extra framebuffer or assets.
        auto span = [&](int x, int length, uint16_t color) {
          const int begin = std::max(x, left), end = std::min(x + length, left + width);
          if (end > begin)
            std::fill_n(row + begin - left, end - begin, color);
        };
        const int sunY = sy - 30;
        if (abs(sunY) <= 14) {
          const int radius = int(sqrtf(float(14 * 14 - sunY * sunY)));
          span(202 - radius, radius * 2 + 1, sun);
        }
        for (int cell = camera / 4 / 112; cell <= (camera / 4 + 239) / 112; ++cell) {
          const int cloudX = cell * 112 + 24 - camera / 4;
          const int cloudY = 48 + (cell % 3) * 23;
          for (int lobe = 0; lobe < 3; ++lobe) {
            const int dy = sy - cloudY + (lobe == 1 ? 5 : 0);
            if (abs(dy) <= 9) {
              const int radius = int(sqrtf(float(81 - dy * dy)));
              span(cloudX + lobe * 11 - radius, radius * 2 + 1, cloud);
            }
          }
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
      bool dirty[TileHistory::columns];
      if (sceneChanged && selectiveRedraw) {
        t = micros();
        for (int column = 0; column < TileHistory::columns; ++column)
          dirty[column] = tileHistory.changed(column, top / TileHistory::tileHeight,
                                              band + column * TileHistory::tileWidth, width, force);
        compareTime += micros() - t;
      }
      t = micros();
      if (streamingWindow) {
        gfxBlitRow(band, rows * width);
        pixelsSent += rows * width;
      } else {
        // Coalesce adjacent changed tiles. The transport sees rectangles, while
        // the scene renderer and its pixel output remain unaware of caching.
        for (int column = 0; column < TileHistory::columns;) {
          if (!dirty[column]) {
            ++column;
            continue;
          }
          const int first = column++;
          while (column < TileHistory::columns && dirty[column])
            ++column;
          const int x = first * TileHistory::tileWidth;
          const int count = (column - first) * TileHistory::tileWidth;
          gfxBlitRegionBegin(x, top, count, rows);
          if (count == width)
            gfxBlitRow(band, rows * width);
          else
            for (int row = 0; row < rows; ++row)
              gfxBlitRow(band + row * width + x, count);
          gfxBlitEnd();
          pixelsSent += rows * count;
          ++windowsSent;
        }
      }
      transferTime += micros() - t;
      t = micros();
      yield();
      yieldTime += micros() - t;
    }
    if (streamingWindow) {
      t = micros();
      gfxBlitEnd();
      transferTime += micros() - t;
    }
    if (sceneChanged) {
      paintUs += micros() - paintStarted;
      terrainUs += terrainTime;
      objectsUs += objectsTime;
      transferUs += transferTime;
      yieldUs += yieldTime;
      compareUs += compareTime;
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
  // RGB565 palette: blue sky, white clouds and cheerful green hills.
  static constexpr uint16_t SKY = 0x55dc;
  static constexpr uint16_t HILL = 0x7e2d;
  static constexpr uint16_t GRASS = 0x96ad;
  static constexpr uint16_t EARTH = 0xa3a9;
  static constexpr uint16_t EARTH_SHADE = 0x9327;
  static constexpr uint16_t CLOUD = 0xffff;
  static constexpr uint16_t SUN = 0xffb3;

  bool selectiveRedraw = true;
  TileHistory tileHistory;
  uint32_t pixelsSent = 0, windowsSent = 0;
  uint64_t compareUs = 0;
  int move = 0, previousX = -1, previousY = -1, previousCamera = -1, previousFrame = -1;
  uint32_t lastInput = 0, lastTime = 0, lastJump = 0;
  uint32_t paints = 0, overlayPaints = 0, previousGraphRevision = 0, paintWindowStart = 0,
           paintWindowCount = 0;
  float paintFps = 0;
  uint64_t paintUs = 0, terrainUs = 0, objectsUs = 0, transferUs = 0, yieldUs = 0;
  bool painted = false;
};
} // namespace platformer
