#include "../src/model.h"
#include <cstdio>
#include <cmath>
using namespace glbv;
int main(int argc, char** argv) {
  int failures = 0;
  for (int i = 1; i < argc; i++) {
    LoadOptions opts; opts.decodeImages = true;
    LoadResult r = LoadModel(argv[i], opts);
    printf("== %s : %s\n", argv[i], r.ok ? "OK" : "FAIL");
    if (!r.ok) { printf("   error: %s\n", r.error.c_str()); failures++; continue; }
    for (auto& w : r.warnings) printf("   warn: %s\n", w.c_str());
    printf("%s", ModelInfoText(r.model, argv[i]).c_str());
    // exercise animation evaluation at a few times
    for (size_t a = 0; a < r.model.animations.size(); a++) {
      for (float t : {0.0f, 0.37f, 1.0f, 2.5f}) {
        std::vector<Mat4> world;
        EvaluateWorldMatrices(r.model, (int)a, t, world);
        for (auto& mtx : world)
          for (int k = 0; k < 16; k++)
            if (!std::isfinite(mtx.m[k])) { printf("   NON-FINITE matrix!\n"); failures++; }
      }
    }
    // skin joint matrices finite
    std::vector<Mat4> world;
    EvaluateWorldMatrices(r.model, r.model.animations.empty() ? -1 : 0, 0.5f, world);
    for (auto& skin : r.model.skins) {
      std::vector<Mat4> jm;
      ComputeJointMatrices(r.model, skin, world, jm);
      printf("   skin joints=%zu\n", jm.size());
      for (auto& mtx : jm)
        for (int k = 0; k < 16; k++)
          if (!std::isfinite(mtx.m[k])) { printf("   NON-FINITE joint!\n"); failures++; }
    }
    if (r.model.totalTriangles == 0) { printf("   ZERO triangles!\n"); failures++; }
  }
  printf(failures ? "FAILURES: %d\n" : "ALL OK\n", failures);
  return failures ? 1 : 0;
}
