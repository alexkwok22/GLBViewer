#include "thumb_render.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace glbv {
namespace {

struct TVert {
  Vec3 p;        // view space (x right, y up, z toward camera)
  Vec3 n;        // view space normal
  float u, v;
  float col[4];  // vertex color * material base color
};

struct Raster {
  int w, h;
  std::vector<float> rgba;   // linear-ish 0..1, straight alpha
  std::vector<float> depth;  // larger = closer
};

float Fract(float x) { return x - std::floor(x); }

// Nearest sample, honouring REPEAT / MIRRORED / CLAMP. Returns 0..1 RGBA.
void SampleTex(const Model& m, const TexRef& ref, float u, float v, float out[4]) {
  out[0] = out[1] = out[2] = out[3] = 1.0f;
  if (ref.texture < 0 || ref.texture >= (int)m.textures.size()) return;
  const Texture& t = m.textures[ref.texture];
  if (t.image < 0 || t.image >= (int)m.images.size()) return;
  const Image& img = m.images[t.image];
  if (img.pixels.empty() || img.width <= 0 || img.height <= 0 || img.components <= 0) return;
  auto wrap = [](float c, int mode) {
    if (mode == 0x812F) return std::min(std::max(c, 0.0f), 1.0f);  // CLAMP
    if (mode == 0x8370) {                                           // MIRRORED
      float f = Fract(c * 0.5f) * 2.0f;
      return f > 1.0f ? 2.0f - f : f;
    }
    return Fract(c);
  };
  u = u * ref.scale[0] + ref.offset[0];
  v = v * ref.scale[1] + ref.offset[1];
  u = wrap(u, t.wrapS);
  v = wrap(v, t.wrapT);
  int x = std::min(img.width - 1, (int)(u * img.width));
  int y = std::min(img.height - 1, (int)(v * img.height));
  const uint8_t* p = &img.pixels[((size_t)y * img.width + x) * img.components];
  switch (img.components) {
    case 1: out[0] = out[1] = out[2] = p[0] / 255.0f; break;
    case 2: out[0] = out[1] = out[2] = p[0] / 255.0f; out[3] = p[1] / 255.0f; break;
    case 3: out[0] = p[0] / 255.0f; out[1] = p[1] / 255.0f; out[2] = p[2] / 255.0f; break;
    default:
      out[0] = p[0] / 255.0f; out[1] = p[1] / 255.0f; out[2] = p[2] / 255.0f;
      out[3] = p[3] / 255.0f; break;
  }
}

struct Shader {
  const Model* m;
  const Material* mat;  // may be null
  Vec3 light;           // view space, normalized
};

void DrawTri(Raster& r, const Shader& sh, const TVert& a, const TVert& b,
             const TVert& c, float scale, float ox, float oy) {
  // screen coords (ortho): y flipped so row 0 = top
  float x0 = a.p.x * scale + ox, y0 = oy - a.p.y * scale;
  float x1 = b.p.x * scale + ox, y1 = oy - b.p.y * scale;
  float x2 = c.p.x * scale + ox, y2 = oy - c.p.y * scale;
  float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
  if (std::fabs(area) < 1e-12f) return;
  int minX = std::max(0, (int)std::floor(std::min({x0, x1, x2})));
  int maxX = std::min(r.w - 1, (int)std::ceil(std::max({x0, x1, x2})));
  int minY = std::max(0, (int)std::floor(std::min({y0, y1, y2})));
  int maxY = std::min(r.h - 1, (int)std::ceil(std::max({y0, y1, y2})));
  if (minX > maxX || minY > maxY) return;
  float inv = 1.0f / area;

  const Material* mat = sh.mat;
  int alphaMode = mat ? mat->alphaMode : 0;
  float cutoff = mat ? mat->alphaCutoff : 0.5f;
  bool unlit = mat && mat->unlit;
  Vec3 emissive = mat ? mat->emissive * mat->emissiveStrength : Vec3{0, 0, 0};

  for (int py = minY; py <= maxY; py++) {
    float sy = py + 0.5f;
    for (int px = minX; px <= maxX; px++) {
      float sx = px + 0.5f;
      float w0 = ((x1 - sx) * (y2 - sy) - (x2 - sx) * (y1 - sy)) * inv;
      float w1 = ((x2 - sx) * (y0 - sy) - (x0 - sx) * (y2 - sy)) * inv;
      float w2 = 1.0f - w0 - w1;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      float z = a.p.z * w0 + b.p.z * w1 + c.p.z * w2;
      size_t idx = (size_t)py * r.w + px;
      if (z <= r.depth[idx]) continue;

      float col[4];
      for (int k = 0; k < 4; k++) col[k] = a.col[k] * w0 + b.col[k] * w1 + c.col[k] * w2;
      if (mat) {
        float tex[4];
        SampleTex(*sh.m, mat->baseColorTex, a.u * w0 + b.u * w1 + c.u * w2,
                  a.v * w0 + b.v * w1 + c.v * w2, tex);
        for (int k = 0; k < 4; k++) col[k] *= tex[k];
      }
      if (alphaMode == 1 && col[3] < cutoff) continue;
      if (alphaMode == 0) col[3] = 1.0f;
      if (col[3] < 0.02f) continue;

      Vec3 emis = emissive;
      if (mat && mat->emissiveTex.texture >= 0) {
        float etex[4];
        SampleTex(*sh.m, mat->emissiveTex, a.u * w0 + b.u * w1 + c.u * w2,
                  a.v * w0 + b.v * w1 + c.v * w2, etex);
        emis = Vec3{emis.x * etex[0], emis.y * etex[1], emis.z * etex[2]};
      }
      float shade = 1.0f;
      if (!unlit) {
        Vec3 n = Normalize(a.n * w0 + b.n * w1 + c.n * w2);
        if (n.z < 0) n = n * -1.0f;  // two-sided lighting toward the camera
        float diff = std::max(0.0f, Dot(n, sh.light));
        float rim = 1.0f - std::max(0.0f, n.z);
        shade = 0.42f + 0.70f * diff + 0.12f * rim * rim;
      }
      float rgb[3] = {col[0] * shade + emis.x, col[1] * shade + emis.y,
                      col[2] * shade + emis.z};
      float* dst = &r.rgba[idx * 4];
      if (col[3] >= 0.999f) {
        dst[0] = rgb[0]; dst[1] = rgb[1]; dst[2] = rgb[2]; dst[3] = 1.0f;
        r.depth[idx] = z;
      } else {
        // blended: "over" onto whatever is there; does not write depth
        float al = col[3];
        for (int k = 0; k < 3; k++) dst[k] = rgb[k] * al + dst[k] * (1 - al);
        dst[3] = al + dst[3] * (1 - al);
      }
    }
  }
}

}  // namespace

