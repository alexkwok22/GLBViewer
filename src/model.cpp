#include "model.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <unordered_map>

#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define STB_IMAGE_IMPLEMENTATION
#include "tiny_gltf.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace glbv {

// ---------------- math ----------------
float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }
Vec3 Normalize(Vec3 a) {
  float l = Length(a);
  return l > 1e-12f ? a * (1.0f / l) : Vec3{0, 1, 0};
}
Quat Normalize(Quat q) {
  float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (l < 1e-12f) return Quat{};
  float s = 1.0f / l;
  return {q.x * s, q.y * s, q.z * s, q.w * s};
}
Quat Slerp(Quat a, Quat b, float t) {
  a = Normalize(a); b = Normalize(b);
  float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
  if (d < 0) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
  if (d > 0.9995f) {
    return Normalize({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                      a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t});
  }
  float theta = std::acos(std::min(1.0f, d));
  float s = std::sin(theta);
  float wa = std::sin((1 - t) * theta) / s;
  float wb = std::sin(t * theta) / s;
  return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb,
          a.w * wa + b.w * wb};
}

Mat4 Mat4::Identity() {
  Mat4 r{};
  for (int i = 0; i < 16; i++) r.m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
  return r;
}
Mat4 Mat4::FromTRS(Vec3 t, Quat q, Vec3 s) {
  q = Normalize(q);
  float x = q.x, y = q.y, z = q.z, w = q.w;
  float xx = x * x, yy = y * y, zz = z * z;
  float xy = x * y, xz = x * z, yz = y * z;
  float wx = w * x, wy = w * y, wz = w * z;
  Mat4 r;
  r.m[0] = (1 - 2 * (yy + zz)) * s.x;
  r.m[1] = 2 * (xy + wz) * s.x;
  r.m[2] = 2 * (xz - wy) * s.x;
  r.m[3] = 0;
  r.m[4] = 2 * (xy - wz) * s.y;
  r.m[5] = (1 - 2 * (xx + zz)) * s.y;
  r.m[6] = 2 * (yz + wx) * s.y;
  r.m[7] = 0;
  r.m[8] = 2 * (xz + wy) * s.z;
  r.m[9] = 2 * (yz - wx) * s.z;
  r.m[10] = (1 - 2 * (xx + yy)) * s.z;
  r.m[11] = 0;
  r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; r.m[15] = 1;
  return r;
}
Mat4 Mat4::Perspective(float fovy, float aspect, float zn, float zf) {
  float f = 1.0f / std::tan(fovy * 0.5f);
  Mat4 r{};
  for (int i = 0; i < 16; i++) r.m[i] = 0;
  r.m[0] = f / aspect;
  r.m[5] = f;
  r.m[10] = (zf + zn) / (zn - zf);
  r.m[11] = -1;
  r.m[14] = 2 * zf * zn / (zn - zf);
  return r;
}
Mat4 Mat4::LookAt(Vec3 eye, Vec3 center, Vec3 up) {
  Vec3 f = Normalize(center - eye);
  Vec3 s = Normalize(Cross(f, up));
  Vec3 u = Cross(s, f);
  Mat4 r = Identity();
  r.m[0] = s.x;  r.m[4] = s.y;  r.m[8] = s.z;
  r.m[1] = u.x;  r.m[5] = u.y;  r.m[9] = u.z;
  r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
  r.m[12] = -Dot(s, eye);
  r.m[13] = -Dot(u, eye);
  r.m[14] = Dot(f, eye);
  return r;
}
Mat4 operator*(const Mat4& a, const Mat4& b) {
  Mat4 r;
  for (int c = 0; c < 4; c++)
    for (int row = 0; row < 4; row++) {
      float sum = 0;
      for (int k = 0; k < 4; k++) sum += a.m[k * 4 + row] * b.m[c * 4 + k];
      r.m[c * 4 + row] = sum;
    }
  return r;
}
Vec3 TransformPoint(const Mat4& m, Vec3 p) {
  float x = m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12];
  float y = m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13];
  float z = m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14];
  float w = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
  if (w != 0 && w != 1) { x /= w; y /= w; z /= w; }
  return {x, y, z};
}
Vec3 TransformDir(const Mat4& m, Vec3 d) {
  return {m.m[0] * d.x + m.m[4] * d.y + m.m[8] * d.z,
          m.m[1] * d.x + m.m[5] * d.y + m.m[9] * d.z,
          m.m[2] * d.x + m.m[6] * d.y + m.m[10] * d.z};
}
void NormalMatrix(const Mat4& m, float out[9]) {
  // inverse-transpose of 3x3 == cofactor matrix / determinant
  float a = m.m[0], b = m.m[4], c = m.m[8];
  float d = m.m[1], e = m.m[5], f = m.m[9];
  float g = m.m[2], h = m.m[6], i = m.m[10];
  float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
  float det = a * A + b * B + c * C;
  float s = (std::fabs(det) > 1e-20f) ? 1.0f / det : 0.0f;
  // cofactors, column-major
  out[0] = A * s;
  out[1] = (-(b * i - c * h)) * s;
  out[2] = (b * f - c * e) * s;
  out[3] = B * s;
  out[4] = (a * i - c * g) * s;
  out[5] = (-(a * f - c * d)) * s;
  out[6] = C * s;
  out[7] = (-(a * h - b * g)) * s;
  out[8] = (a * e - b * d) * s;
}

size_t Primitive::TriangleCount() const {
  size_t n = indices.empty() ? vertices.size() : indices.size();
  if (mode == 4) return n / 3;
  if (mode == 5 || mode == 6) return n >= 3 ? n - 2 : 0;
  return 0;
}

// ---------------- accessor reading ----------------
namespace {

int NumComponents(int type) {
  switch (type) {
    case TINYGLTF_TYPE_SCALAR: return 1;
    case TINYGLTF_TYPE_VEC2: return 2;
    case TINYGLTF_TYPE_VEC3: return 3;
    case TINYGLTF_TYPE_VEC4: return 4;
    case TINYGLTF_TYPE_MAT2: return 4;
    case TINYGLTF_TYPE_MAT3: return 9;
    case TINYGLTF_TYPE_MAT4: return 16;
    default: return 0;
  }
}
int ComponentSize(int componentType) {
  switch (componentType) {
    case TINYGLTF_COMPONENT_TYPE_BYTE:
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: return 1;
    case TINYGLTF_COMPONENT_TYPE_SHORT:
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: return 2;
    case TINYGLTF_COMPONENT_TYPE_INT:
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
    case TINYGLTF_COMPONENT_TYPE_FLOAT: return 4;
    case TINYGLTF_COMPONENT_TYPE_DOUBLE: return 8;
    default: return 0;
  }
}

// Read one scalar as float, applying glTF normalization rules.
bool ReadScalar(const uint8_t* p, int componentType, bool normalized, float& out) {
  switch (componentType) {
    case TINYGLTF_COMPONENT_TYPE_BYTE: {
      int8_t v; std::memcpy(&v, p, 1);
      out = normalized ? std::max(v / 127.0f, -1.0f) : (float)v;
      return true;
    }
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
      uint8_t v = *p;
      out = normalized ? v / 255.0f : (float)v;
      return true;
    }
    case TINYGLTF_COMPONENT_TYPE_SHORT: {
      int16_t v; std::memcpy(&v, p, 2);
      out = normalized ? std::max(v / 32767.0f, -1.0f) : (float)v;
      return true;
    }
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
      uint16_t v; std::memcpy(&v, p, 2);
      out = normalized ? v / 65535.0f : (float)v;
      return true;
    }
    case TINYGLTF_COMPONENT_TYPE_INT: {
      int32_t v; std::memcpy(&v, p, 4);
      out = (float)v;
      return true;
    }
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
      uint32_t v; std::memcpy(&v, p, 4);
      out = (float)v;
      return true;
    }
    case TINYGLTF_COMPONENT_TYPE_FLOAT: {
      std::memcpy(&out, p, 4);
      return true;
    }
    case TINYGLTF_COMPONENT_TYPE_DOUBLE: {
      double v; std::memcpy(&v, p, 8);
      out = (float)v;
      return true;
    }
    default: return false;
  }
}

