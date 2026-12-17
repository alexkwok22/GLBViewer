// GLBViewer model layer: platform-independent glTF 2.0 loading + scene data.
// Rendering (Win32/OpenGL) lives in main_win32.cpp and consumes these structs.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace glbv {

// ---------- math (column-major, right-handed, Y-up, like glTF) ----------
struct Vec2 { float x = 0, y = 0; };
struct Vec3 {
  float x = 0, y = 0, z = 0;
  Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
};
struct Vec4 { float x = 0, y = 0, z = 0, w = 1; };
struct Quat { float x = 0, y = 0, z = 0, w = 1; };

float Dot(Vec3 a, Vec3 b);
Vec3 Cross(Vec3 a, Vec3 b);
float Length(Vec3 a);
Vec3 Normalize(Vec3 a);
Quat Normalize(Quat q);
Quat Slerp(Quat a, Quat b, float t);

struct Mat4 {
  float m[16];
  static Mat4 Identity();
  static Mat4 FromTRS(Vec3 t, Quat r, Vec3 s);
  static Mat4 Perspective(float fovyRad, float aspect, float zNear, float zFar);
  static Mat4 LookAt(Vec3 eye, Vec3 center, Vec3 up);
};
Mat4 operator*(const Mat4& a, const Mat4& b);
Vec3 TransformPoint(const Mat4& m, Vec3 p);
Vec3 TransformDir(const Mat4& m, Vec3 d);
// Inverse-transpose of upper 3x3, returned as column-major 3x3 in out[9].
void NormalMatrix(const Mat4& m, float out[9]);

// ---------- scene data ----------
struct Vertex {
  float pos[3];
  float normal[3];
  float uv0[2];
  float uv1[2];
  uint8_t color[4];    // RGBA8, 255 = white
  int8_t tangent[4];   // xyz = tangent (snorm), w = handedness sign; all-zero = none
  uint8_t joints[4];
  uint8_t weights[4];  // normalized, sum ~= 255
};
static_assert(sizeof(Vertex) == 56, "Vertex layout");

struct Primitive {
  std::vector<Vertex> vertices;
  std::vector<uint32_t> indices;  // empty => non-indexed draw
  int material = -1;
  int mode = 4;                   // GL mode: 4 triangles, 5 strip, 6 fan, 1 lines, 0 points
  bool hasSkinData = false;
  // Kept after the viewer frees `vertices` on GPU upload; use this, not
  // vertices.size(), for any decision made after loading.
  size_t vertexCount = 0;
  bool hasTangent = false;
  bool hasColor = false;
  Vec3 bboxMin{}, bboxMax{};
  size_t TriangleCount() const;
};

struct Mesh {
  std::string name;
  std::vector<Primitive> primitives;
};

struct TexRef {
  int texture = -1;      // index into Model::textures, -1 = none
  int texCoord = 0;
  // KHR_texture_transform
  float offset[2] = {0, 0};
  float scale[2] = {1, 1};
  float rotation = 0;
};

struct Material {
  std::string name;
  Vec4 baseColor{1, 1, 1, 1};
  float metallic = 1.0f;
  float roughness = 1.0f;
  Vec3 emissive{0, 0, 0};
  float emissiveStrength = 1.0f;
  float alphaCutoff = 0.5f;
  int alphaMode = 0;  // 0 opaque, 1 mask, 2 blend
  bool doubleSided = false;
  bool unlit = false;
  float normalScale = 1.0f;
  float occlusionStrength = 1.0f;
  float specularFactor = 1.0f;          // KHR_materials_specular
  Vec3 specularColor{1, 1, 1};
  TexRef baseColorTex, metallicRoughnessTex, normalTex, occlusionTex, emissiveTex;
};

struct Image {
  std::string name;
  int width = 0, height = 0;
  int components = 0;                 // channels in `pixels`
  std::vector<uint8_t> pixels;        // decoded, row 0 = top; empty if not decoded
  std::string mimeType;
  bool decodeFailed = false;
};

