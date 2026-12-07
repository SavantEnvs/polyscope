// Fuzz the bundled demo app's mesh file loaders (examples/demo-app: OBJ / PLY polygon soup via
// surface_mesh_io.cpp + happly, tetgen-style .mesh via simple_dot_mesh_parser.cpp) and register the
// result as polyscope::demo_app.cpp's processFileOBJ/DotMesh/PLY do, rendered on the mock backend.
// The first byte picks the format (file extension); the rest is the file.
#include "fuzz_common.h"
#include "polyscope/point_cloud.h"
#include "polyscope/surface_mesh.h"
#include "polyscope/volume_mesh.h"

#include "happly.h"
#include "simple_dot_mesh_parser.h"
#include "surface_mesh_io.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  psfuzz::initOnce();
  if (size < 1) return 0;
  int fmt = data[0] % 4;
  static const char* exts[4] = {".obj", ".ply", ".mesh", ".ply"};
  std::string path = psfuzz::writeTemp(data + 1, size - 1, exts[fmt]);

  try {
    if (fmt == 2) {
      std::vector<std::array<double, 3>> verts;
      std::vector<std::array<int64_t, 8>> cells;
      parseVolumeDotMesh(path, verts, cells);
      polyscope::VolumeMesh* m = polyscope::registerVolumeMesh("mesh", verts, cells);
      std::vector<double> vs(verts.size());
      for (size_t i = 0; i < verts.size(); i++) vs[i] = verts[i][0];
      m->addVertexScalarQuantity("x", vs)->setEnabled(true);
    } else if (fmt == 1) {
      // demo_app.cpp processFilePLY: PLY vertices (+ colors) as a point cloud
      happly::PLYData plyIn(path);
      std::vector<std::array<double, 3>> vPos = plyIn.getVertexPositions();
      polyscope::PointCloud* pc = polyscope::registerPointCloud("mesh", vPos);
      try {
        std::vector<std::array<unsigned char, 3>> vColor = plyIn.getVertexColors();
        std::vector<std::array<float, 3>> vColorF(vColor.size());
        for (size_t i = 0; i < vColorF.size(); i++)
          for (int j = 0; j < 3; j++) vColorF[i][j] = vColor[i][j] / 255.;
        pc->addColorQuantity("color", vColorF)->setEnabled(true);
      } catch (const std::exception&) {
      }
    } else {
      // OBJ (fmt 0) or PLY-as-mesh (fmt 3): demo_app.cpp processFileOBJ
      std::vector<std::array<double, 3>> verts;
      std::vector<std::vector<size_t>> faces;
      polyscope::loadPolygonSoup(path, verts, faces);
      std::vector<glm::vec3> vglm;
      for (auto& p : verts) vglm.push_back(glm::vec3{p[0], p[1], p[2]});
      {
        polyscope::SurfaceMesh* m = polyscope::registerSurfaceMesh("mesh", vglm, faces);
        std::vector<double> vs(m->nVertices());
        for (size_t i = 0; i < vs.size(); i++) vs[i] = vglm[i].x;
        m->addVertexScalarQuantity("x", vs)->setEnabled(true);
        std::vector<double> fs(m->nFaces(), 1.0);
        m->addFaceScalarQuantity("f", fs);
      }
    }
    psfuzz::tick();
  } catch (const std::exception&) {
  }
  psfuzz::resetAfterInput();
  unlink(path.c_str());
  return 0;
}