// Read an accessor into floats (count * components). Handles interleaving,
// sparse overrides and missing bufferView (all zeros). Bounds-checked.
bool ReadAccessorFloats(const tinygltf::Model& src, int accessorIndex,
                        std::vector<float>& out, int& components,
                        std::string& err) {
  if (accessorIndex < 0 || accessorIndex >= (int)src.accessors.size()) {
    err = "accessor index out of range";
    return false;
  }
  const tinygltf::Accessor& acc = src.accessors[accessorIndex];
  components = NumComponents(acc.type);
  int compSize = ComponentSize(acc.componentType);
  if (components == 0 || compSize == 0) {
    err = "unsupported accessor type";
    return false;
  }
  out.assign(acc.count * (size_t)components, 0.0f);
  if (acc.bufferView >= 0) {
    if (acc.bufferView >= (int)src.bufferViews.size()) {
      err = "bufferView index out of range";
      return false;
    }
    const tinygltf::BufferView& bv = src.bufferViews[acc.bufferView];
    if (bv.buffer < 0 || bv.buffer >= (int)src.buffers.size()) {
      err = "buffer index out of range";
      return false;
    }
    const std::vector<unsigned char>& buf = src.buffers[bv.buffer].data;
    size_t stride = bv.byteStride ? bv.byteStride
                                  : (size_t)components * compSize;
    size_t base = bv.byteOffset + acc.byteOffset;
    size_t elemBytes = (size_t)components * compSize;
    if (acc.count > 0) {
      size_t need = base + (acc.count - 1) * stride + elemBytes;
      if (need > buf.size() || base > buf.size()) {
        err = "accessor reads past end of buffer (file may be corrupt)";
        return false;
      }
    }
    for (size_t i = 0; i < acc.count; i++) {
      const uint8_t* p = buf.data() + base + i * stride;
      for (int c = 0; c < components; c++) {
        if (!ReadScalar(p + (size_t)c * compSize, acc.componentType,
                        acc.normalized, out[i * components + c])) {
          err = "unsupported component type";
          return false;
        }
      }
    }
  }
  if (acc.sparse.isSparse && acc.sparse.count > 0) {
    // sparse indices + values override
    const auto& sp = acc.sparse;
    if (sp.indices.bufferView < 0 ||
        sp.indices.bufferView >= (int)src.bufferViews.size() ||
        sp.values.bufferView < 0 ||
        sp.values.bufferView >= (int)src.bufferViews.size()) {
      err = "sparse accessor bufferView out of range";
      return false;
    }
    const tinygltf::BufferView& ibv = src.bufferViews[sp.indices.bufferView];
    const tinygltf::BufferView& vbv = src.bufferViews[sp.values.bufferView];
    if (ibv.buffer < 0 || ibv.buffer >= (int)src.buffers.size() ||
        vbv.buffer < 0 || vbv.buffer >= (int)src.buffers.size()) {
      err = "sparse accessor buffer out of range";
      return false;
    }
    const auto& ibuf = src.buffers[ibv.buffer].data;
    const auto& vbuf = src.buffers[vbv.buffer].data;
    int idxSize = ComponentSize(sp.indices.componentType);
    if (idxSize == 0) { err = "bad sparse index type"; return false; }
    size_t ibase = ibv.byteOffset + sp.indices.byteOffset;
    size_t vbase = vbv.byteOffset + sp.values.byteOffset;
    if (ibase + (size_t)sp.count * idxSize > ibuf.size() ||
        vbase + (size_t)sp.count * components * compSize > vbuf.size()) {
      err = "sparse accessor reads past end of buffer";
      return false;
    }
    for (int i = 0; i < sp.count; i++) {
      float idxF = 0;
      ReadScalar(ibuf.data() + ibase + (size_t)i * idxSize,
                 sp.indices.componentType, false, idxF);
      size_t idx = (size_t)idxF;
      if (idx >= acc.count) continue;
      const uint8_t* p =
          vbuf.data() + vbase + (size_t)i * components * compSize;
      for (int c = 0; c < components; c++)
        ReadScalar(p + (size_t)c * compSize, acc.componentType, acc.normalized,
                   out[idx * components + c]);
    }
  }
  return true;
}

const tinygltf::Value* ExtGet(const tinygltf::ExtensionMap& ext,
                              const char* name) {
  auto it = ext.find(name);
  return it == ext.end() ? nullptr : &it->second;
}
double ExtNumber(const tinygltf::Value& obj, const char* key, double dflt) {
  if (!obj.IsObject()) return dflt;
  const tinygltf::Value& v = obj.Get(key);
  return v.IsNumber() ? v.GetNumberAsDouble() : dflt;
}


// Read an index accessor as uint32 (float would lose precision past 16M verts).
bool ReadAccessorU32(const tinygltf::Model& src, int accessorIndex,
                     std::vector<uint32_t>& out, std::string& err) {
  if (accessorIndex < 0 || accessorIndex >= (int)src.accessors.size()) {
    err = "index accessor out of range"; return false;
  }
  const tinygltf::Accessor& acc = src.accessors[accessorIndex];
  int compSize = ComponentSize(acc.componentType);
  if (compSize == 0 || acc.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT ||
      acc.componentType == TINYGLTF_COMPONENT_TYPE_DOUBLE) {
    err = "unsupported index component type"; return false;
  }
  out.assign(acc.count, 0);
  if (acc.bufferView < 0) return true;
  if (acc.bufferView >= (int)src.bufferViews.size()) {
    err = "index bufferView out of range"; return false;
  }
  const tinygltf::BufferView& bv = src.bufferViews[acc.bufferView];
  if (bv.buffer < 0 || bv.buffer >= (int)src.buffers.size()) {
    err = "index buffer out of range"; return false;
  }
  const auto& buf = src.buffers[bv.buffer].data;
  size_t stride = bv.byteStride ? bv.byteStride : (size_t)compSize;
  size_t base = bv.byteOffset + acc.byteOffset;
  if (acc.count > 0 && base + (acc.count - 1) * stride + compSize > buf.size()) {
    err = "indices read past end of buffer (file may be corrupt)"; return false;
  }
  for (size_t i = 0; i < acc.count; i++) {
    float f = 0;
    ReadScalar(buf.data() + base + i * stride, acc.componentType, false, f);
    // ReadScalar via float is exact up to 2^24; read uint32 directly instead.
    uint32_t v = 0;
    const uint8_t* p = buf.data() + base + i * stride;
    if (compSize == 1) v = *p;
    else if (compSize == 2) { uint16_t t; std::memcpy(&t, p, 2); v = t; }
    else std::memcpy(&v, p, 4);
    out[i] = v;
  }
  return true;
}