struct Texture {
  int image = -1;
  int wrapS = 0x2901;   // GL_REPEAT
  int wrapT = 0x2901;
  int minFilter = -1;   // -1 = default (mipmap linear)
  int magFilter = -1;
};

struct Node {
  std::string name;
  int mesh = -1;
  int skin = -1;
  int light = -1;
  int camera = -1;
  std::vector<int> children;
  Vec3 translation{0, 0, 0};
  Quat rotation{};
  Vec3 scale{1, 1, 1};
  bool hasMatrix = false;
  Mat4 matrix = Mat4::Identity();  // used when hasMatrix (static, not animated)
};

struct Skin {
  std::string name;
  std::vector<int> joints;
  std::vector<Mat4> inverseBind;  // same length as joints (identity if absent)
};

struct Light {
  int type = 0;  // 0 directional, 1 point, 2 spot
  Vec3 color{1, 1, 1};
  float intensity = 1.0f;
  float range = 0;              // 0 = infinite
  float innerCone = 0, outerCone = 0.7853981f;
};

struct AnimSampler {
  std::vector<float> times;
  std::vector<float> values;    // 3 or 4 floats per key (cubic: 3x that)
  int components = 3;
  int interpolation = 0;        // 0 linear, 1 step, 2 cubic spline
  float duration = 0;
};
struct AnimChannel {
  int node = -1;
  int path = 0;                 // 0 translation, 1 rotation, 2 scale
  int sampler = -1;
};
struct Animation {
  std::string name;
  std::vector<AnimSampler> samplers;
  std::vector<AnimChannel> channels;
  float duration = 0;
};

struct Model {
  std::vector<Mesh> meshes;
  std::vector<Material> materials;
  std::vector<Image> images;
  std::vector<Texture> textures;
  std::vector<Node> nodes;
  std::vector<Skin> skins;
  std::vector<Light> lights;
  std::vector<Animation> animations;
  std::vector<int> sceneRoots;
  std::vector<std::string> extensionsUsed;
  std::vector<std::string> extensionsRequired;
  std::string generator;
  // stats
  size_t totalVertices = 0;
  size_t totalTriangles = 0;
  uint64_t fileSize = 0;
  Vec3 bboxMin{}, bboxMax{};   // world-space, bind pose
  bool hasBbox = false;
  int morphTargetCount = 0;    // >0 => morphs present (not rendered)
};

struct LoadOptions {
  bool decodeImages = true;
};
struct LoadResult {
  bool ok = false;
  std::string error;                    // human readable, when !ok
  std::vector<std::string> warnings;
  Model model;
};

// pathUtf8: UTF-8 path (Windows wide paths are converted by caller).
LoadResult LoadModel(const std::string& pathUtf8, const LoadOptions& opts);
// Same, from a memory buffer (GLB or self-contained glTF JSON).
LoadResult LoadModelFromMemory(const unsigned char* data, size_t size,
                               const LoadOptions& opts);

// Index of the animation to show by default: name contains "walk", else
// "idle", else "run" (case-insensitive), else the first animation.
// Returns -1 when the model has no animations. Thumbnails pass
// preferIdleFirst=true so the still pose is a standing idle when available.
int PreferredAnimationIndex(const Model& model, bool preferIdleFirst = false);

// Evaluate world matrices for all nodes. If animIndex >= 0, sample that
// animation at timeSec (looped by caller) on top of the bind pose.
// inPlace: lock the topmost animated node's XZ translation to its first
// frame value (walk/run cycles stay at the origin instead of travelling).
void EvaluateWorldMatrices(const Model& model, int animIndex, float timeSec,
                           std::vector<Mat4>& outWorld, bool inPlace = false);

// Joint matrices for a skin: world[joint] * inverseBind[joint].
void ComputeJointMatrices(const Model& model, const Skin& skin,
                          const std::vector<Mat4>& world, std::vector<Mat4>& out);

std::string ModelInfoText(const Model& model, const std::string& fileNameUtf8);

}  // namespace glbv
