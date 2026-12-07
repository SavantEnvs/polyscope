// Fuzz polyscope::registerVolumeMesh / registerTetMesh / registerHexMesh + quantities, a slice
// plane and the vertex-scalar level set, rendered on the mock backend (src/volume_mesh.cpp cell
// stencils, face dedup, tet subdivision for slicing).
#include "fuzz_common.h"
#include "polyscope/volume_mesh.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  psfuzz::initOnce();
  FuzzedDataProvider fdp(data, size);

  size_t nV = fdp.ConsumeIntegralInRange<size_t>(0, 64);
  auto verts = psfuzz::consumeVec3s(fdp, nV);
  int kind = fdp.ConsumeIntegralInRange<int>(0, 2);
  size_t nC = fdp.ConsumeIntegralInRange<size_t>(0, 32);

  try {
    polyscope::VolumeMesh* m = nullptr;
    if (kind == 0) {
      // general mixed cells: 8 slots, -1 pads tets/prisms/pyramids
      std::vector<std::array<int64_t, 8>> cells(nC);
      for (auto& c : cells) {
        size_t used = fdp.ConsumeIntegralInRange<size_t>(0, 8);
        for (size_t k = 0; k < 8; k++)
          c[k] = k < used ? (int64_t)psfuzz::consumeIndex(fdp, nV) : -1;
      }
      m = polyscope::registerVolumeMesh("v", verts, cells);
    } else if (kind == 1) {
      std::vector<std::array<int64_t, 4>> cells(nC);
      for (auto& c : cells)
        for (auto& x : c) x = fdp.ConsumeIntegralInRange<uint8_t>(0, 63) == 0 ? -1 : (int64_t)psfuzz::consumeIndex(fdp, nV);
      m = polyscope::registerTetMesh("v", verts, cells);
    } else {
      std::vector<std::array<int64_t, 8>> cells(nC);
      for (auto& c : cells)
        for (auto& x : c) x = fdp.ConsumeIntegralInRange<uint8_t>(0, 63) == 0 ? -1 : (int64_t)psfuzz::consumeIndex(fdp, nV);
      m = polyscope::registerHexMesh("v", verts, cells);
    }

    size_t nOps = fdp.ConsumeIntegralInRange<size_t>(0, 8);
    for (size_t i = 0; i < nOps && fdp.remaining_bytes() > 0; i++) {
      std::string name = "q" + std::to_string(i);
      switch (fdp.ConsumeIntegralInRange<int>(0, 7)) {
      case 0: {
        auto* q = m->addVertexScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nV)), psfuzz::consumeDataType(fdp));
        q->setEnabled(true);
        if (fdp.ConsumeBool()) {
          q->setEnabledLevelSet(true);
          q->setLevelSetValue(psfuzz::consumeFloat(fdp));
        }
        break;
      }
      case 1: m->addCellScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nC)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
      case 2: m->addVertexColorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nV)))->setEnabled(true); break;
      case 3: m->addCellColorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nC)))->setEnabled(true); break;
      case 4: m->addVertexVectorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nV)))->setEnabled(true); break;
      case 5: m->addCellVectorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nC)))->setEnabled(true); break;
      case 6: {
        polyscope::SlicePlane* sp = polyscope::addSlicePlane();
        sp->setPose({psfuzz::consumeFloat(fdp), psfuzz::consumeFloat(fdp), psfuzz::consumeFloat(fdp)},
                    {psfuzz::consumeFloat(fdp), psfuzz::consumeFloat(fdp), psfuzz::consumeFloat(fdp)});
        sp->setVolumeMeshToInspect("v");
        break;
      }
      case 7: m->setEdgeWidth(psfuzz::consumeFloat(fdp)); break;
      }
    }
    psfuzz::tick();
  } catch (const std::exception&) {
  }
  psfuzz::resetAfterInput();
  return 0;
}
