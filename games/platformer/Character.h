#pragma once
namespace platformer {
// Peppa's size only. The original sprite used 2 display pixels per source pixel;
// 4 doubles her width/height while keeping scenery, camera and physics at 1x.
struct Character {
  static constexpr int sourceWidth = 12, sourceHeight = 16;
  static constexpr int pixelScale = 4;
  static constexpr int width = sourceWidth * pixelScale;
  static constexpr int height = sourceHeight * pixelScale;
};
} // namespace platformer
