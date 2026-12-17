// Review regression: anchor must be found for common non-Mixamo hip names,
// and a static Root above it must not stretch. Synthetic models, no files.
#include "model.h"
#include <cmath>
#include <cstdio>
using namespace glbv;
static int RunCase(const char* hipsName) {
  Model m;
  m.nodes.resize(4);
  m.sceneRoots = {0, 3};
  m.nodes[0].name = "Root";       m.nodes[0].children = {1};
  m.nodes[1].name = hipsName;     m.nodes[1].children = {2};
  m.nodes[2].name = "Spine";      m.nodes[2].translation = {0, 0.2f, 0};
  m.nodes[3].mesh = 0;            m.nodes[3].skin = 0;
  m.meshes.resize(1);
  m.meshes[0].primitives.resize(1);
  m.meshes[0].primitives[0].hasSkinData = true;
  m.meshes[0].primitives[0].vertexCount = 100;  // vertices freed, as in viewer
  m.skins.push_back({"rig", {0, 1, 2}, {Mat4::Identity(), Mat4::Identity(), Mat4::Identity()}});
  m.animations.resize(1);
  Animation& a = m.animations[0];
  a.duration = 1;
  a.channels.push_back({1, 0, 0});
  a.samplers.push_back({{0, 1}, {0, 1, 0, 5, 1.3f, 0}, 3, 0, 1});  // hips travel 5 in X, bob 0.3
  std::vector<Mat4> w0, w;
  EvaluateWorldMatrices(m, 0, 0, w0, true);
  EvaluateWorldMatrices(m, 0, 0.5f, w, true);
  float hipsDrift = std::hypot(w[1].m[12] - w0[1].m[12], w[1].m[14] - w0[1].m[14]);
  float rootHips = std::hypot(w[1].m[12] - w[0].m[12], w[1].m[14] - w[0].m[14]);
  float bob = w[1].m[13] - w0[1].m[13];
  bool ok = hipsDrift < 1e-4f && rootHips < 1e-4f && std::fabs(bob - 0.15f) < 1e-4f;
  std::printf("%-16s hipsDrift=%.4f root-hips=%.4f bob=%.3f %s\n", hipsName, hipsDrift, rootHips, bob, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
int main() {
  int f = 0;
  for (const char* n : {"mixamorig:Hips", "Hips", "Hips_01", "Bip01 Pelvis", "J_Bip_C_Hips", "pelvis"}) f += RunCase(n);
  return f;
}
