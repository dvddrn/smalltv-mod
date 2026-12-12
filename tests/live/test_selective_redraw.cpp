#include "../../games/platformer/PlatformerGame.h"
#include <array>
#include <cassert>
#include <iostream>

uint32_t testMillis = 0;
using Screen = std::array<uint16_t, 240 * 240>;
Screen selectivePixels = {}, referencePixels = {};
Screen* target = &selectivePixels;
int windowX, windowY, windowWidth, windowHeight, offset;
uint64_t transferred = 0, solidGroundTransfers = 0;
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
  for (uint32_t i = 0; i < length; ++i, ++offset) {
    const int y = windowY + offset / windowWidth;
    (*target)[y * 240 + windowX + offset % windowWidth] = row[i];
    const int solidStart = (platformer::Simulation::ground + 4 + 3) / 4 * 4;
    if (target == &selectivePixels && y >= solidStart)
      ++solidGroundTransfers;
  }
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
        selective.sim.facingRight = reference.sim.facingRight = scenes % 3 == 0;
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
  // A facing-only change at exactly the same position must redraw the sprite.
  graph.setEnabled(false);
  selective.sim.x = reference.sim.x = 48;
  selective.sim.y = reference.sim.y =
      platformer::Simulation::ground - platformer::Simulation::height;
  selective.sim.walk = reference.sim.walk = 0;
  Screen rightFacing;
  for (bool right : {true, false, true}) {
    selective.sim.facingRight = reference.sim.facingRight = right;
    target = &selectivePixels;
    selective.draw(&graph);
    target = &referencePixels;
    reference.invalidate();
    reference.draw(&graph);
    assert(selectivePixels == referencePixels);
    if (right)
      rightFacing = selectivePixels;
    else {
      assert(selectivePixels != rightFacing);
      const int top = int(selective.sim.y);
      for (int y = 0; y < platformer::Character::height; ++y)
        for (int x = 0; x < platformer::Character::width; ++x) {
          const char pixel = platformer::heroPixel(x / platformer::Character::pixelScale,
                                                   y / platformer::Character::pixelScale, false, 0);
          if (pixel != '.')
            assert(selectivePixels[(top + y) * 240 + 48 + x] == gfxTint(platformer::colour(pixel)));
        }
    }
  }
  // Verify mirrored artwork independently of the full/partial renderer paths.
  for (int frame = 0; frame < 2; ++frame)
    for (int y = 0; y < 16; ++y)
      for (int x = 0; x < 12; ++x)
        assert(platformer::heroPixel(x, y, false, frame) ==
               platformer::heroPixel(11 - x, y, true, frame));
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
  // The shortened earth band is a single color across the full screen.
  // Its uniform interior must disappear from subsequent scrolling transfers.
  graph.setEnabled(false);
  selective.sim.y = platformer::Simulation::ground - platformer::Simulation::height;
  target = &selectivePixels;
  selective.invalidate();
  selective.draw(&graph);
  for (int y = platformer::Simulation::ground + 4; y < 240; ++y)
    for (int x = 0; x < 240; ++x)
      assert(selectivePixels[y * 240 + x] == gfxTint(0xa3a9));
  solidGroundTransfers = 0;
  selective.sim.x = 340;
  selective.draw(&graph);
  assert(solidGroundTransfers == 0);
  std::cout << scenes << " scenes match full redraw pixel-for-pixel; selective sent "
            << selectiveTotal << " vs " << uint64_t(scenes) * 57600 << " pixels; cache "
            << sizeof(platformer::TileHistory) << " bytes.\n";
}
