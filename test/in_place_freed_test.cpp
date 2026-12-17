// Regression: the viewer frees prim.vertices after GPU upload (main_win32.cpp
// "free CPU copy"). In-place must still lock the hips afterwards.
#include "model.h"
#include <cmath>
#include <cstdio>
using namespace glbv;
int main(int argc, char** argv) {
  if (argc < 2) { std::puts("usage: in_place_freed_test model.glb"); return 2; }
  LoadResult r = LoadModel(argv[1], {});
  if (!r.ok || r.model.animations.empty()) { std::puts("load failed / no anim"); return 2; }
  Model& m = r.model;
  for (auto& mesh : m.meshes)
    for (auto& p : mesh.primitives) {
      std::vector<Vertex>().swap(p.vertices);
      std::vector<uint32_t>().swap(p.indices);
    }
  int fails = 0;
  for (size_t a = 0; a < m.animations.size(); a++) {
    std::vector<Mat4> w0, w;
    EvaluateWorldMatrices(m, (int)a, 0, w0, true);
    float maxOn = 0, maxOff = 0, dur = m.animations[a].duration;
    for (int k = 1; k <= 20; k++) {
      float t = dur * k / 20.0f;
      EvaluateWorldMatrices(m, (int)a, t, w, true);
      for (size_t i = 0; i < w.size(); i++)
        maxOn = std::fmax(maxOn, std::hypot(w[i].m[12] - w0[i].m[12], w[i].m[14] - w0[i].m[14]));
      std::vector<Mat4> off;
      EvaluateWorldMatrices(m, (int)a, t, off, false);
      for (size_t i = 0; i < off.size(); i++)
        maxOff = std::fmax(maxOff, std::hypot(off[i].m[12] - w0[i].m[12], off[i].m[14] - w0[i].m[14]));
    }
    // compare hips only for a clean number
    int hips = -1;
    for (size_t i = 0; i < m.nodes.size(); i++)
      if (m.nodes[i].name.find("Hips") != std::string::npos) hips = (int)i;
    float hipsOn = 0;
    if (hips >= 0) for (int k = 1; k <= 20; k++) {
      EvaluateWorldMatrices(m, (int)a, dur * k / 20.0f, w, true);
      hipsOn = std::fmax(hipsOn, std::hypot(w[hips].m[12] - w0[hips].m[12], w[hips].m[14] - w0[hips].m[14]));
    }
    bool ok = hips < 0 || hipsOn < 1e-4f;
    std::printf("%-8s hips drift ON=%.4f  (any node OFF max=%.3f) %s\n",
                m.animations[a].name.c_str(), hipsOn, maxOff, ok ? "PASS" : "FAIL");
    fails += !ok;
  }
  return fails ? 1 : 0;
}
