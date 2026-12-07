// Fuzz polyscope::registerVolumeGrid / registerSparseVolumeGrid + scalar/color quantities and the
// marching-cubes isosurface (registerIsosurfaceAsMesh), rendered on the mock backend.
#include "fuzz_common.h"
#include "polyscope/sparse_volume_grid.h"
#include "polyscope/volume_grid.h"

static glm::vec3 v3(FuzzedDataProvider& fdp) {
  return {psfuzz::consumeFloat(fdp), psfuzz::consumeFloat(fdp), psfuzz::consumeFloat(fdp)};
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  psfuzz::initOnce();
  FuzzedDataProvider fdp(data, size);

  try {
    if (fdp.ConsumeBool()) {
      // VolumeGrid never validates gridNodeDim: a dimension of 0 or 1 underflows gridCellDim (dim - 1u)
      // and crashes marching cubes at once (MC.h:234). Keep 0/1 reachable (1 in 16) but mostly use
      // 2..16 so the instant crash doesn't hide the deeper grid and isosurface code.
      auto gridDim = [&]() -> uint32_t {
        if (fdp.ConsumeIntegralInRange<uint8_t>(0, 15) == 0) return fdp.ConsumeIntegralInRange<uint32_t>(0, 1);
        return fdp.ConsumeIntegralInRange<uint32_t>(2, 16);
      };
      uint32_t dx = gridDim(), dy = gridDim(), dz = gridDim();
      glm::uvec3 dim{dx, dy, dz};
      polyscope::VolumeGrid* g = polyscope::registerVolumeGrid("g", dim, v3(fdp), v3(fdp));
      size_t nNodes = (size_t)dim.x * dim.y * dim.z;
      size_t nCells = (size_t)(dim.x ? dim.x - 1 : 0) * (dim.y ? dim.y - 1 : 0) * (dim.z ? dim.z - 1 : 0);
      size_t nOps = fdp.ConsumeIntegralInRange<size_t>(0, 6);
      for (size_t i = 0; i < nOps && fdp.remaining_bytes() > 0; i++) {
        std::string name = "q" + std::to_string(i);
        switch (fdp.ConsumeIntegralInRange<int>(0, 2)) {
        case 0: {
          auto* q = g->addNodeScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nNodes)), psfuzz::consumeDataType(fdp));
          q->setEnabled(true);
          if (fdp.ConsumeBool()) {
            q->setIsosurfaceLevel(psfuzz::consumeFloat(fdp));
            q->setIsosurfaceVizEnabled(true);
            if (fdp.ConsumeBool()) q->registerIsosurfaceAsMesh("iso" + std::to_string(i));
          }
          break;
        }
        case 1: g->addCellScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nCells)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
        case 2: {
          polyscope::SlicePlane* sp = polyscope::addSlicePlane();
          sp->setPose(v3(fdp), v3(fdp));
          break;
        }
        }
      }
    } else {
      size_t nC = fdp.ConsumeIntegralInRange<size_t>(0, 64);
      std::vector<glm::ivec3> cells(nC);
      for (auto& c : cells)
        c = {fdp.ConsumeIntegralInRange<int>(-8, 8), fdp.ConsumeIntegralInRange<int>(-8, 8), fdp.ConsumeIntegralInRange<int>(-8, 8)};
      polyscope::SparseVolumeGrid* g = polyscope::registerSparseVolumeGrid("s", v3(fdp), v3(fdp), cells);
      size_t nOps = fdp.ConsumeIntegralInRange<size_t>(0, 6);
      for (size_t i = 0; i < nOps && fdp.remaining_bytes() > 0; i++) {
        std::string name = "q" + std::to_string(i);
        switch (fdp.ConsumeIntegralInRange<int>(0, 3)) {
        case 0: g->addCellScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nC)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
        case 1: g->addCellColorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nC)))->setEnabled(true); break;
        case 2:
        case 3: {
          size_t nN = fdp.ConsumeIntegralInRange<size_t>(0, 8 * nC + 2);
          std::vector<glm::ivec3> idx(nN);
          for (auto& c : idx)
            c = {fdp.ConsumeIntegralInRange<int>(-8, 9), fdp.ConsumeIntegralInRange<int>(-8, 9), fdp.ConsumeIntegralInRange<int>(-8, 9)};
          size_t nVals = psfuzz::consumeLen(fdp, nN);
          if (fdp.ConsumeBool())
            g->addNodeScalarQuantity(name, idx, psfuzz::consumeScalars(fdp, nVals))->setEnabled(true);
          else
            g->addNodeColorQuantity(name, idx, psfuzz::consumeVec3s(fdp, nVals))->setEnabled(true);
          break;
        }
        }
      }
    }
    psfuzz::tick();
  } catch (const std::exception&) {
  }
  psfuzz::resetAfterInput();
  return 0;
}
