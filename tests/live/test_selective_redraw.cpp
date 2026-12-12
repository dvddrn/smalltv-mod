#include "../../games/platformer/PlatformerGame.h"
#include <array>
#include <cassert>
#include <iostream>

uint32_t testMillis = 0;
using Screen = std::array<uint16_t, 240 * 240>;
Screen selectivePixels = {}, referencePixels = {};
Screen* target = &selectivePixels;
int windowX, windowY, windowWidth, windowHeight, offset;
uint64_t transferred = 0;
void gfxBlitRegionBegin(int x, int y, int w, int h) {
  assert(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= 240 && y + h <= 240);
  windowX = x;
  windowY = y;
  windowWidth = w;
  windowHeight = h;
  offset = 0;
}
void gfxBlitRow(uint16_t* row, uint32_t length) {
  assert(offset + int(length) <= windowWidth * windowHeight);
  transferred += length;
  for (uint32_t i = 0; i < length; ++i, ++offset)
    (*target)[(windowY + offset / windowWidth) * 240 + windowX + offset % windowWidth] = row[i];
}
void gfxBlitEnd() {
  assert(offset == windowWidth * windowHeight);
}
int main() {
  platformer::Game selective, reference;
  FpsGraph graph;
  selective.reset(0);
  reference.reset(0);
  reference.setSelectiveRedraw(false);
  int scenes = 0;
  uint64_t selectiveTotal = 0;
  for (int x : {48,  49,  50,  70,   83,   84,   85,   87,   100, 150, 240,
                340, 500, 700, 1100, 2190, 2200, 2199, 1800, 340, 84,  0}) {
    for (int y : {176, 165, 100, 42, 0, 232, 176}) {
      for (int frame = 0; frame < 2; ++frame) {
        testMillis += 40;
        selective.sim.x = reference.sim.x = x;
        selective.sim.y = reference.sim.y = y;
        selective.sim.vx = reference.sim.vx = 90;
        selective.sim.walk = reference.sim.walk = frame * 8;
        // Force graph transitions through sky, cloud and moving sprite poses.
        graph.setEnabled(scenes % 5 < 3);
        graph.record(scenes % 41);
        target = &selectivePixels;
        transferred = 0;
        selective.draw(&graph);
        selectiveTotal += transferred;
        target = &referencePixels;
        reference.invalidate();
        reference.draw(&graph);
        assert(selectivePixels == referencePixels);
        ++scenes;
      }
    }
  }
  // Graph-only updates invalidate only intersecting cached tiles, and their
  // later full-scene comparisons must still restore exactly the same pixels.
  for (int i = 0; i < 10; ++i) {
    testMillis += 1100;
    graph.setEnabled(i % 2);
    graph.record(i * 5);
    target = &selectivePixels;
    selective.draw(&graph);
    target = &referencePixels;
    reference.invalidate();
    reference.draw(&graph);
    assert(selectivePixels == referencePixels);
  }
  // External screen writes and toggling the fallback must force a repaint.
  for (bool enabled : {false, true, false, true}) {
    selectivePixels.fill(0x1234);
    selective.setSelectiveRedraw(enabled);
    selective.invalidate();
    target = &selectivePixels;
    selective.draw(&graph);
    assert(selectivePixels == referencePixels);
  }
  std::cout << scenes << " scenes match full redraw pixel-for-pixel; selective sent "
            << selectiveTotal << " vs " << uint64_t(scenes) * 57600 << " pixels; cache "
            << sizeof(platformer::TileHistory) << " bytes.\n";
}
