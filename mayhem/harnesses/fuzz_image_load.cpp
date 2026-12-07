// Fuzz polyscope::loadColorMap / loadStaticMaterial / loadBlendableMaterial: an image file
// (PNG/JPG/HDR/BMP/TGA/GIF/PSD/PIC/PNM via the vendored stb_image) converted to a colormap or a
// matcap material texture (src/render/engine.cpp).
#include "fuzz_common.h"
#include "polyscope/render/color_maps.h"
#include "polyscope/render/engine.h"
#include "polyscope/render/materials.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  psfuzz::initOnce();
  if (size < 1) return 0;
  int mode = data[0] % 3;
  std::string path = psfuzz::writeTemp(data + 1, size - 1, ".img");

  size_t nCmaps = polyscope::render::engine->colorMaps.size();
  size_t nMats = polyscope::render::engine->materials.size();
  try {
    if (mode == 0) {
      polyscope::loadColorMap("fuzz_cmap", path);
    } else if (mode == 1) {
      polyscope::loadStaticMaterial("fuzz_mat", path);
    } else {
      // blendable materials read four files <base>_{r,g,b,k}<ext>; give all four the same image
      std::array<std::string, 4> files{path, path, path, path};
      polyscope::loadBlendableMaterial("fuzz_mat", files);
    }
    psfuzz::tick();
  } catch (const std::exception&) {
  }
  // drop whatever this input registered, so the next input starts from the built-in set
  auto& cm = polyscope::render::engine->colorMaps;
  if (cm.size() > nCmaps) cm.erase(cm.begin() + nCmaps, cm.end());
  auto& mats = polyscope::render::engine->materials;
  if (mats.size() > nMats) mats.erase(mats.begin() + nMats, mats.end());
  polyscope::clearMessages();
  psfuzz::restorePersistentCaches();
  unlink(path.c_str());
  return 0;
}
