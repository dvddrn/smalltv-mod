#pragma once
#include <stdint.h>
#include <math.h>
#include <algorithm>

// Fixed-size device overlay, with no framebuffer or heap allocation. Sampling
// is independent of drawing so displaying the graph cannot inflate scene FPS.
class FpsGraph {
public:
  static constexpr int size = 56, left = 172, top = 12, columns = 26, plot = 52;
  static uint16_t colorFor(float fps) {
    return fps >= 30 ? 0x07e0 : fps >= 25 ? 0xfd20 : 0xf800;
  }
  void setEnabled(bool value) {
    if (value != enabled_) {
      enabled_ = value;
      ++revision_;
    }
  }
  bool enabled() const {
    return enabled_;
  }
  uint32_t visibleRevision() const {
    return enabled_ ? revision_ : 0;
  }
  void reset() {
    next_ = count_ = 0;
    ++revision_;
  }
  void record(float fps) {
    if (!isfinite(fps) || fps < 0)
      fps = 0;
    history_[next_] = fps;
    next_ = (next_ + 1) % columns;
    if (count_ < columns)
      ++count_;
    ++revision_;
  }
  uint8_t count() const {
    return count_;
  }
  float latest() const {
    return count_ ? ago(0) : 0;
  }
  float ago(unsigned age) const {
    return age < count_ ? history_[(next_ + columns - 1 - age) % columns] : 0;
  }
  uint16_t pixel(int x, int y) const {
    const int dx = x - left, dy = y - top;
    if (dx == 0 || dy == 0 || dx == size - 1 || dy == size - 1)
      return 0x528a;
    if (dx < 2 || dx >= size - 2 || dy < 2 || dy >= size - 2)
      return 0x0841;
    const unsigned age = columns - 1 - (dx - 2) / 2;
    if (age >= count_)
      return 0x0841;
    const float fps = ago(age);
    const int height = std::max(1, int(std::min(40.f, fps) * plot / 40.f));
    return dy >= size - 2 - height ? colorFor(fps) : 0x0841;
  }
  // RGB565 colors are tinted by the caller alongside other scene pixels.
  void compositeRow(uint16_t* row, int x, int y, int width) const {
    if (!enabled_ || y < top || y >= top + size)
      return;
    const int first = std::max(x, int(left)), last = std::min(x + width, left + size);
    for (int sx = first; sx < last; ++sx)
      row[sx - x] = pixel(sx, y);
  }

private:
  float history_[columns] = {};
  uint32_t revision_ = 1;
  uint8_t next_ = 0, count_ = 0;
  bool enabled_ = false;
};
