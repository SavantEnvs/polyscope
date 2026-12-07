// Fuzz polyscope::registerSurfaceMesh + permutations + per-element quantities, rendered on the
// mock backend. Reaches SurfaceMesh::computeConnectivityData / countEdges / the edge/halfedge/corner
// permutation handling (upstream fix 46d609bc) and the quantity data-size checks.
#include "fuzz_common.h"
#include "polyscope/surface_mesh.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  psfuzz::initOnce();
  FuzzedDataProvider fdp(data, size);

  size_t nV = fdp.ConsumeIntegralInRange<size_t>(0, 64);
  auto verts = psfuzz::consumeVec3s(fdp, nV);

  // Face degrees: the encoding maps most bytes to polygons (3..6 vertices); one flag bit lets the
  // fuzzer also produce degree 0..2 faces (all degrees remain reachable).
  bool anyDegree = fdp.ConsumeBool();
  size_t nF = fdp.ConsumeIntegralInRange<size_t>(0, 64);
  std::vector<std::vector<size_t>> faces(nF);
  size_t nCorners = 0;
  for (auto& f : faces) {
    size_t deg = anyDegree ? fdp.ConsumeIntegralInRange<size_t>(0, 6) : fdp.ConsumeIntegralInRange<size_t>(3, 6);
    f.resize(deg);
    for (auto& i : f) i = psfuzz::consumeIndex(fdp, nV);
    nCorners += deg;
  }

  try {
    polyscope::SurfaceMesh* m = polyscope::registerSurfaceMesh("m", verts, faces);

    uint8_t permMask = fdp.ConsumeIntegral<uint8_t>();
    auto consumePerm = [&](size_t maxN) {
      size_t n = fdp.ConsumeIntegralInRange<size_t>(0, maxN);
      std::vector<size_t> p(n);
      for (auto& x : p) x = psfuzz::consumeIndex(fdp, maxN);
      return p;
    };
    if (permMask & 1) m->setEdgePermutation(consumePerm(nCorners), fdp.ConsumeIntegralInRange<size_t>(0, nCorners + 1));
    if (permMask & 2) m->setHalfedgePermutation(consumePerm(nCorners), fdp.ConsumeIntegralInRange<size_t>(0, nCorners + 1));
    if (permMask & 4) m->setCornerPermutation(consumePerm(nCorners), fdp.ConsumeIntegralInRange<size_t>(0, nCorners + 1));

    size_t nOps = fdp.ConsumeIntegralInRange<size_t>(0, 8);
    for (size_t i = 0; i < nOps && fdp.remaining_bytes() > 0; i++) {
      std::string name = "q" + std::to_string(i);
      switch (fdp.ConsumeIntegralInRange<int>(0, 13)) {
      case 0: m->addVertexScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nV)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
      case 1: m->addFaceScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nF)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
      case 2: m->addEdgeScalarQuantity(name, psfuzz::consumeScalars(fdp, fdp.ConsumeIntegralInRange<size_t>(0, nCorners)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
      case 3: m->addHalfedgeScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nCorners)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
      case 4: m->addCornerScalarQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nCorners)), psfuzz::consumeDataType(fdp))->setEnabled(true); break;
      case 5: m->addVertexColorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nV)))->setEnabled(true); break;
      case 6: m->addFaceColorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nF)))->setEnabled(true); break;
      case 7: m->addVertexVectorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nV)))->setEnabled(true); break;
      case 8: m->addFaceVectorQuantity(name, psfuzz::consumeVec3s(fdp, psfuzz::consumeLen(fdp, nF)))->setEnabled(true); break;
      case 9: m->addParameterizationQuantity(name, psfuzz::consumeVec2s(fdp, psfuzz::consumeLen(fdp, nCorners)))->setEnabled(true); break;
      case 10: m->addVertexParameterizationQuantity(name, psfuzz::consumeVec2s(fdp, psfuzz::consumeLen(fdp, nV)))->setEnabled(true); break;
      case 11: m->addVertexDistanceQuantity(name, psfuzz::consumeScalars(fdp, psfuzz::consumeLen(fdp, nV)))->setEnabled(true); break;
      case 12: m->setEdgeWidth(psfuzz::consumeFloat(fdp)); break;
      case 13: m->addVertexVectorQuantity2D(name, psfuzz::consumeVec2s(fdp, psfuzz::consumeLen(fdp, nV)))->setEnabled(true); break;
      }
    }
    psfuzz::tick();
  } catch (const std::exception&) {
  }
  psfuzz::resetAfterInput();
  return 0;
}