TexRef ConvertTexRef(const tinygltf::TextureInfo& ti) {
  TexRef r;
  r.texture = ti.index;
  r.texCoord = ti.texCoord;
  if (const tinygltf::Value* tr = ExtGet(ti.extensions, "KHR_texture_transform")) {
    if (tr->IsObject()) {
      const tinygltf::Value& off = tr->Get("offset");
      const tinygltf::Value& scl = tr->Get("scale");
      if (off.IsArray() && off.ArrayLen() >= 2) {
        r.offset[0] = (float)off.Get(0).GetNumberAsDouble();
        r.offset[1] = (float)off.Get(1).GetNumberAsDouble();
      }
      if (scl.IsArray() && scl.ArrayLen() >= 2) {
        r.scale[0] = (float)scl.Get(0).GetNumberAsDouble();
        r.scale[1] = (float)scl.Get(1).GetNumberAsDouble();
      }
      r.rotation = (float)ExtNumber(*tr, "rotation", 0);
      r.texCoord = (int)ExtNumber(*tr, "texCoord", r.texCoord);
    }
  }
  return r;
}

uint8_t ToByte(float v) {
  return (uint8_t)std::lround(std::min(1.0f, std::max(0.0f, v)) * 255.0f);
}
int8_t ToSByte(float v) {
  return (int8_t)std::lround(std::min(1.0f, std::max(-1.0f, v)) * 127.0f);
}

