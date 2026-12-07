// Shared setup for the polyscope fuzz harnesses (mayhem integration).
// Every harness runs on polyscope's headless "openGL_mock" backend, initialised once.
// State kept across inputs on purpose: the polyscope context itself (backend, built-in colormaps,
// materials, view). Each harness removes every structure, slice plane and queued warning it created
// after each input, and restores polyscope's process-global PersistentValue caches
// (include/polyscope/persistent_value.h; keyed by structure/quantity name, they would otherwise
// carry one input's setter values -- isosurface level, enabled flags, colors -- into the next input's
// defaults) to the snapshot taken right after init, so an input's result depends only on that input.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
#include <stdexcept>
#include <array>
#include <tuple>
#include <unordered_map>
#include <cstring>
#include <unistd.h>

#include <fuzzer/FuzzedDataProvider.h>

#include "polyscope/polyscope.h"
#include "polyscope/messages.h"
#include "polyscope/options.h"
#include "polyscope/slice_plane.h"
#include "polyscope/persistent_value.h"

namespace psfuzz {

// Snapshot of every PersistentCache<T> instantiated in src/persistent_value.cpp.
template <typename... Ts>
struct PersistentCacheSnapshot {
  std::tuple<std::unordered_map<std::string, Ts>...> maps;
  void take() { maps = std::make_tuple(polyscope::detail::getPersistentCacheRef<Ts>().cache...); }
  void restore() const {
    std::apply([](const auto&... m) { (restoreOne(m), ...); }, maps);
  }
  template <typename T>
  static void restoreOne(const std::unordered_map<std::string, T>& m) {
    polyscope::detail::getPersistentCacheRef<T>().cache = m;
  }
};

using AllPersistentCaches = PersistentCacheSnapshot<
    int32_t, uint64_t, double, float, bool, std::string, glm::vec2, glm::vec3, glm::mat4,
    polyscope::ScaledValue<double>, polyscope::ScaledValue<float>, std::vector<std::string>,
    polyscope::ParamVizStyle, polyscope::BackFacePolicy, polyscope::MeshShadeStyle, polyscope::FilterMode,
    polyscope::IsolineStyle, polyscope::MeshSelectionMode, polyscope::SparseVolumeGridRenderMode>;

inline AllPersistentCaches& persistentSnapshot() {
  static AllPersistentCaches snap;
  return snap;
}

// put every PersistentValue cache back to its post-init contents
inline void restorePersistentCaches() { persistentSnapshot().restore(); }

inline void initOnce() {
  static bool done = false;
  if (done) return;
  done = true;
  polyscope::options::usePrefsFile = false;
  // bad input is reported by throwing (std::runtime_error / std::logic_error) instead of
  // opening a modal error popup loop
  polyscope::options::errorsThrowExceptions = true;
  polyscope::options::verbosity = 0;
  polyscope::init("openGL_mock");
  persistentSnapshot().take();
}

inline void resetAfterInput() {
  try {
    polyscope::removeAllStructures();
  } catch (const std::exception&) {
  }
  try {
    polyscope::removeAllSlicePlanes();
  } catch (const std::exception&) {
  }
  polyscope::clearMessages();
  // after removeAllStructures(): structure destructors must not write back into the restored cache
  restorePersistentCaches();
}

inline float consumeFloat(FuzzedDataProvider& fdp) {
  // mostly small, finite coordinates; occasionally the raw float (inf/nan/huge)
  if (fdp.ConsumeIntegralInRange<uint8_t>(0, 15) == 0) return fdp.ConsumeFloatingPoint<float>();
  return fdp.ConsumeFloatingPointInRange<float>(-10.f, 10.f);
}

inline std::vector<float> consumeScalars(FuzzedDataProvider& fdp, size_t n) {
  std::vector<float> v(n);
  for (auto& x : v) x = consumeFloat(fdp);
  return v;
}

inline std::vector<std::array<float, 3>> consumeVec3s(FuzzedDataProvider& fdp, size_t n) {
  std::vector<std::array<float, 3>> v(n);
  for (auto& p : v) p = {consumeFloat(fdp), consumeFloat(fdp), consumeFloat(fdp)};
  return v;
}

inline std::vector<std::array<float, 2>> consumeVec2s(FuzzedDataProvider& fdp, size_t n) {
  std::vector<std::array<float, 2>> v(n);
  for (auto& p : v) p = {consumeFloat(fdp), consumeFloat(fdp)};
  return v;
}

// a data-array length: usually the expected size, sometimes off by a little (size validation)
inline size_t consumeLen(FuzzedDataProvider& fdp, size_t expected) {
  uint8_t sel = fdp.ConsumeIntegral<uint8_t>();
  if (sel < 224) return expected;
  return (size_t)fdp.ConsumeIntegralInRange<size_t>(0, expected + 4);
}

// an element index for an array of n elements: mostly in range, sometimes n or n+1 (out of range)
inline size_t consumeIndex(FuzzedDataProvider& fdp, size_t n) {
  if (n == 0 || fdp.ConsumeIntegralInRange<uint8_t>(0, 31) == 0) return n + fdp.ConsumeIntegralInRange<size_t>(0, 1);
  return fdp.ConsumeIntegralInRange<size_t>(0, n - 1);
}

inline polyscope::DataType consumeDataType(FuzzedDataProvider& fdp) {
  switch (fdp.ConsumeIntegralInRange<int>(0, 3)) {
  case 0: return polyscope::DataType::STANDARD;
  case 1: return polyscope::DataType::SYMMETRIC;
  case 2: return polyscope::DataType::MAGNITUDE;
  default: return polyscope::DataType::CATEGORICAL;
  }
}

// render a frame on the mock backend; render-path exceptions are reported data errors
inline void tick() { polyscope::frameTick(); }

// write data to a scratch file under $TMPDIR (default /tmp); returns its path
inline std::string writeTemp(const uint8_t* data, size_t size, const char* suffix) {
  const char* tmp = getenv("TMPDIR");
  std::string path = std::string(tmp && *tmp ? tmp : "/tmp") + "/psfuzz-XXXXXX" + suffix;
  std::vector<char> buf(path.begin(), path.end());
  buf.push_back('\0');
  int fd = mkstemps(buf.data(), (int)strlen(suffix));
  if (fd < 0) abort();
  size_t off = 0;
  while (off < size) {
    ssize_t w = write(fd, data + off, size - off);
    if (w <= 0) abort();
    off += (size_t)w;
  }
  close(fd);
  return std::string(buf.data());
}

} // namespace psfuzz
