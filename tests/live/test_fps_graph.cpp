#include "../../src/FpsGraph.h"
#include <cassert>
int main() {
  FpsGraph graph;
  assert(!graph.enabled() && graph.visibleRevision() == 0);
  assert(FpsGraph::colorFor(30) == 0x07e0);
  assert(FpsGraph::colorFor(29.999f) == 0xfd20);
  assert(FpsGraph::colorFor(25) == 0xfd20);
  assert(FpsGraph::colorFor(24.999f) == 0xf800);
  for (int i = 0; i < 35; ++i)
    graph.record(float(i));
  assert(graph.count() == 26 && graph.latest() == 34 && graph.ago(25) == 9);
  uint16_t row[240];
  for (auto& c : row)
    c = 0x1234;
  graph.compositeRow(row, 0, FpsGraph::top + 53, 240);
  assert(row[200] == 0x1234);
  graph.setEnabled(true);
  const auto revision = graph.visibleRevision();
  graph.compositeRow(row, 0, FpsGraph::top + 53, 240);
  assert(row[FpsGraph::left - 1] == 0x1234 && row[FpsGraph::left + FpsGraph::size] == 0x1234);
  assert(row[FpsGraph::left + 52] == 0x07e0); // newest sample at the right
  graph.record(25);
  assert(graph.visibleRevision() != revision);
  assert(graph.pixel(FpsGraph::left + 52, FpsGraph::top + 53) == 0xfd20);
  graph.record(0);
  assert(graph.pixel(FpsGraph::left + 52, FpsGraph::top + 53) == 0xf800);
  assert(graph.pixel(FpsGraph::left + 52, FpsGraph::top + 52) ==
         0x0841); // zero is a one-pixel baseline
  graph.record(NAN);
  assert(graph.latest() == 0);
  graph.setEnabled(false);
  assert(graph.visibleRevision() == 0);
  graph.reset();
  assert(graph.count() == 0 && !graph.enabled());
}
