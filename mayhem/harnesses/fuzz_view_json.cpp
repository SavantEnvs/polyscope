// Fuzz polyscope::view::setViewFromJson (camera-view JSON deserializer, nlohmann::json) and the
// camera flight / render path it drives on the mock backend.
#include "fuzz_common.h"
#include "polyscope/view.h"

static std::string g_defaultView;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  psfuzz::initOnce();
  if (g_defaultView.empty()) g_defaultView = polyscope::view::getViewAsJson();
  if (size < 1) return 0;
  bool flyTo = data[0] & 1;
  std::string json(reinterpret_cast<const char*>(data + 1), size - 1);
  try {
    polyscope::view::setViewFromJson(json, flyTo);
    psfuzz::tick();
  } catch (const std::exception&) {
  }
  // restore the view state so the next input starts from the same camera
  try {
    polyscope::view::setViewFromJson(g_defaultView, false);
  } catch (const std::exception&) {
  }
  polyscope::view::midflight = false;
  polyscope::clearMessages();
  psfuzz::restorePersistentCaches();
  return 0;
}
