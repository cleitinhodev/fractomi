#pragma once
#include <algorithm>
#include <functional>
#include <thread>
#include <vector>

namespace r3d {
inline unsigned hwThreads() {
  unsigned n = std::thread::hardware_concurrency();
  return n == 0 ? 4 : std::min(n, 32u);
}
/// Divide [0,n) em blocos e executa fn(begin,end) em várias threads.
inline void parallelFor(size_t n, const std::function<void(size_t, size_t)>& fn, size_t minChunk = 4096) {
  unsigned T = hwThreads();
  size_t chunks = std::min<size_t>(T, (n + minChunk - 1) / std::max<size_t>(minChunk, 1));
  if (chunks <= 1) { if (n) fn(0, n); return; }
  std::vector<std::thread> th;
  th.reserve(chunks);
  for (size_t c = 0; c < chunks; ++c) {
    size_t b = n * c / chunks, e = n * (c + 1) / chunks;
    th.emplace_back([&fn, b, e] { fn(b, e); });
  }
  for (auto& t : th) t.join();
}
}  // namespace r3d
