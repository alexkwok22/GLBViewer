// Regression: with In-place ON, the bone from the anchor's parent (e.g. a
// static "Root") to Hips must not stretch with the clip's travel distance.
// v1.2.5 slid Root backwards, so the Root->Hips line grew to ~1.8 m in run.
// Pass: ON max horizontal length stays within 0.05 of its first-frame length.
#include "model.h"
#include <cmath>
#include <cstdio>
using namespace glbv;
int main(int argc, char** argv) {
  if (argc < 2) return 2;
  LoadResult r = LoadModel(argv[1], {});
  if (!r.ok) return 2;
  Model& m = r.model;
  int fails = 0;
  for (auto& mesh : m.meshes) for (auto& p : mesh.primitives) std::vector<Vertex>().swap(p.vertices);
  std::vector<int> parent(m.nodes.size(), -1);
  for (size_t i = 0; i < m.nodes.size(); i++) for (int c : m.nodes[i].children) parent[c] = (int)i;
  int hips = -1;
  for (size_t i = 0; i < m.nodes.size(); i++)
    if (m.nodes[i].name.find("Hips") != std::string::npos) hips = (int)i;
  if (hips < 0 || parent[hips] < 0) { std::puts("no Hips parent: SKIP"); return 0; }
  const int p = parent[hips];
  auto len = [&](const std::vector<Mat4>& w) {
    return std::hypot(w[hips].m[12]-w[p].m[12], w[hips].m[14]-w[p].m[14]); };  // horizontal only: jump height is real motion
  for (size_t a = 0; a < m.animations.size(); a++) {
    float d = m.animations[a].duration, maxOn = 0, maxOff = 0;
    std::vector<Mat4> w0; EvaluateWorldMatrices(m, (int)a, 0, w0, true);
    for (int k = 0; k <= 40; k++) {
      std::vector<Mat4> on, off;
      EvaluateWorldMatrices(m, (int)a, d * k / 40, on, true);
      EvaluateWorldMatrices(m, (int)a, d * k / 40, off, false);
      maxOn = std::fmax(maxOn, len(on)); maxOff = std::fmax(maxOff, len(off));
    }
    bool ok = maxOn - len(w0) < 0.05f;
    std::printf("%-6s %s->Hips start=%.3f maxON=%.3f maxOFF=%.3f %s\n", m.animations[a].name.c_str(),
                m.nodes[p].name.c_str(), len(w0), maxOn, maxOff, ok ? "PASS" : "FAIL");
    fails += !ok;
  }
  return fails;
}