bool RenderThumbnail(const Model& model, const ThumbOptions& opts,
                     std::vector<uint32_t>& out) {
  int size = std::min(std::max(opts.size, 16), 1024);
  int ss = std::min(std::max(opts.supersample, 1), 4);
  if (model.totalTriangles > opts.maxTriangles) return false;

  // Still pose: idle if present, else walk/run, else first animation
  // (bind pose can be lying down / T-pose), in-place so root motion does
  // not offset the model. Same math as the viewer.
  std::vector<Mat4> world;
  EvaluateWorldMatrices(model, PreferredAnimationIndex(model, true), 0,
                        world, /*inPlace=*/true);
  std::vector<std::vector<Mat4>> joints(model.skins.size());
  for (size_t i = 0; i < model.skins.size(); i++)
    ComputeJointMatrices(model, model.skins[i], world, joints[i]);

  // Camera: the viewer's default 3/4 view (yaw 0.6, pitch 0.35).
  const float yaw = 0.6f, pitch = 0.35f;
  Vec3 fwd{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
  Mat4 view = Mat4::LookAt(fwd, {0, 0, 0}, {0, 1, 0});
  // Key light fixed in view space (upper-left, toward camera): predictable.
  const Vec3 lightView = Normalize(Vec3{-0.35f, 0.55f, 0.75f});

  struct DrawPrim { const Primitive* prim; std::vector<TVert> verts; };
  std::vector<DrawPrim> draws;
  float minX = std::numeric_limits<float>::max(), maxX = -minX, minY = minX, maxY = -minX;

  for (size_t ni = 0; ni < model.nodes.size(); ni++) {
    const Node& node = model.nodes[ni];
    if (node.mesh < 0 || node.mesh >= (int)model.meshes.size()) continue;
    const std::vector<Mat4>* jm =
        (node.skin >= 0 && node.skin < (int)joints.size() && !joints[node.skin].empty())
            ? &joints[node.skin] : nullptr;
    for (const Primitive& prim : model.meshes[node.mesh].primitives) {
      if (prim.mode != 4 && prim.mode != 5 && prim.mode != 6) continue;
      if (prim.vertices.empty()) continue;
      const Material* mat = (prim.material >= 0 && prim.material < (int)model.materials.size())
                                ? &model.materials[prim.material] : nullptr;
      Vec4 bc = mat ? mat->baseColor : Vec4{1, 1, 1, 1};
      DrawPrim d{&prim, {}};
      d.verts.resize(prim.vertices.size());
      for (size_t i = 0; i < prim.vertices.size(); i++) {
        const Vertex& v = prim.vertices[i];
        Vec3 p{v.pos[0], v.pos[1], v.pos[2]};
        Vec3 n{v.normal[0], v.normal[1], v.normal[2]};
        Mat4 m = world[ni];
        if (jm && prim.hasSkinData) {
          Mat4 acc{};
          for (int k = 0; k < 16; k++) acc.m[k] = 0;
          float wsum = 0;
          for (int j = 0; j < 4; j++) {
            float w = v.weights[j] / 255.0f;
            if (w <= 0 || v.joints[j] >= jm->size()) continue;
            const Mat4& J = (*jm)[v.joints[j]];
            for (int k = 0; k < 16; k++) acc.m[k] += J.m[k] * w;
            wsum += w;
          }
          if (wsum > 1e-6f) {
            for (int k = 0; k < 16; k++) acc.m[k] /= wsum;
            m = acc;
          }
        }
        Mat4 mv = view * m;
        TVert& t = d.verts[i];
        t.p = TransformPoint(mv, p);
        t.n = Normalize(TransformDir(mv, n));
        t.u = v.uv0[0]; t.v = v.uv0[1];
        if (mat && mat->baseColorTex.texCoord == 1) { t.u = v.uv1[0]; t.v = v.uv1[1]; }
        t.col[0] = bc.x * v.color[0] / 255.0f;
        t.col[1] = bc.y * v.color[1] / 255.0f;
        t.col[2] = bc.z * v.color[2] / 255.0f;
        t.col[3] = bc.w * v.color[3] / 255.0f;
        minX = std::min(minX, t.p.x); maxX = std::max(maxX, t.p.x);
        minY = std::min(minY, t.p.y); maxY = std::max(maxY, t.p.y);
      }
      draws.push_back(std::move(d));
    }
  }
  if (draws.empty() || !(maxX > minX || maxY > minY)) return false;

  Raster r;
  r.w = r.h = size * ss;
  r.rgba.assign((size_t)r.w * r.h * 4, 0.0f);
  r.depth.assign((size_t)r.w * r.h, -std::numeric_limits<float>::max());
  float extent = std::max(maxX - minX, maxY - minY);
  float scale = (r.w * 0.92f) / std::max(extent, 1e-6f);
  float ox = r.w * 0.5f - (minX + maxX) * 0.5f * scale;
  float oy = r.h * 0.5f + (minY + maxY) * 0.5f * scale;

  // Opaque/mask first, blended last (no sorting; good enough at icon size).
  for (int pass = 0; pass < 2; pass++) {
    for (const DrawPrim& d : draws) {
      const Primitive& prim = *d.prim;
      const Material* mat = (prim.material >= 0 && prim.material < (int)model.materials.size())
                                ? &model.materials[prim.material] : nullptr;
      bool blend = mat && mat->alphaMode == 2;
      if ((pass == 1) != blend) continue;
      Shader sh{&model, mat, lightView};
      size_t count = prim.indices.empty() ? d.verts.size() : prim.indices.size();
      auto at = [&](size_t i) -> const TVert& {
        size_t k = prim.indices.empty() ? i : prim.indices[i];
        return d.verts[k < d.verts.size() ? k : 0];
      };
      if (prim.mode == 4) {
        for (size_t i = 0; i + 2 < count; i += 3)
          DrawTri(r, sh, at(i), at(i + 1), at(i + 2), scale, ox, oy);
      } else if (prim.mode == 5) {
        for (size_t i = 0; i + 2 < count; i++)
          DrawTri(r, sh, at(i), at(i + 1), at(i + 2), scale, ox, oy);
      } else {
        for (size_t i = 1; i + 1 < count; i++)
          DrawTri(r, sh, at(0), at(i), at(i + 1), scale, ox, oy);
      }
    }
  }

  // Box-filter down, premultiply, pack ARGB.
  out.assign((size_t)size * size, 0);
  float norm = 1.0f / (ss * ss);
  bool any = false;
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      float acc[4] = {0, 0, 0, 0};
      for (int sy = 0; sy < ss; sy++)
        for (int sx = 0; sx < ss; sx++) {
          const float* s = &r.rgba[(((size_t)(y * ss + sy)) * r.w + (x * ss + sx)) * 4];
          float a = std::min(std::max(s[3], 0.0f), 1.0f);
          for (int k = 0; k < 3; k++) acc[k] += std::min(std::max(s[k], 0.0f), 1.0f) * a;
          acc[3] += a;
        }
      float a = acc[3] * norm;
      if (a <= 0) continue;
      any = true;
      auto to8 = [](float f) { return (uint32_t)std::lround(std::min(std::max(f, 0.0f), 1.0f) * 255.0f); };
      out[(size_t)y * size + x] = (to8(a) << 24) | (to8(acc[0] * norm) << 16) |
                                  (to8(acc[1] * norm) << 8) | to8(acc[2] * norm);
    }
  }
  return any;
}

}  // namespace glbv
