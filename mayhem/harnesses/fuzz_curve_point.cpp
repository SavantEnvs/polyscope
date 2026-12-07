// Fuzz polyscope::registerCurveNetwork (+Line/Loop/Segments) and registerPointCloud with their
// quantities (src/curve_network*.cpp edge-index validation and node averaging, src/point_cloud*.cpp),
// rendered on the mock backend.
#include "fuzz_common.h"
#include "polyscope/curve_network.h"
#include "polyscope/point_cloud.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  psfuzz::initOnce();
  FuzzedDataProvider fdp(data, size);

  size_t nN = fdp.ConsumeIntegralInRange<size_t>(0, 64);
  auto nodes = psfuzz::consumeVec3s(fdp, nN);

  try {
    if (fdp.ConsumeBool()) {
      polyscope::CurveNetwork* c = nullptr;
      size_t nE = 0;
      switch (fdp.ConsumeIntegralInRange<int>(0, 3)) {
      case 0: {
        nE = fdp.ConsumeIntegralInRange<size_t>(0, 64);
        std::vector<std::array<size_t, 2>> edges(nE);
        for (auto& e : edges) e = {psfuzz::consumeIndex(fdp, nN), psfuzz::consumeIndex(fdp, nN)};
        c = polyscope::registerCurveNetwork("c", nodes, edges);
        break;
      }
      case 1: c = polyscope::registerCurveNetworkLine("c", nodes); nE = nN ? nN - 1 : 0; break;
      case 2: c = polyscope::registerCurveNetworkLoop("c", nodes); nE = nN; break;
      case 3: c = polyscope::registerCurveNetworkSegments("c", nodes); nE = nN / 2; break;
      }
      size_t nOps = fdp.ConsumeIntegralInRange<size_t>(0, 8);
      for (size_t i = 0; i < nOps && fdp.remaining_bytes() > 0; i++) {
        std::string name = "q" + std::to_string(i);
        switch (fdp.ConsumeIntegralInRange<int>(0, 7)) {
        case 0: c->addNodeScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nN)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
        case 1: c->addEdgeScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nE)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
        case 2: c->addNodeColorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nN)))->setEnabled(true); break;
        case 3: c->addEdgeColorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nE)))->setEnabled(true); break;
        case 4: c->addNodeVectorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nN)))->setEnabled(true); break;
        case 5: c->addEdgeVectorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nE)))->setEnabled(true); break;
        case 6: {
          auto* q = c->addNodeScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nN)));
          c->setNodeRadiusQuantity(q, fdp.ConsumeBool());
          break;
        }
        case 7: c->setRadius(psfuzz::consumeFloat(fdp), fdp.ConsumeBool()); break;
        }
      }
    } else {
      polyscope::PointCloud* p = polyscope::registerPointCloud("p", nodes);
      size_t nOps = fdp.ConsumeIntegralInRange<size_t>(0, 8);
      for (size_t i = 0; i < nOps && fdp.remaining_bytes() > 0; i++) {
        std::string name = "q" + std::to_string(i);
        switch (fdp.ConsumeIntegralInRange<int>(0, 6)) {
        case 0: p->addScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nN)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
        case 1: p->addColorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nN)))->setEnabled(true); break;
        case 2: p->addVectorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nN)))->setEnabled(true); break;
        case 3: p->addParameterizationQuantity(name, psfuzz::consumeVec2s(fdp, psfuzz::consumeLen(fdp, nN)))->setEnabled(true); break;
        case 4: {
          auto* q = p->addScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nN)));
          p->setPointRadiusQuantity(q, fdp.ConsumeBool());
          break;
        }
        case 5: {
          auto* q = p->addScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nN)));
          p->setTransparencyQuantity(q);
          break;
        }
        case 6: p->setPointRenderMode(fdp.ConsumeBool() ? polyscope::PointRenderMode::Sphere : polyscope::PointRenderMode::Quad); break;
        }
      }
    }
    psfuzz::tick();
  } catch (const std::exception&) {
  }
  psfuzz::resetAfterInput();
  return 0;
}