#ifdef _WIN32
std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) return L"";
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
// tinygltf fs callbacks with real Unicode path support on Windows.
bool WinFileExists(const std::string& path, void*) {
  DWORD a = GetFileAttributesW(Utf8ToWide(path).c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
std::string WinExpandPath(const std::string& path, void*) { return path; }
bool WinReadWholeFile(std::vector<unsigned char>* out, std::string* err,
                      const std::string& path, void*) {
  FILE* f = nullptr;
  if (_wfopen_s(&f, Utf8ToWide(path).c_str(), L"rb") != 0 || !f) {
    if (err) *err = "cannot open file: " + path;
    return false;
  }
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (size < 0) { fclose(f); if (err) *err = "cannot stat file"; return false; }
  out->resize((size_t)size);
  size_t read = size ? fread(out->data(), 1, (size_t)size, f) : 0;
  fclose(f);
  if (read != (size_t)size) {
    if (err) *err = "short read: " + path;
    return false;
  }
  return true;
}
bool WinWriteWholeFile(std::string*, const std::string&,
                       const std::vector<unsigned char>&, void*) {
  return false;  // viewer never writes glTF
}
bool WinGetFileSize(size_t* out, std::string* err, const std::string& path,
                    void*) {
  WIN32_FILE_ATTRIBUTE_DATA d;
  if (!GetFileAttributesExW(Utf8ToWide(path).c_str(), GetFileExInfoStandard,
                            &d)) {
    if (err) *err = "cannot stat file: " + path;
    return false;
  }
  *out = (size_t)(((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow);
  return true;
}
#endif

bool HasExtension(const std::vector<std::string>& list, const char* name) {
  return std::find(list.begin(), list.end(), name) != list.end();
}

}  // namespace

static LoadResult LoadModelImpl(const std::string& pathUtf8,
                                const unsigned char* mem, size_t memSize,
                                const LoadOptions& opts) {
  LoadResult result;
  tinygltf::TinyGLTF loader;
#ifdef _WIN32
  tinygltf::FsCallbacks fs;
  fs.FileExists = &WinFileExists;
  fs.ExpandFilePath = &WinExpandPath;
  fs.ReadWholeFile = &WinReadWholeFile;
  fs.WriteWholeFile = &WinWriteWholeFile;
  fs.GetFileSizeInBytes = &WinGetFileSize;
  fs.user_data = nullptr;
  std::string fsErr;
  loader.SetFsCallbacks(fs, &fsErr);
#endif
  if (!opts.decodeImages) {
    // Record dimensions without keeping decoded pixels (for --info).
    loader.SetImageLoader(
        [](tinygltf::Image* image, const int, std::string*, std::string*,
           int, int, const unsigned char* bytes, int size, void*) -> bool {
          int w = 0, h = 0, comp = 0;
          if (stbi_info_from_memory(bytes, size, &w, &h, &comp)) {
            image->width = w; image->height = h; image->component = comp;
            image->bits = 8; image->pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE;
          }
          return true;  // never fail the whole load over one image
        },
        nullptr);
  } else {
    // Decode, but a single bad/unsupported image (e.g. WebP/KTX2 fallback)
    // must not kill the whole model: mark it and continue.
    loader.SetImageLoader(
        [](tinygltf::Image* image, const int, std::string*, std::string* warn,
           int, int, const unsigned char* bytes, int size, void*) -> bool {
          int w = 0, h = 0, comp = 0;
          unsigned char* data =
              stbi_load_from_memory(bytes, size, &w, &h, &comp, 0);
          if (!data) {
            image->width = 0; image->height = 0; image->component = 0;
            image->as_is = true;  // signal: present but undecodable
            if (warn) *warn += "an embedded image could not be decoded; ";
            return true;
          }
          image->width = w; image->height = h; image->component = comp;
          image->bits = 8;
          image->pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE;
          image->image.assign(data, data + (size_t)w * h * comp);
          stbi_image_free(data);
          return true;
        },
        nullptr);
  }

  tinygltf::Model src;
  std::string err, warn;
  bool isBinary = false;
  {
    std::string lower = pathUtf8;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    isBinary = lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".glb") == 0;
  }
  if (mem) {
    // In-memory source (thumbnail handler). Only self-contained data can
    // resolve; external .bin/.png references simply fail to load.
    isBinary = memSize >= 4 && std::memcmp(mem, "glTF", 4) == 0;
  }
  auto parse = [&](bool binary, std::string* e, std::string* w) -> bool {
    if (mem) {
      if (memSize > 0xFFFFFFFFull) { *e = "file too large"; return false; }
      return binary ? loader.LoadBinaryFromMemory(&src, e, w, mem,
                                                  (unsigned int)memSize, "")
                    : loader.LoadASCIIFromString(&src, e, w, (const char*)mem,
                                                 (unsigned int)memSize, "");
    }
    return binary ? loader.LoadBinaryFromFile(&src, e, w, pathUtf8)
                  : loader.LoadASCIIFromFile(&src, e, w, pathUtf8);
  };
  bool ok = parse(isBinary, &err, &warn);
  if (!warn.empty()) result.warnings.push_back(warn);
  if (!ok) {
    // A .glb that is really JSON (or vice versa) still deserves a try.
    std::string err2, warn2;
    bool ok2 = parse(!isBinary, &err2, &warn2);
    if (!ok2) {
      result.error = err.empty() ? "failed to parse glTF file" : err;
      return result;
    }
    result.warnings.push_back("file extension did not match its contents; loaded anyway");
  }

  Model& m = result.model;
  m.extensionsUsed = src.extensionsUsed;
  m.extensionsRequired = src.extensionsRequired;
  m.generator = src.asset.generator;

  // Hard-stop on compression we cannot decode: say so instead of showing junk.
  static const char* kUnsupportedRequired[] = {
      "KHR_draco_mesh_compression", "EXT_meshopt_compression",
      "KHR_texture_basisu",         "EXT_texture_webp",
      "KHR_materials_variants",     "EXT_mesh_gpu_instancing",
  };
  for (const char* name : kUnsupportedRequired) {
    if (HasExtension(m.extensionsRequired, name)) {
      result.error =
          std::string("This model requires the \"") + name +
          "\" extension, which GLBViewer does not decode yet.\n"
          "Re-export it without that compression, or open it in a viewer "
          "with Draco/Meshopt/KTX2 support.";
      return result;
    }
  }

  // images / textures
  m.images.resize(src.images.size());
  for (size_t i = 0; i < src.images.size(); i++) {
    const auto& si = src.images[i];
    Image& im = m.images[i];
    im.name = si.name;
    im.width = si.width;
    im.height = si.height;
    im.components = si.component;
    im.mimeType = si.mimeType;
    im.decodeFailed = si.as_is && si.image.empty() && opts.decodeImages;
    if (opts.decodeImages && !si.image.empty()) im.pixels = si.image;
    if (im.decodeFailed)
      result.warnings.push_back("image " + std::to_string(i) + " (" +
                                (si.mimeType.empty() ? std::string("unknown format") : si.mimeType) +
                                ") could not be decoded and will be shown as missing");
  }
  m.textures.resize(src.textures.size());
  for (size_t i = 0; i < src.textures.size(); i++) {
    const auto& st = src.textures[i];
    Texture& t = m.textures[i];
    t.image = st.source;
    // KHR_texture_basisu / EXT_texture_webp put the real source in extensions;
    // fall back to it so the failure is at least visible in info.
    if (t.image < 0) {
      if (const tinygltf::Value* e = ExtGet(st.extensions, "KHR_texture_basisu"))
        t.image = (int)ExtNumber(*e, "source", -1);
      if (t.image < 0)
        if (const tinygltf::Value* e = ExtGet(st.extensions, "EXT_texture_webp"))
          t.image = (int)ExtNumber(*e, "source", -1);
    }
    if (st.sampler >= 0 && st.sampler < (int)src.samplers.size()) {
      const auto& s = src.samplers[st.sampler];
      t.wrapS = s.wrapS; t.wrapT = s.wrapT;
      t.minFilter = s.minFilter; t.magFilter = s.magFilter;
    }
  }

  // materials
  m.materials.resize(src.materials.size());
  for (size_t i = 0; i < src.materials.size(); i++) {
    const auto& sm = src.materials[i];
    Material& mat = m.materials[i];
    mat.name = sm.name;
    const auto& pbr = sm.pbrMetallicRoughness;
    if (pbr.baseColorFactor.size() >= 4)
      mat.baseColor = {(float)pbr.baseColorFactor[0], (float)pbr.baseColorFactor[1],
                       (float)pbr.baseColorFactor[2], (float)pbr.baseColorFactor[3]};
    mat.metallic = (float)pbr.metallicFactor;
    mat.roughness = (float)pbr.roughnessFactor;
    mat.baseColorTex = ConvertTexRef(pbr.baseColorTexture);
    mat.metallicRoughnessTex = ConvertTexRef(pbr.metallicRoughnessTexture);
    if (sm.emissiveFactor.size() >= 3)
      mat.emissive = {(float)sm.emissiveFactor[0], (float)sm.emissiveFactor[1],
                      (float)sm.emissiveFactor[2]};
    mat.emissiveTex = ConvertTexRef(sm.emissiveTexture);
    mat.alphaCutoff = (float)sm.alphaCutoff;
    mat.alphaMode = sm.alphaMode == "MASK" ? 1 : sm.alphaMode == "BLEND" ? 2 : 0;
    mat.doubleSided = sm.doubleSided;
    {
      tinygltf::TextureInfo nti;
      nti.index = sm.normalTexture.index;
      nti.texCoord = sm.normalTexture.texCoord;
      nti.extensions = sm.normalTexture.extensions;
      mat.normalTex = ConvertTexRef(nti);
      mat.normalScale = (float)sm.normalTexture.scale;
      tinygltf::TextureInfo oti;
      oti.index = sm.occlusionTexture.index;
      oti.texCoord = sm.occlusionTexture.texCoord;
      oti.extensions = sm.occlusionTexture.extensions;
      mat.occlusionTex = ConvertTexRef(oti);
      mat.occlusionStrength = (float)sm.occlusionTexture.strength;
    }
    if (ExtGet(sm.extensions, "KHR_materials_unlit")) mat.unlit = true;
    if (const tinygltf::Value* e = ExtGet(sm.extensions, "KHR_materials_emissive_strength"))
      mat.emissiveStrength = (float)ExtNumber(*e, "emissiveStrength", 1.0);
    if (const tinygltf::Value* e = ExtGet(sm.extensions, "KHR_materials_specular")) {
      mat.specularFactor = (float)ExtNumber(*e, "specularFactor", 1.0);
      const tinygltf::Value& c = e->Get("specularColorFactor");
      if (c.IsArray() && c.ArrayLen() >= 3)
        mat.specularColor = {(float)c.Get(0).GetNumberAsDouble(),
                             (float)c.Get(1).GetNumberAsDouble(),
                             (float)c.Get(2).GetNumberAsDouble()};
    }
  }

  // meshes
  m.meshes.resize(src.meshes.size());
  for (size_t mi = 0; mi < src.meshes.size(); mi++) {
    const auto& sm = src.meshes[mi];
    Mesh& mesh = m.meshes[mi];
    mesh.name = sm.name;
    for (const auto& sp : sm.primitives) {
      Primitive prim;
      prim.material = sp.material;
      prim.mode = sp.mode >= 0 ? sp.mode : 4;
      m.morphTargetCount += (int)sp.targets.size();
      if (ExtGet(sp.extensions, "KHR_draco_mesh_compression")) {
        result.error =
            "This model uses Draco mesh compression, which GLBViewer does "
            "not decode yet. Re-export without Draco to preview it here.";
        return result;
      }
      auto attr = [&](const char* name) -> int {
        auto it = sp.attributes.find(name);
        return it == sp.attributes.end() ? -1 : it->second;
      };
      int posAcc = attr("POSITION");
      if (posAcc < 0) continue;
      std::vector<float> pos, nrm, uv0, uv1, col, tan, jnt, wgt;
      int comp = 0;
      std::string aerr;
      if (!ReadAccessorFloats(src, posAcc, pos, comp, aerr) || comp < 3) {
        result.error = "bad POSITION attribute: " + aerr;
        return result;
      }
      size_t vcount = pos.size() / comp;
      auto readOpt = [&](const char* name, std::vector<float>& dst, int& c) {
        int a = attr(name);
        c = 0;
        if (a < 0) return;
        std::string e;
        if (!ReadAccessorFloats(src, a, dst, c, e)) {
          result.warnings.push_back(std::string("ignoring bad ") + name + ": " + e);
          dst.clear(); c = 0;
        }
      };
      int nrmC = 0, uv0C = 0, uv1C = 0, colC = 0, tanC = 0, jntC = 0, wgtC = 0;
      readOpt("NORMAL", nrm, nrmC);
      readOpt("TEXCOORD_0", uv0, uv0C);
      readOpt("TEXCOORD_1", uv1, uv1C);
      readOpt("COLOR_0", col, colC);
      readOpt("TANGENT", tan, tanC);
      readOpt("JOINTS_0", jnt, jntC);
      readOpt("WEIGHTS_0", wgt, wgtC);
      prim.hasColor = colC >= 3;
      prim.hasTangent = tanC >= 4;
      prim.hasSkinData = jntC >= 4 && wgtC >= 4;

      prim.vertices.resize(vcount);
      prim.vertexCount = vcount;
      prim.bboxMin = {1e30f, 1e30f, 1e30f};
      prim.bboxMax = {-1e30f, -1e30f, -1e30f};
      for (size_t i = 0; i < vcount; i++) {
        Vertex& v = prim.vertices[i];
        std::memset(&v, 0, sizeof(v));
        v.pos[0] = pos[i * comp]; v.pos[1] = pos[i * comp + 1]; v.pos[2] = pos[i * comp + 2];
        prim.bboxMin.x = std::min(prim.bboxMin.x, v.pos[0]);
        prim.bboxMin.y = std::min(prim.bboxMin.y, v.pos[1]);
        prim.bboxMin.z = std::min(prim.bboxMin.z, v.pos[2]);
        prim.bboxMax.x = std::max(prim.bboxMax.x, v.pos[0]);
        prim.bboxMax.y = std::max(prim.bboxMax.y, v.pos[1]);
        prim.bboxMax.z = std::max(prim.bboxMax.z, v.pos[2]);
        if (nrmC >= 3) {
          v.normal[0] = nrm[i * nrmC]; v.normal[1] = nrm[i * nrmC + 1]; v.normal[2] = nrm[i * nrmC + 2];
        }
        if (uv0C >= 2) { v.uv0[0] = uv0[i * uv0C]; v.uv0[1] = uv0[i * uv0C + 1]; }
        if (uv1C >= 2) { v.uv1[0] = uv1[i * uv1C]; v.uv1[1] = uv1[i * uv1C + 1]; }
        else { v.uv1[0] = v.uv0[0]; v.uv1[1] = v.uv0[1]; }
        v.color[0] = v.color[1] = v.color[2] = v.color[3] = 255;
        if (colC >= 3) {
          v.color[0] = ToByte(col[i * colC]);
          v.color[1] = ToByte(col[i * colC + 1]);
          v.color[2] = ToByte(col[i * colC + 2]);
          if (colC >= 4) v.color[3] = ToByte(col[i * colC + 3]);
        }
        if (tanC >= 4) {
          v.tangent[0] = ToSByte(tan[i * tanC]);
          v.tangent[1] = ToSByte(tan[i * tanC + 1]);
          v.tangent[2] = ToSByte(tan[i * tanC + 2]);
          v.tangent[3] = tan[i * tanC + 3] < 0 ? -127 : 127;
        }
        if (prim.hasSkinData) {
          float wsum = 0;
          for (int k = 0; k < 4; k++) wsum += wgt[i * wgtC + k];
          for (int k = 0; k < 4; k++) {
            float j = jnt[i * jntC + k];
            v.joints[k] = (uint8_t)std::min(255.0f, std::max(0.0f, j));
            float w = wsum > 1e-6f ? wgt[i * wgtC + k] / wsum : (k == 0 ? 1.0f : 0.0f);
            v.weights[k] = ToByte(w);
          }
        } else {
          v.weights[0] = 255;
        }
      }

      if (sp.indices >= 0) {
        if (!ReadAccessorU32(src, sp.indices, prim.indices, aerr)) {
          result.error = "bad index accessor: " + aerr;
          return result;
        }
        for (uint32_t ix : prim.indices) {
          if (ix >= vcount) {
            result.error = "index out of range (file may be corrupt)";
            return result;
          }
        }
      }

      // Compute smooth normals when missing (triangles only).
      if (nrmC < 3 && (prim.mode == 4 || prim.mode == 5 || prim.mode == 6)) {
        std::vector<Vec3> acc(vcount, {0, 0, 0});
        auto tri = [&](uint32_t a, uint32_t b, uint32_t c) {
          if (a >= vcount || b >= vcount || c >= vcount) return;
          Vec3 pa{prim.vertices[a].pos[0], prim.vertices[a].pos[1], prim.vertices[a].pos[2]};
          Vec3 pb{prim.vertices[b].pos[0], prim.vertices[b].pos[1], prim.vertices[b].pos[2]};
          Vec3 pc{prim.vertices[c].pos[0], prim.vertices[c].pos[1], prim.vertices[c].pos[2]};
          Vec3 n = Cross(pb - pa, pc - pa);
          acc[a] = acc[a] + n; acc[b] = acc[b] + n; acc[c] = acc[c] + n;
        };
        size_t n = prim.indices.empty() ? vcount : prim.indices.size();
        auto at = [&](size_t i) -> uint32_t {
          return prim.indices.empty() ? (uint32_t)i : prim.indices[i];
        };
        if (prim.mode == 4)
          for (size_t i = 0; i + 2 < n; i += 3) tri(at(i), at(i + 1), at(i + 2));
        else if (prim.mode == 5)
          for (size_t i = 0; i + 2 < n; i++)
            (i % 2 == 0) ? tri(at(i), at(i + 1), at(i + 2))
                         : tri(at(i + 1), at(i), at(i + 2));
        else
          for (size_t i = 1; i + 1 < n; i++) tri(at(0), at(i), at(i + 1));
        for (size_t i = 0; i < vcount; i++) {
          Vec3 nn = Normalize(acc[i]);
          prim.vertices[i].normal[0] = nn.x;
          prim.vertices[i].normal[1] = nn.y;
          prim.vertices[i].normal[2] = nn.z;
        }
      }

      m.totalVertices += vcount;
      m.totalTriangles += prim.TriangleCount();
      mesh.primitives.push_back(std::move(prim));
    }
  }
  if (m.morphTargetCount > 0)
    result.warnings.push_back("model has morph targets; they are not rendered (base shape shown)");

  // nodes
  m.nodes.resize(src.nodes.size());
  for (size_t i = 0; i < src.nodes.size(); i++) {
    const auto& sn = src.nodes[i];
    Node& n = m.nodes[i];
    n.name = sn.name;
    n.mesh = sn.mesh;
    n.skin = sn.skin;
    n.light = sn.light;
    n.camera = sn.camera;
    n.children = sn.children;
    if (sn.translation.size() >= 3)
      n.translation = {(float)sn.translation[0], (float)sn.translation[1], (float)sn.translation[2]};
    if (sn.rotation.size() >= 4)
      n.rotation = Normalize({(float)sn.rotation[0], (float)sn.rotation[1],
                              (float)sn.rotation[2], (float)sn.rotation[3]});
    if (sn.scale.size() >= 3)
      n.scale = {(float)sn.scale[0], (float)sn.scale[1], (float)sn.scale[2]};
    if (sn.matrix.size() >= 16) {
      n.hasMatrix = true;
      for (int k = 0; k < 16; k++) n.matrix.m[k] = (float)sn.matrix[k];
    }
  }
  int sceneIndex = src.defaultScene >= 0 ? src.defaultScene : 0;
  if (sceneIndex < (int)src.scenes.size())
    m.sceneRoots = src.scenes[sceneIndex].nodes;
  if (m.sceneRoots.empty() && !m.nodes.empty()) {
    std::vector<bool> isChild(m.nodes.size(), false);
    for (const auto& n : m.nodes)
      for (int c : n.children)
        if (c >= 0 && c < (int)m.nodes.size()) isChild[c] = true;
    for (size_t i = 0; i < m.nodes.size(); i++)
      if (!isChild[i]) m.sceneRoots.push_back((int)i);
  }

  // skins
  m.skins.resize(src.skins.size());
  for (size_t i = 0; i < src.skins.size(); i++) {
    const auto& ss = src.skins[i];
    Skin& sk = m.skins[i];
    sk.name = ss.name;
    sk.joints = ss.joints;
    sk.inverseBind.assign(ss.joints.size(), Mat4::Identity());
    if (ss.inverseBindMatrices >= 0) {
      std::vector<float> ibm;
      int c = 0;
      std::string e;
      if (ReadAccessorFloats(src, ss.inverseBindMatrices, ibm, c, e) && c == 16) {
        size_t count = std::min(sk.joints.size(), ibm.size() / 16);
        for (size_t j = 0; j < count; j++)
          std::memcpy(sk.inverseBind[j].m, &ibm[j * 16], sizeof(float) * 16);
      } else {
        result.warnings.push_back("could not read inverse bind matrices for a skin");
      }
    }
    if (ss.joints.size() > 255)
      result.warnings.push_back("skin has more than 255 joints; extra joints are clamped");
  }

  // KHR_lights_punctual
  if (const tinygltf::Value* ext = ExtGet(src.extensions, "KHR_lights_punctual")) {
    const tinygltf::Value& lights = ext->Get("lights");
    if (lights.IsArray()) {
      for (size_t i = 0; i < lights.ArrayLen(); i++) {
        const tinygltf::Value& sl = lights.Get(i);
        Light l;
        std::string type = sl.Get("type").IsString()
                               ? sl.Get("type").Get<std::string>() : "";
        l.type = type == "point" ? 1 : type == "spot" ? 2 : 0;
        const tinygltf::Value& c = sl.Get("color");
        if (c.IsArray() && c.ArrayLen() >= 3)
          l.color = {(float)c.Get(0).GetNumberAsDouble(),
                     (float)c.Get(1).GetNumberAsDouble(),
                     (float)c.Get(2).GetNumberAsDouble()};
        l.intensity = (float)ExtNumber(sl, "intensity", 1.0);
        l.range = (float)ExtNumber(sl, "range", 0);
        const tinygltf::Value& spot = sl.Get("spot");
        if (spot.IsObject()) {
          l.innerCone = (float)ExtNumber(spot, "innerConeAngle", 0);
          l.outerCone = (float)ExtNumber(spot, "outerConeAngle", 0.7853981);
        }
        m.lights.push_back(l);
      }
    }
  }

  // animations
  for (const auto& sa : src.animations) {
    Animation anim;
    anim.name = sa.name;
    for (const auto& ss : sa.samplers) {
      AnimSampler s;
      s.interpolation = ss.interpolation == "STEP" ? 1
                        : ss.interpolation == "CUBICSPLINE" ? 2 : 0;
      std::vector<float> times, values;
      int tc = 0, vc = 0;
      std::string e;
      if (ReadAccessorFloats(src, ss.input, times, tc, e))
        s.times = times;
      if (ReadAccessorFloats(src, ss.output, values, vc, e)) {
        s.values = values;
        s.components = vc;
      }
      if (!s.times.empty()) s.duration = *std::max_element(s.times.begin(), s.times.end());
      anim.duration = std::max(anim.duration, s.duration);
      anim.samplers.push_back(std::move(s));
    }
    for (const auto& sc : sa.channels) {
      if (sc.target_path == "weights") continue;  // morphs not rendered
      AnimChannel ch;
      ch.node = sc.target_node;
      ch.sampler = sc.sampler;
      ch.path = sc.target_path == "rotation" ? 1
                : sc.target_path == "scale" ? 2 : 0;
      if (ch.node >= 0 && ch.sampler >= 0 &&
          ch.sampler < (int)anim.samplers.size())
        anim.channels.push_back(ch);
    }
    if (!anim.channels.empty()) m.animations.push_back(std::move(anim));
  }

  // world bbox (bind pose)
  {
    std::vector<Mat4> world;
    EvaluateWorldMatrices(m, -1, 0, world);
    bool first = true;
    for (size_t ni = 0; ni < m.nodes.size(); ni++) {
      const Node& n = m.nodes[ni];
      if (n.mesh < 0 || n.mesh >= (int)m.meshes.size()) continue;
      // Skinned vertices are already in world/bind space in glTF; the node
      // transform must not be applied again for bbox purposes.
      bool skinned = n.skin >= 0;
      for (const auto& prim : m.meshes[n.mesh].primitives) {
        if (prim.vertices.empty()) continue;
        for (int corner = 0; corner < 8; corner++) {
          Vec3 p{(corner & 1) ? prim.bboxMax.x : prim.bboxMin.x,
                 (corner & 2) ? prim.bboxMax.y : prim.bboxMin.y,
                 (corner & 4) ? prim.bboxMax.z : prim.bboxMin.z};
          if (!skinned) p = TransformPoint(world[ni], p);
          if (first) { m.bboxMin = m.bboxMax = p; first = false; }
          m.bboxMin.x = std::min(m.bboxMin.x, p.x);
          m.bboxMin.y = std::min(m.bboxMin.y, p.y);
          m.bboxMin.z = std::min(m.bboxMin.z, p.z);
          m.bboxMax.x = std::max(m.bboxMax.x, p.x);
          m.bboxMax.y = std::max(m.bboxMax.y, p.y);
          m.bboxMax.z = std::max(m.bboxMax.z, p.z);
        }
      }
    }
    m.hasBbox = !first;
  }

  // Animated models: frame on the default animation's first pose (the same
  // walk/idle/run choice the viewer auto-plays), in-place so root motion
  // does not shift the framing centre away from where the model is shown.
  // The bind pose can be lying down / elsewhere, and the full motion extent
  // would make the model tiny in frame; the user can zoom out if needed.
  if (!m.animations.empty() && m.hasBbox && m.totalVertices <= 2000000) {
    bool resetDone = false;
    auto grow = [&](Vec3 p) {
      if (!resetDone) { m.bboxMin = m.bboxMax = p; resetDone = true; return; }
      m.bboxMin.x = std::min(m.bboxMin.x, p.x);
      m.bboxMin.y = std::min(m.bboxMin.y, p.y);
      m.bboxMin.z = std::min(m.bboxMin.z, p.z);
      m.bboxMax.x = std::max(m.bboxMax.x, p.x);
      m.bboxMax.y = std::max(m.bboxMax.y, p.y);
      m.bboxMax.z = std::max(m.bboxMax.z, p.z);
    };
    const int kSamples = 1;
    {
      int ai = PreferredAnimationIndex(m);
      float dur = ai >= 0 ? m.animations[ai].duration : 0;
      for (int si = 0; si < kSamples; si++) {
        float t = dur > 0 ? dur * si / kSamples : 0;
        std::vector<Mat4> world;
        EvaluateWorldMatrices(m, ai, t, world, /*inPlace=*/true);
        for (size_t ni = 0; ni < m.nodes.size(); ni++) {
          const Node& n = m.nodes[ni];
          if (n.mesh < 0 || n.mesh >= (int)m.meshes.size()) continue;
          std::vector<Mat4> jointMats;
          bool skinned = n.skin >= 0 && n.skin < (int)m.skins.size();
          if (skinned) ComputeJointMatrices(m, m.skins[n.skin], world, jointMats);
          for (const auto& prim : m.meshes[n.mesh].primitives) {
            size_t vc = prim.vertices.size();
            if (!vc) continue;
            size_t step = std::max<size_t>(1, vc / 2000);
            for (size_t vi = 0; vi < vc; vi += step) {
              const Vertex& v = prim.vertices[vi];
              Vec3 p{v.pos[0], v.pos[1], v.pos[2]};
              if (skinned && prim.hasSkinData) {
                Vec3 acc{0, 0, 0};
                float wsum = 0;
                for (int k = 0; k < 4; k++) {
                  float w = v.weights[k] / 255.0f;
                  if (w <= 0 || v.joints[k] >= jointMats.size()) continue;
                  Vec3 tp = TransformPoint(jointMats[v.joints[k]], p);
                  acc = acc + tp * w;
                  wsum += w;
                }
                if (wsum > 1e-6f) grow(acc * (1.0f / wsum));
              } else if (!skinned) {
                grow(TransformPoint(world[ni], p));
              }
            }
          }
        }
      }
    }
  }

  result.ok = true;
  return result;
}

LoadResult LoadModel(const std::string& pathUtf8, const LoadOptions& opts) {
  return LoadModelImpl(pathUtf8, nullptr, 0, opts);
}

LoadResult LoadModelFromMemory(const unsigned char* data, size_t size,
                               const LoadOptions& opts) {
  return LoadModelImpl(std::string(), data, size, opts);
}

// ---------------- animation / evaluation ----------------
namespace {

void SampleSampler(const AnimSampler& s, float t, float* out) {
  int comp = s.components;
  if (s.times.empty() || s.values.empty() || comp == 0) return;
  size_t keys = s.times.size();
  size_t stride = (size_t)comp * (s.interpolation == 2 ? 3 : 1);
  auto keyValue = [&](size_t k, int part) -> const float* {
    // part: 0 = in-tangent, 1 = value, 2 = out-tangent (cubic); else value
    size_t off = k * stride + (s.interpolation == 2 ? (size_t)part * comp : 0);
    if (off + comp > s.values.size()) off = s.values.size() >= (size_t)comp
                                                ? s.values.size() - comp : 0;
    return &s.values[off];
  };
  if (t <= s.times.front() || keys == 1) {
    std::memcpy(out, keyValue(0, 1), sizeof(float) * comp);
    return;
  }
  if (t >= s.times.back()) {
    std::memcpy(out, keyValue(keys - 1, 1), sizeof(float) * comp);
    return;
  }
  size_t hi = std::upper_bound(s.times.begin(), s.times.end(), t) - s.times.begin();
  size_t lo = hi - 1;
  float t0 = s.times[lo], t1 = s.times[hi];
  float dt = t1 - t0;
  float f = dt > 1e-9f ? (t - t0) / dt : 0.0f;
  const float* v0 = keyValue(lo, 1);
  const float* v1 = keyValue(hi, 1);
  if (s.interpolation == 1) {  // STEP
    std::memcpy(out, v0, sizeof(float) * comp);
  } else if (s.interpolation == 2) {  // CUBICSPLINE (Hermite)
    const float* m0 = keyValue(lo, 2);
    const float* m1 = keyValue(hi, 0);
    float f2 = f * f, f3 = f2 * f;
    float h00 = 2 * f3 - 3 * f2 + 1, h10 = f3 - 2 * f2 + f;
    float h01 = -2 * f3 + 3 * f2, h11 = f3 - f2;
    for (int c = 0; c < comp; c++)
      out[c] = h00 * v0[c] + h10 * dt * m0[c] + h01 * v1[c] + h11 * dt * m1[c];
  } else if (comp == 4) {  // rotation: slerp
    Quat q = Slerp({v0[0], v0[1], v0[2], v0[3]}, {v1[0], v1[1], v1[2], v1[3]}, f);
    out[0] = q.x; out[1] = q.y; out[2] = q.z; out[3] = q.w;
  } else {
    for (int c = 0; c < comp; c++) out[c] = v0[c] + (v1[c] - v0[c]) * f;
  }
}

struct PosedTRS {
  Vec3 translation; Quat rotation; Vec3 scale; bool hasMatrix;
};
void EvaluateNode(const Model& model, int index, const Mat4& parent,
                  const std::vector<PosedTRS>& posed, std::vector<Mat4>& world,
                  std::vector<bool>& visited, int depth) {
  if (index < 0 || index >= (int)model.nodes.size() || depth > 512) return;
  if (visited[index]) return;
  visited[index] = true;
  const PosedTRS& n = posed[index];
  Mat4 local = n.hasMatrix ? model.nodes[index].matrix
                           : Mat4::FromTRS(n.translation, n.rotation, n.scale);
  world[index] = parent * local;
  for (int child : model.nodes[index].children)
    EvaluateNode(model, child, world[index], posed, world, visited, depth + 1);
}

}  // namespace

int PreferredAnimationIndex(const Model& model, bool preferIdleFirst) {
  if (model.animations.empty()) return -1;
  const char* prefsWalkFirst[] = {"walk", "idle", "run"};
  const char* prefsIdleFirst[] = {"idle", "walk", "run"};
  const char* const* prefs = preferIdleFirst ? prefsIdleFirst : prefsWalkFirst;
  for (int p = 0; p < 3; p++) {
    for (size_t i = 0; i < model.animations.size(); i++) {
      std::string name = model.animations[i].name;
      for (char& ch : name) ch = (char)std::tolower((unsigned char)ch);
      if (name.find(prefs[p]) != std::string::npos) return (int)i;
    }
  }
  return 0;
}

// The viewer is a single-asset preview. Anchor its main skinned mesh, or
// the largest rigid mesh if there is no skin. Prefer the hips/pelvis joint
// over an exporter's stationary skeleton root.
static int InPlaceAnchor(const Model& model) {
  const int count = (int)model.nodes.size();
  int meshNode = -1, skinIndex = -1;
  size_t largestMesh = 0, largestSkin = 0;
  for (int i = 0; i < count; ++i) {
    const Node& n = model.nodes[i];
    if (n.mesh < 0 || n.mesh >= (int)model.meshes.size()) continue;
    size_t vertices = 0, skinned = 0;
    for (const Primitive& p : model.meshes[n.mesh].primitives) {
      // vertexCount, not vertices.size(): the viewer frees CPU vertices
      // after GPU upload, which silently disabled in-place (v1.2.4 bug).
      const size_t vc = std::max(p.vertexCount, p.vertices.size());
      vertices += vc;
      if (p.hasSkinData) skinned += vc;
    }
    if (vertices > largestMesh) { largestMesh = vertices; meshNode = i; }
    if (skinned > largestSkin && n.skin >= 0 && n.skin < (int)model.skins.size() &&
        !model.skins[n.skin].joints.empty()) {
      largestSkin = skinned;
      skinIndex = n.skin;
    }
  }
  if (skinIndex < 0) return meshNode;
  const auto& joints = model.skins[skinIndex].joints;
  std::vector<bool> isJoint(count, false), hasJointParent(count, false);
  std::vector<int> parentOf(count, -1);
  for (int i = 0; i < count; ++i)
    for (int c : model.nodes[i].children)
      if (c >= 0 && c < count) parentOf[c] = i;
  auto depthOf = [&](int n) {
    int d = 0;
    for (int p = parentOf[n]; p >= 0 && d < count; p = parentOf[p]) ++d;
    return d;
  };
  // Hips/pelvis by substring, so "mixamorig:Hips", "Hips_01", "Bip01 Pelvis"
  // and "J_Bip_C_Hips" all match. Pick the shallowest match.
  int named = -1, namedDepth = 0;
  for (int j : joints) {
    if (j < 0 || j >= count) continue;
    isJoint[j] = true;
    std::string name = model.nodes[j].name;
    for (char& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (name.find("hips") == std::string::npos &&
        name.find("pelvis") == std::string::npos)
      continue;
    const int d = depthOf(j);
    if (named < 0 || d < namedDepth) { named = j; namedDepth = d; }
  }
  if (named >= 0) return named;
  // Mark descendants of joints, including through non-joint helper nodes.
  std::vector<int> pending;
  for (int j : joints) if (j >= 0 && j < count)
    for (int child : model.nodes[j].children) pending.push_back(child);
  while (!pending.empty()) {
    int i = pending.back();
    pending.pop_back();
    if (i < 0 || i >= count || hasJointParent[i]) continue;
    hasJointParent[i] = true;
    if (!isJoint[i])
      for (int child : model.nodes[i].children) pending.push_back(child);
  }
  for (int j : joints)
    if (j >= 0 && j < count && !hasJointParent[j]) return j;
  return meshNode;
}

void EvaluateWorldMatrices(const Model& model, int animIndex, float timeSec,
                           std::vector<Mat4>& outWorld, bool inPlace) {
  outWorld.assign(model.nodes.size(), Mat4::Identity());
  std::vector<PosedTRS> posed(model.nodes.size());
  for (size_t i = 0; i < model.nodes.size(); i++) {
    const Node& n = model.nodes[i];
    posed[i] = {n.translation, n.rotation, n.scale, n.hasMatrix};
  }
  if (animIndex >= 0 && animIndex < (int)model.animations.size()) {
    const Animation& anim = model.animations[animIndex];
    float t = timeSec;
    if (anim.duration > 0) {
      t = std::fmod(t, anim.duration);
      if (t < 0) t += anim.duration;
    }
    for (const AnimChannel& ch : anim.channels) {
      if (ch.node < 0 || ch.node >= (int)posed.size()) continue;
      const AnimSampler& s = anim.samplers[ch.sampler];
      float v[4] = {0, 0, 0, 1};
      SampleSampler(s, t, v);
      PosedTRS& n = posed[ch.node];
      n.hasMatrix = false;
      if (ch.path == 0 && s.components >= 3) n.translation = {v[0], v[1], v[2]};
      else if (ch.path == 1 && s.components >= 4)
        n.rotation = Normalize({v[0], v[1], v[2], v[3]});
      else if (ch.path == 2 && s.components >= 3) n.scale = {v[0], v[1], v[2]};
    }
  }
  std::vector<bool> visited(model.nodes.size(), false);
  for (int root : model.sceneRoots)
    EvaluateNode(model, root, Mat4::Identity(), posed, outWorld, visited, 0);
  // Nodes not reachable from the scene still get evaluated (joints often are).
  for (size_t i = 0; i < model.nodes.size(); i++)
    if (!visited[i])
      EvaluateNode(model, (int)i, Mat4::Identity(), posed, outWorld, visited, 0);

  // In-place: anchor the main mesh (hips/pelvis if skinned) at its
  // first-frame world XZ. Done after full pose evaluation, so it works
  // regardless of which node carries the root motion or how the exporter
  // rotated/scaled the armature. Y (bob/jump) and orientation are kept.
  if (!inPlace || animIndex < 0 || animIndex >= (int)model.animations.size())
    return;
  const int anchor = InPlaceAnchor(model);
  if (anchor < 0) return;
  std::vector<Mat4> first;
  EvaluateWorldMatrices(model, animIndex, 0.0f, first, false);
  const float dx = first[anchor].m[12] - outWorld[anchor].m[12];
  const float dz = first[anchor].m[14] - outWorld[anchor].m[14];
  if (!std::isfinite(dx) || !std::isfinite(dz)) return;
  // Ancestors of the anchor (e.g. a static "Root" joint above Mixamo Hips)
  // must not be dragged backwards by the hips' travel: that stretched the
  // Root->Hips bone line in Bones view. Lock each ancestor at its own
  // first-frame XZ instead; everything else follows the anchor offset.
  std::vector<int> parentOf(model.nodes.size(), -1);
  for (size_t i = 0; i < model.nodes.size(); ++i)
    for (int c : model.nodes[i].children)
      if (c >= 0 && c < (int)parentOf.size()) parentOf[c] = (int)i;
  std::vector<bool> isAncestor(model.nodes.size(), false);
  for (int p = parentOf[anchor], guard = 0;
       p >= 0 && guard < (int)model.nodes.size(); p = parentOf[p], ++guard)
    isAncestor[p] = true;
  for (size_t i = 0; i < outWorld.size(); ++i) {
    Mat4& world = outWorld[i];
    if (isAncestor[i]) {
      world.m[12] = first[i].m[12];
      world.m[14] = first[i].m[14];
    } else {
      world.m[12] += dx;
      world.m[14] += dz;
    }
  }
}

void ComputeJointMatrices(const Model& model, const Skin& skin,
                          const std::vector<Mat4>& world,
                          std::vector<Mat4>& out) {
  (void)model;
  out.resize(skin.joints.size());
  for (size_t i = 0; i < skin.joints.size(); i++) {
    int j = skin.joints[i];
    Mat4 w = (j >= 0 && j < (int)world.size()) ? world[j] : Mat4::Identity();
    out[i] = w * skin.inverseBind[i];
  }
}

std::string ModelInfoText(const Model& m, const std::string& fileNameUtf8) {
  char buf[4096];
  Vec3 size = m.bboxMax - m.bboxMin;
  std::string s;
  auto add = [&](const char* fmt, auto... args) {
    std::snprintf(buf, sizeof(buf), fmt, args...);
    s += buf;
  };
  add("File: %s\n", fileNameUtf8.c_str());
  if (m.fileSize) add("Size: %.2f MB\n", m.fileSize / 1048576.0);
  if (!m.generator.empty()) add("Generator: %s\n", m.generator.c_str());
  add("Meshes: %zu   Primitives: ", m.meshes.size());
  size_t prims = 0;
  for (const auto& mesh : m.meshes) prims += mesh.primitives.size();
  add("%zu\n", prims);
  add("Vertices: %zu   Triangles: %zu\n", m.totalVertices, m.totalTriangles);
  add("Materials: %zu   Textures: %zu   Images: %zu\n", m.materials.size(),
      m.textures.size(), m.images.size());
  for (size_t i = 0; i < m.images.size(); i++) {
    const Image& im = m.images[i];
    add("  image %zu: %dx%d, %d ch%s%s\n", i, im.width, im.height, im.components,
        im.mimeType.empty() ? "" : (", " + im.mimeType).c_str(),
        im.decodeFailed ? "  [DECODE FAILED]" : "");
  }
  add("Nodes: %zu   Skins: %zu   Lights: %zu\n", m.nodes.size(), m.skins.size(),
      m.lights.size());
  add("Animations: %zu\n", m.animations.size());
  for (size_t i = 0; i < m.animations.size(); i++)
    add("  [%zu] %s  (%.2fs, %zu channels)\n", i,
        m.animations[i].name.empty() ? "(unnamed)" : m.animations[i].name.c_str(),
        m.animations[i].duration, m.animations[i].channels.size());
  if (m.hasBbox)
    add("Bounds: %.3f x %.3f x %.3f m  (min %.3f, %.3f, %.3f)\n", size.x, size.y,
        size.z, m.bboxMin.x, m.bboxMin.y, m.bboxMin.z);
  if (m.morphTargetCount)
    add("Morph targets: %d (not rendered)\n", m.morphTargetCount);
  if (!m.extensionsUsed.empty()) {
    s += "Extensions used:";
    for (const auto& e : m.extensionsUsed) s += " " + e;
    s += "\n";
  }
  if (!m.extensionsRequired.empty()) {
    s += "Extensions required:";
    for (const auto& e : m.extensionsRequired) s += " " + e;
    s += "\n";
  }
  return s;
}

}  // namespace glbv
