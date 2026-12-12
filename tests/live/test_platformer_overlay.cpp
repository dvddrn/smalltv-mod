#include "../../games/platformer/PlatformerGame.h"
#include <cassert>
#include <array>
uint32_t testMillis = 0;
std::array<uint16_t, 240 * 240> pixels;
int windowX, windowY, windowWidth, windowHeight, offset, windows = 0;
void gfxBlitRegionBegin(int x, int y, int w, int h) {
  assert(x >= 0 && y >= 0 && x + w <= 240 && y + h <= 240);
  windowX = x;
  windowY = y;
  windowWidth = w;
  windowHeight = h;
  offset = 0;
  ++windows;
}
void gfxBlitRow(uint16_t* row, uint32_t length) {
  assert(offset + int(length) <= windowWidth * windowHeight);
  for (uint32_t i = 0; i < length; ++i, ++offset)
    pixels[(windowY + offset / windowWidth) * 240 + windowX + offset % windowWidth] = row[i];
}
void gfxBlitEnd() {
  assert(offset == windowWidth * windowHeight);
}
double stat(platformer::Game& game, const char* key) {
  std::map<std::string, double> values;
  game.profile({&values});
  return values[key];
}
int main() {
  platformer::Game game;
  FpsGraph graph;
  game.reset(0);
  game.draw(&graph);
  auto baseline = pixels;
  assert(stat(game, "scenePaints") == 1);
  graph.record(25);
  graph.setEnabled(true);
  game.draw(&graph);
  assert(windowX == FpsGraph::left && windowY == FpsGraph::top && windowWidth == 56 &&
         windowHeight == 56);
  assert(stat(game, "scenePaints") == 1 && stat(game, "overlayPaints") == 1);
  for (int y = 0; y < 240; ++y)
    for (int x = 0; x < 240; ++x) {
      bool inside = x >= FpsGraph::left && x < FpsGraph::left + 56 && y >= FpsGraph::top &&
                    y < FpsGraph::top + 56;
      assert(pixels[y * 240 + x] == (inside ? gfxTint(graph.pixel(x, y)) : baseline[y * 240 + x]));
    }
  // Idle chart updates must not create self-generated game FPS.
  testMillis = 1100;
  graph.record(0);
  game.draw(&graph);
  testMillis = 2200;
  graph.record(0);
  game.draw(&graph);
  assert(game.sceneFps() == 0 && stat(game, "scenePaints") == 1);
  graph.setEnabled(false);
  game.draw(&graph);
  assert(pixels == baseline);
  int before = windows;
  graph.record(30);
  game.draw(&graph);
  assert(windows == before);
  // Turning off restores the exact underlying scene at different camera/hero
  // positions, without resetting the player or repainting the full screen.
  for (int x : {0, 84, 340, 2200})
    for (int y : {0, 42, 110, 176}) {
      graph.setEnabled(true);
      game.sim.x = x;
      game.sim.y = y;
      game.invalidate();
      game.draw(&graph);
      const auto paints = stat(game, "scenePaints");
      graph.setEnabled(false);
      game.draw(&graph);
      auto restored = pixels;
      assert(stat(game, "scenePaints") == paints && game.sim.x == x && game.sim.y == y);
      platformer::Game reference;
      reference.reset(testMillis);
      reference.sim.x = x;
      reference.sim.y = y;
      reference.draw();
      assert(restored == pixels);
    }
}
