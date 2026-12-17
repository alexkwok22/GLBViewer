// GLBViewer - lightweight native Windows .glb/.gltf previewer.
// Win32 + OpenGL 3.3 core, no runtime dependencies beyond Windows itself.
// Idle memory is dominated by the model + GPU buffers; CPU copies of
// vertices/textures are freed right after upload.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <psapi.h>
#include <GL/gl.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "model.h"

using namespace glbv;

static const wchar_t* kAppName = L"GLBViewer v1.2.6";  // version in title bar: check which build is running
static const wchar_t* kVersion = L"1.2.6";
static const wchar_t* kWindowClass = L"GLBViewerMain";

// ---------------- OpenGL 3.3 entry points (loaded at runtime) ----------------
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE_BUFFER 0x8C2A
#define GL_RGBA32F 0x8814
#define GL_SRGB8_ALPHA8 0x8C43
#define GL_SRGB8 0x8C41
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_MIRRORED_REPEAT 0x8370
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#define GL_MULTISAMPLE 0x809D
#define GL_POLYGON_OFFSET_LINE 0x2A02
#define GL_RED 0x1903
#define GL_RG 0x8227
#define GL_R8 0x8229
#define GL_RG8 0x822B
#define GL_RGB8 0x8051
#define GL_RGBA8 0x8058

typedef void(APIENTRY* PFN_glGenBuffers)(GLsizei, GLuint*);
typedef void(APIENTRY* PFN_glBindBuffer)(GLenum, GLuint);
typedef void(APIENTRY* PFN_glBufferData)(GLenum, GLsizeiptr, const void*, GLenum);
typedef void(APIENTRY* PFN_glBufferSubData)(GLenum, GLintptr, GLsizeiptr, const void*);
typedef void(APIENTRY* PFN_glDeleteBuffers)(GLsizei, const GLuint*);
typedef void(APIENTRY* PFN_glGenVertexArrays)(GLsizei, GLuint*);
typedef void(APIENTRY* PFN_glBindVertexArray)(GLuint);
typedef void(APIENTRY* PFN_glDeleteVertexArrays)(GLsizei, const GLuint*);
typedef void(APIENTRY* PFN_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
typedef void(APIENTRY* PFN_glEnableVertexAttribArray)(GLuint);
typedef GLuint(APIENTRY* PFN_glCreateShader)(GLenum);
typedef void(APIENTRY* PFN_glShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
typedef void(APIENTRY* PFN_glCompileShader)(GLuint);
typedef void(APIENTRY* PFN_glGetShaderiv)(GLuint, GLenum, GLint*);
typedef void(APIENTRY* PFN_glGetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
typedef GLuint(APIENTRY* PFN_glCreateProgram)();
typedef void(APIENTRY* PFN_glAttachShader)(GLuint, GLuint);
typedef void(APIENTRY* PFN_glLinkProgram)(GLuint);
typedef void(APIENTRY* PFN_glGetProgramiv)(GLuint, GLenum, GLint*);
typedef void(APIENTRY* PFN_glGetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
typedef void(APIENTRY* PFN_glUseProgram)(GLuint);
typedef void(APIENTRY* PFN_glDeleteShader)(GLuint);
typedef void(APIENTRY* PFN_glDeleteProgram)(GLuint);
typedef GLint(APIENTRY* PFN_glGetUniformLocation)(GLuint, const GLchar*);
typedef void(APIENTRY* PFN_glUniform1i)(GLint, GLint);
typedef void(APIENTRY* PFN_glUniform1f)(GLint, GLfloat);
typedef void(APIENTRY* PFN_glUniform3f)(GLint, GLfloat, GLfloat, GLfloat);
typedef void(APIENTRY* PFN_glUniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
typedef void(APIENTRY* PFN_glUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*);
typedef void(APIENTRY* PFN_glUniformMatrix3fv)(GLint, GLsizei, GLboolean, const GLfloat*);
typedef void(APIENTRY* PFN_glActiveTexture)(GLenum);
typedef void(APIENTRY* PFN_glGenerateMipmap)(GLenum);
typedef void(APIENTRY* PFN_glTexBuffer)(GLenum, GLenum, GLuint);

static PFN_glGenBuffers glGenBuffers_;
static PFN_glBindBuffer glBindBuffer_;
static PFN_glBufferData glBufferData_;
static PFN_glBufferSubData glBufferSubData_;
static PFN_glDeleteBuffers glDeleteBuffers_;
static PFN_glGenVertexArrays glGenVertexArrays_;
static PFN_glBindVertexArray glBindVertexArray_;
static PFN_glDeleteVertexArrays glDeleteVertexArrays_;
static PFN_glVertexAttribPointer glVertexAttribPointer_;
static PFN_glEnableVertexAttribArray glEnableVertexAttribArray_;
static PFN_glCreateShader glCreateShader_;
static PFN_glShaderSource glShaderSource_;
static PFN_glCompileShader glCompileShader_;
static PFN_glGetShaderiv glGetShaderiv_;
static PFN_glGetShaderInfoLog glGetShaderInfoLog_;
static PFN_glCreateProgram glCreateProgram_;
static PFN_glAttachShader glAttachShader_;
static PFN_glLinkProgram glLinkProgram_;
static PFN_glGetProgramiv glGetProgramiv_;
static PFN_glGetProgramInfoLog glGetProgramInfoLog_;
static PFN_glUseProgram glUseProgram_;
static PFN_glDeleteShader glDeleteShader_;
static PFN_glDeleteProgram glDeleteProgram_;
static PFN_glGetUniformLocation glGetUniformLocation_;
static PFN_glUniform1i glUniform1i_;
static PFN_glUniform1f glUniform1f_;
static PFN_glUniform3f glUniform3f_;
static PFN_glUniform4f glUniform4f_;
static PFN_glUniformMatrix4fv glUniformMatrix4fv_;
static PFN_glUniformMatrix3fv glUniformMatrix3fv_;
static PFN_glActiveTexture glActiveTexture_;
static PFN_glGenerateMipmap glGenerateMipmap_;
static PFN_glTexBuffer glTexBuffer_;

#define LOAD_GL(name) \
  name##_ = (PFN_##name)wglGetProcAddress(#name); \
  if (!name##_) return false
static bool LoadGLFunctions() {
  LOAD_GL(glGenBuffers); LOAD_GL(glBindBuffer); LOAD_GL(glBufferData);
  LOAD_GL(glBufferSubData); LOAD_GL(glDeleteBuffers);
  LOAD_GL(glGenVertexArrays); LOAD_GL(glBindVertexArray);
  LOAD_GL(glDeleteVertexArrays); LOAD_GL(glVertexAttribPointer);
  LOAD_GL(glEnableVertexAttribArray); LOAD_GL(glCreateShader);
  LOAD_GL(glShaderSource); LOAD_GL(glCompileShader); LOAD_GL(glGetShaderiv);
  LOAD_GL(glGetShaderInfoLog); LOAD_GL(glCreateProgram);
  LOAD_GL(glAttachShader); LOAD_GL(glLinkProgram); LOAD_GL(glGetProgramiv);
  LOAD_GL(glGetProgramInfoLog); LOAD_GL(glUseProgram); LOAD_GL(glDeleteShader);
  LOAD_GL(glDeleteProgram); LOAD_GL(glGetUniformLocation);
  LOAD_GL(glUniform1i); LOAD_GL(glUniform1f); LOAD_GL(glUniform3f);
  LOAD_GL(glUniform4f); LOAD_GL(glUniformMatrix4fv);
  LOAD_GL(glUniformMatrix3fv); LOAD_GL(glActiveTexture);
  LOAD_GL(glGenerateMipmap); LOAD_GL(glTexBuffer);
  return true;
}
#undef LOAD_GL

// ---------------- shaders ----------------
static const char* kMeshVert = R"GLSL(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUv0;
layout(location=3) in vec2 aUv1;
layout(location=4) in vec4 aColor;
layout(location=5) in vec4 aTangent;
layout(location=6) in vec4 aJoints;
layout(location=7) in vec4 aWeights;
uniform mat4 uMVP;
uniform mat4 uModel;
uniform mat3 uNormalMat;
uniform int uSkinned;
uniform samplerBuffer uJoints;
out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv0;
out vec2 vUv1;
out vec4 vColor;
out vec3 vTangent;
out float vTangentW;
mat4 jointMatrix(float idx) {
  int i = int(idx + 0.5) * 4;
  return mat4(texelFetch(uJoints, i), texelFetch(uJoints, i+1),
              texelFetch(uJoints, i+2), texelFetch(uJoints, i+3));
}
void main() {
  vec4 pos = vec4(aPos, 1.0);
  vec3 nrm = aNormal;
  vec3 tan = aTangent.xyz;
  if (uSkinned == 1) {
    mat4 skin = aWeights.x * jointMatrix(aJoints.x)
              + aWeights.y * jointMatrix(aJoints.y)
              + aWeights.z * jointMatrix(aJoints.z)
              + aWeights.w * jointMatrix(aJoints.w);
    pos = skin * pos;
    mat3 sm = mat3(skin);
    nrm = sm * nrm;
    tan = sm * tan;
    vWorldPos = pos.xyz;
    vNormal = nrm;
    vTangent = tan;
  } else {
    vec4 wp = uModel * pos;
    vWorldPos = wp.xyz;
    vNormal = uNormalMat * nrm;
    vTangent = uNormalMat * tan;
  }
  vUv0 = aUv0; vUv1 = aUv1; vColor = aColor; vTangentW = aTangent.w;
  gl_Position = uMVP * pos;
}
)GLSL";

static const char* kMeshFrag = R"GLSL(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv0;
in vec2 vUv1;
in vec4 vColor;
in vec3 vTangent;
in float vTangentW;
out vec4 fragColor;

uniform vec3 uCamPos;
uniform vec4 uBaseColor;
uniform float uMetallic;
uniform float uRoughness;
uniform vec3 uEmissive;
uniform float uAlphaCutoff;
uniform int uAlphaMode;      // 0 opaque 1 mask 2 blend
uniform int uUnlit;
uniform int uFlatMode;
uniform vec4 uFlatColor;
uniform int uIgnoreVertexColor;
uniform int uHasTangent;
uniform float uNormalScale;
uniform float uOcclusionStrength;
uniform float uSpecularFactor;
uniform vec3 uSpecularColor;
uniform float uExposure;
// bit i set => map i present: 0 base,1 metalRough,2 normal,3 occlusion,4 emissive
uniform int uTexFlags;
uniform int uTexCoordSel[5];
uniform vec4 uTexXform[5];   // offset.xy, scale.zw
uniform float uTexRot[5];
uniform sampler2D uTexBase;
uniform sampler2D uTexMR;
uniform sampler2D uTexNormal;
uniform sampler2D uTexOcc;
uniform sampler2D uTexEmissive;
// lights: posType.w: 0 directional(dir in xyz),1 point,2 spot
uniform int uLightCount;
uniform vec4 uLightPosType[4];
uniform vec4 uLightColor[4];     // rgb * intensity packed by CPU
uniform vec4 uLightDirRange[4];  // xyz dir, w range (0=inf)
uniform vec2 uLightCone[4];      // cosInner, cosOuter

const float PI = 3.14159265359;

vec2 xformUv(int i) {
  vec2 uv = uTexCoordSel[i] == 1 ? vUv1 : vUv0;
  float r = uTexRot[i];
  float c = cos(r), s = sin(r);
  uv = mat2(c, s, -s, c) * (uv * uTexXform[i].zw) + uTexXform[i].xy;
  return uv;
}
bool hasTex(int i) { return (uTexFlags & (1 << i)) != 0; }

// Procedural studio environment: gradient sky/ground + key-light glow.
// Stands in for an HDR IBL so metals are not black, at zero texture cost.
vec3 envColor(vec3 dir, float roughness) {
  float h = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
  vec3 sky = mix(vec3(0.55, 0.60, 0.68), vec3(0.85, 0.90, 1.0), pow(h, 1.5));
  vec3 ground = mix(vec3(0.16, 0.15, 0.14), vec3(0.38, 0.36, 0.33), h);
  vec3 col = dir.y >= 0.0 ? sky : ground;
  vec3 avg = vec3(0.45, 0.47, 0.50);
  col = mix(col, avg, roughness * 0.75);
  // soft sun/key glow
  vec3 keyDir = normalize(vec3(0.5, 0.8, 0.6));
  float sun = pow(max(dot(dir, keyDir), 0.0), mix(180.0, 6.0, roughness));
  col += vec3(1.0, 0.95, 0.88) * sun * mix(2.2, 0.25, roughness);
  return col;
}
vec3 envBRDFApprox(vec3 F0, float roughness, float NoV) {
  const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
  const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
  vec4 r = roughness * c0 + c1;
  float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
  vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
  return F0 * ab.x + ab.y;
}
float distributionGGX(float NoH, float roughness) {
  float a = roughness * roughness;
  float a2 = a * a;
  float d = NoH * NoH * (a2 - 1.0) + 1.0;
  return a2 / max(PI * d * d, 1e-7);
}
float geometrySchlick(float NoV, float roughness) {
  float r = roughness + 1.0;
  float k = r * r / 8.0;
  return NoV / (NoV * (1.0 - k) + k);
}
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
  return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 aces(vec3 x) {
  return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}
vec3 toSrgb(vec3 c) {
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055,
             step(0.0031308, c));
}

void main() {
  if (uFlatMode == 1) { fragColor = uFlatColor; return; }
  vec4 base = uBaseColor * (uIgnoreVertexColor == 1 ? vec4(1.0) : vColor);
  if (hasTex(0)) base *= texture(uTexBase, xformUv(0));
  if (uAlphaMode == 1 && base.a < uAlphaCutoff) discard;

  vec3 emissive = uEmissive;
  if (hasTex(4)) emissive *= texture(uTexEmissive, xformUv(4)).rgb;

  if (uUnlit == 1) {
    vec3 c = base.rgb + emissive;
    fragColor = vec4(toSrgb(aces(c * uExposure)), base.a);
    return;
  }

  float metallic = uMetallic;
  float roughness = uRoughness;
  if (hasTex(1)) {
    vec3 mr = texture(uTexMR, xformUv(1)).rgb;
    roughness *= mr.g;
    metallic *= mr.b;
  }
  roughness = clamp(roughness, 0.04, 1.0);
  metallic = clamp(metallic, 0.0, 1.0);

  vec3 N = normalize(vNormal);
  if (!gl_FrontFacing) N = -N;
  vec3 V = normalize(uCamPos - vWorldPos);
  if (hasTex(2)) {
    vec3 tn = texture(uTexNormal, xformUv(2)).rgb * 2.0 - 1.0;
    tn.xy *= uNormalScale;
    vec3 T, B;
    if (uHasTangent == 1 && length(vTangent) > 0.01) {
      T = normalize(vTangent - N * dot(N, vTangent));
      B = normalize(cross(N, T)) * (vTangentW < 0.0 ? -1.0 : 1.0);
    } else {
      // derivative cotangent frame
      vec3 dp1 = dFdx(vWorldPos), dp2 = dFdy(vWorldPos);
      vec2 duv1 = dFdx(vUv0), duv2 = dFdy(vUv0);
      vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
      T = dp2perp * duv1.x + dp1perp * duv2.x;
      B = dp2perp * duv1.y + dp1perp * duv2.y;
      float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12);
      T *= invmax; B *= invmax;
    }
    N = normalize(T * tn.x + B * tn.y + N * tn.z);
  }
  float NoV = max(dot(N, V), 0.0);
  vec3 F0 = mix(vec3(0.04) * uSpecularColor * uSpecularFactor, base.rgb, metallic);
  vec3 diffuseColor = base.rgb * (1.0 - metallic);

  float occlusion = 1.0;
  if (hasTex(3)) {
    float occ = texture(uTexOcc, xformUv(3)).r;
    occlusion = mix(1.0, occ, uOcclusionStrength);
  }

  // indirect (environment)
  vec3 R = reflect(-V, N);
  vec3 irradiance = envColor(N, 1.0);
  vec3 indirectDiffuse = diffuseColor * irradiance;
  vec3 indirectSpec = envColor(R, roughness) * envBRDFApprox(F0, roughness, NoV);
  vec3 color = (indirectDiffuse + indirectSpec) * occlusion;

  // direct lights
  for (int i = 0; i < 4; i++) {
    if (i >= uLightCount) break;
    vec3 L; float attenuation = 1.0;
    int type = int(uLightPosType[i].w + 0.5);
    if (type == 0) {
      L = normalize(-uLightDirRange[i].xyz);
    } else {
      vec3 toLight = uLightPosType[i].xyz - vWorldPos;
      float dist = length(toLight);
      L = toLight / max(dist, 1e-6);
      attenuation = 1.0 / max(dist * dist, 1e-6);
      float range = uLightDirRange[i].w;
      if (range > 0.0) {
        float f = clamp(1.0 - pow(dist / range, 4.0), 0.0, 1.0);
        attenuation *= f * f;
      }
      if (type == 2) {
        float cosAngle = dot(-L, normalize(uLightDirRange[i].xyz));
        float spot = smoothstep(uLightCone[i].y, uLightCone[i].x, cosAngle);
        attenuation *= spot;
      }
    }
    float NoL = max(dot(N, L), 0.0);
    if (NoL <= 0.0) continue;
    vec3 H = normalize(V + L);
    float NoH = max(dot(N, H), 0.0);
    float VoH = max(dot(V, H), 0.0);
    float D = distributionGGX(NoH, roughness);
    float G = geometrySchlick(NoV, roughness) * geometrySchlick(NoL, roughness);
    vec3 F = fresnelSchlick(VoH, F0);
    vec3 spec = D * G * F / max(4.0 * NoV * NoL, 1e-6);
    vec3 kd = (1.0 - F) * (1.0 - metallic);
    color += (kd * diffuseColor / PI + spec) * uLightColor[i].rgb * NoL * attenuation;
  }

  color += emissive;
  fragColor = vec4(toSrgb(aces(color * uExposure)), base.a);
}
)GLSL";

static const char* kBgVert = R"GLSL(
#version 330 core
layout(location=0) in vec2 aPos;
out vec2 vUv;
void main() { vUv = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.999, 1.0); }
)GLSL";
static const char* kBgFrag = R"GLSL(
#version 330 core
in vec2 vUv;
out vec4 fragColor;
uniform int uMode;  // 0 dark, 1 light, 2 black, 3 checker
uniform vec2 uResolution;
void main() {
  vec3 c;
  if (uMode == 1) c = mix(vec3(0.82,0.84,0.87), vec3(0.96,0.97,0.98), vUv.y);
  else if (uMode == 2) c = vec3(0.0);
  else if (uMode == 3) {
    vec2 g = floor(vUv * uResolution / 16.0);
    c = mod(g.x + g.y, 2.0) < 1.0 ? vec3(0.75) : vec3(0.55);
  } else c = mix(vec3(0.10,0.11,0.13), vec3(0.20,0.22,0.26), vUv.y);
  fragColor = vec4(c, 1.0);
}
)GLSL";

static const char* kGridVert = R"GLSL(
#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uMVP;
out vec2 vXZ;
void main() {
  vXZ = aPos.xz;
  gl_Position = uMVP * vec4(aPos, 1.0);
}
)GLSL";
// Radial fade is evaluated per fragment. Evaluating it per vertex gave
// fade 0 at both ends of every line (each endpoint lies on the grid's outer
// edge, distance >= uRadius), so the whole grid was invisible.
static const char* kGridFrag = R"GLSL(
#version 330 core
in vec2 vXZ;
out vec4 fragColor;
uniform vec3 uColor;
uniform vec3 uCenter;
uniform float uRadius;
void main() {
  float d = length(vXZ - uCenter.xz) / max(uRadius, 1e-6);
  float fade = clamp(1.0 - d, 0.0, 1.0);
  if (fade <= 0.0) discard;
  fragColor = vec4(uColor, fade * 0.55);
}
)GLSL";


static const char* kOverlayVert = R"GLSL(
#version 330 core
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUv;
layout(location=2) in vec4 aColor;
out vec2 vUv;
out vec4 vColor;
void main() { vUv = aUv; vColor = aColor; gl_Position = vec4(aPos, 0.0, 1.0); }
)GLSL";
static const char* kOverlayFrag = R"GLSL(
#version 330 core
in vec2 vUv;
in vec4 vColor;
out vec4 fragColor;
uniform sampler2D uTex;
uniform int uUseTex;
void main() {
  float a = uUseTex == 1 ? texture(uTex, vUv).a : 1.0;
  fragColor = vec4(vColor.rgb, vColor.a * a);
}
)GLSL";

static const char* kLineVert = R"GLSL(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aColor;
uniform mat4 uMVP;
uniform float uPointSize;
out vec4 vColor;
void main() {
  vColor = aColor;
  gl_PointSize = uPointSize;
  gl_Position = uMVP * vec4(aPos, 1.0);
}
)GLSL";
static const char* kLineFrag = R"GLSL(
#version 330 core
in vec4 vColor;
out vec4 fragColor;
uniform int uRoundPoints;
void main() {
  if (uRoundPoints == 1) {
    vec2 d = gl_PointCoord - 0.5;
    if (dot(d, d) > 0.25) discard;
  }
  fragColor = vColor;
}
)GLSL";

// ---------------- app state ----------------
struct GpuPrimitive {
  GLuint vao = 0, vbo = 0, ebo = 0;
  GLsizei count = 0;
  GLenum mode = GL_TRIANGLES;
  bool indexed = false;
};
struct DrawItem {
  int node = -1;
  int mesh = -1;
  int prim = -1;
  int skin = -1;
  int alphaMode = 0;
};
struct GpuSkin {
  GLuint buffer = 0;
  GLuint texture = 0;
  size_t jointCount = 0;
};

struct App {
  HWND hwnd = nullptr;
  HWND status = nullptr;
  HWND emptyLabel = nullptr;
  HWND toolbarPanel = nullptr;
  HWND tbPlay = nullptr, tbMaterial = nullptr, tbSolid = nullptr;
  HWND tbWire = nullptr, tbGrid = nullptr, tbBones = nullptr;
  HWND tbAnimCombo = nullptr, tbInPlace = nullptr;
  HWND tbZoomOut = nullptr, tbReset = nullptr;
  HWND tbZoomIn = nullptr;
  HWND tooltip = nullptr;
  HBRUSH toolbarBrush = nullptr;
  int toolbarHeight = 48;
  HWND hoverButton = nullptr;
  int toolbarContentX = 0;
  int toolbarContentWidth = 0;
  HFONT tbFont = nullptr;
  HFONT tbIconFont = nullptr;
  HDC hdc = nullptr;
  HGLRC glrc = nullptr;
  int width = 1100, height = 750;
  int statusHeight = 24;

  Model model;
  bool hasModel = false;
  std::wstring currentPath;
  std::vector<std::vector<GpuPrimitive>> gpuMeshes;
  std::map<std::pair<int, bool>, GLuint> gpuTextures;  // (image, srgb)
  GLuint whiteTexture = 0;
  GLuint dummyJointTexture = 0;
  GLuint dummyJointBuffer = 0;
  std::vector<GpuSkin> gpuSkins;
  std::vector<DrawItem> drawItems;
  GLuint gridVao = 0, gridVbo = 0;
  GLsizei gridCount = 0;

  GLuint meshProgram = 0, bgProgram = 0, gridProgram = 0;
  GLuint overlayProgram = 0, lineProgram = 0;
  GLuint fontTexture = 0;
  float glyphAdvance[128] = {};
  GLuint overlayVao = 0, overlayVbo = 0;
  GLuint lineVao = 0, lineVbo = 0;
  std::map<std::string, GLint> uniforms;  // "prog:name"

  // camera
  Vec3 target{0, 0, 0};
  float yaw = 0.6f, pitch = 0.35f, distance = 5.0f;
  float modelRadius = 1.0f;
  Vec3 modelCenter{0, 0, 0};
  float groundY = 0;

  // view options
  bool showGrid = true;
  bool wireframe = false;   // wireframe overlay on top of the surface
  int displayMode = 0;      // 0 material, 1 solid clay
  bool showBones = false;
  std::vector<int> nodeParents;
  std::string infoTopology = "Triangle";
  int bgMode = 0;
  float exposure = 1.0f;

  // animation
  int animIndex = -1;
  bool playing = false;
  bool inPlace = true;  // strip root motion (walk/run stay centred)
  double animTime = 0;
  LARGE_INTEGER lastTick{};

  bool dirty = true;
  bool loading = false;
  std::atomic<int> loadGeneration{0};

  // mouse
  bool dragging = false;
  int dragButton = 0;  // 0 left rotate, 1 right/middle pan
  POINT lastMouse{};

  double lastStatusUpdate = 0;
};
static App g;

static GLint Uniform(GLuint prog, const char* name) {
  std::string key = std::to_string(prog) + ":" + name;
  auto it = g.uniforms.find(key);
  if (it != g.uniforms.end()) return it->second;
  GLint loc = glGetUniformLocation_(prog, name);
  g.uniforms[key] = loc;
  return loc;
}

static std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) return L"";
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
static std::string WideToUtf8(const std::wstring& w) {
  if (w.empty()) return "";
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0,
                              nullptr, nullptr);
  std::string s(n, 0);
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n,
                      nullptr, nullptr);
  return s;
}
static std::wstring BaseName(const std::wstring& path) {
  size_t p = path.find_last_of(L"\\/");
  return p == std::wstring::npos ? path : path.substr(p + 1);
}

static double NowSeconds() {
  LARGE_INTEGER freq, now;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&now);
  return (double)now.QuadPart / (double)freq.QuadPart;
}
static size_t WorkingSetMB() {
  PROCESS_MEMORY_COUNTERS pmc{};
  if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
    return pmc.WorkingSetSize / (1024 * 1024);
  return 0;
}

static void SetStatus(const std::wstring& text) {
  if (g.status) SendMessageW(g.status, SB_SETTEXTW, 0, (LPARAM)text.c_str());
}
static void UpdateStatus() {
  if (!g.hasModel) {
    SetStatus(L"Drop a .glb / .gltf file here, or press Ctrl+O to open");
    return;
  }
  wchar_t buf[512];
  std::wstring animPart;
  if (g.animIndex >= 0 && g.animIndex < (int)g.model.animations.size()) {
    const Animation& a = g.model.animations[g.animIndex];
    wchar_t ab[256];
    double t = a.duration > 0 ? std::fmod(g.animTime, (double)a.duration) : 0;
    swprintf(ab, 256, L"  |  anim %d/%zu %s %.1f/%.1fs %s", g.animIndex + 1,
             g.model.animations.size(),
             Utf8ToWide(a.name.empty() ? "(unnamed)" : a.name).c_str(), t,
             (double)a.duration, g.playing ? L"▶" : L"⏸");
    animPart = ab;
  }
  std::wstring base = BaseName(g.currentPath);
  if (base.size() > 36) base = base.substr(0, 35) + L"…";
  swprintf(buf, 512, L"%s  |  %zu tris  |  %zu verts  |  RAM %zu MB%s",
           base.c_str(), g.model.totalTriangles,
           g.model.totalVertices, WorkingSetMB(), animPart.c_str());
  SetStatus(buf);
}
static void UpdateTitle() {
  std::wstring title = g.hasModel
                           ? BaseName(g.currentPath) + L" — " + kAppName
                           : std::wstring(kAppName) + L" — drop a .glb file";
  SetWindowTextW(g.hwnd, title.c_str());
}


static void SyncToolbar() {
  if (!g.tbPlay) return;
  SetWindowTextW(g.tbPlay, g.playing ? L"❚❚" : L"▶");
  bool hasAnim = !g.model.animations.empty();
  EnableWindow(g.tbPlay, hasAnim);
  EnableWindow(g.tbAnimCombo, hasAnim);
  SendMessageW(g.tbMaterial, BM_SETCHECK,
               g.displayMode == 0 ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(g.tbSolid, BM_SETCHECK,
               g.displayMode == 1 ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(g.tbWire, BM_SETCHECK, g.wireframe ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(g.tbGrid, BM_SETCHECK, g.showGrid ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(g.tbBones, BM_SETCHECK, g.showBones ? BST_CHECKED : BST_UNCHECKED, 0);
  EnableWindow(g.tbBones, !g.model.skins.empty());
  if (g.tbInPlace) EnableWindow(g.tbInPlace, hasAnim);
  if (hasAnim && g.animIndex >= 0 &&
      g.animIndex < (int)g.model.animations.size()) {
    std::wstring name = Utf8ToWide(g.model.animations[g.animIndex].name.empty()
                                       ? "(unnamed)"
                                       : g.model.animations[g.animIndex].name);
    if (name.size() > 18) name = name.substr(0, 17) + L"…";
    SetWindowTextW(g.tbAnimCombo, (name + L"  ▾").c_str());
  } else {
    SetWindowTextW(g.tbAnimCombo, L"No animation");
  }
  // Owner-drawn buttons do not store BM_SETCHECK state; repaint from app state.
  for (HWND b : {g.tbPlay, g.tbMaterial, g.tbSolid, g.tbWire, g.tbGrid,
                 g.tbBones, g.tbAnimCombo, g.tbInPlace, g.tbZoomOut, g.tbReset,
                 g.tbZoomIn})
    if (b) InvalidateRect(b, nullptr, FALSE);
}

// ---------------- GPU resource management ----------------
static GLuint CompileProgram(const char* vertSrc, const char* fragSrc,
                             std::string& err) {
  auto compile = [&](GLenum type, const char* src) -> GLuint {
    GLuint sh = glCreateShader_(type);
    glShaderSource_(sh, 1, &src, nullptr);
    glCompileShader_(sh);
    GLint ok = 0;
    glGetShaderiv_(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[2048] = {};
      glGetShaderInfoLog_(sh, sizeof(log), nullptr, log);
      err = log;
      glDeleteShader_(sh);
      return 0;
    }
    return sh;
  };
  GLuint vs = compile(GL_VERTEX_SHADER, vertSrc);
  if (!vs) return 0;
  GLuint fs = compile(GL_FRAGMENT_SHADER, fragSrc);
  if (!fs) { glDeleteShader_(vs); return 0; }
  GLuint prog = glCreateProgram_();
  glAttachShader_(prog, vs);
  glAttachShader_(prog, fs);
  glLinkProgram_(prog);
  glDeleteShader_(vs);
  glDeleteShader_(fs);
  GLint ok = 0;
  glGetProgramiv_(prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048] = {};
    glGetProgramInfoLog_(prog, sizeof(log), nullptr, log);
    err = log;
    glDeleteProgram_(prog);
    return 0;
  }
  return prog;
}

static void FreeGpuModel() {
  for (auto& mesh : g.gpuMeshes)
    for (auto& p : mesh) {
      if (p.vao) glDeleteVertexArrays_(1, &p.vao);
      if (p.vbo) glDeleteBuffers_(1, &p.vbo);
      if (p.ebo) glDeleteBuffers_(1, &p.ebo);
    }
  g.gpuMeshes.clear();
  for (auto& kv : g.gpuTextures)
    if (kv.second) glDeleteTextures(1, &kv.second);
  g.gpuTextures.clear();
  for (auto& s : g.gpuSkins) {
    if (s.texture) glDeleteTextures(1, &s.texture);
    if (s.buffer) glDeleteBuffers_(1, &s.buffer);
  }
  g.gpuSkins.clear();
  g.drawItems.clear();
}

static GLuint UploadTexture(int imageIndex, bool srgb, const Texture& texDef) {
  auto key = std::make_pair(imageIndex, srgb);
  auto it = g.gpuTextures.find(key);
  if (it != g.gpuTextures.end()) return it->second;
  GLuint tex = 0;
  if (imageIndex >= 0 && imageIndex < (int)g.model.images.size()) {
    const Image& im = g.model.images[imageIndex];
    if (!im.pixels.empty() && im.width > 0 && im.height > 0) {
      glGenTextures(1, &tex);
      glBindTexture(GL_TEXTURE_2D, tex);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, texDef.wrapS);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, texDef.wrapT);
      int minF = texDef.minFilter >= 0 ? texDef.minFilter : GL_LINEAR_MIPMAP_LINEAR;
      int magF = texDef.magFilter >= 0 ? texDef.magFilter : GL_LINEAR;
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magF);
      GLfloat maxAniso = 0;
      glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
      if (maxAniso > 1)
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                        std::min(maxAniso, 8.0f));
      GLenum srcFmt = im.components == 1 ? GL_RED
                      : im.components == 2 ? GL_RG
                      : im.components == 3 ? GL_RGB : GL_RGBA;
      GLenum internal = srgb ? (im.components == 4 ? GL_SRGB8_ALPHA8 : GL_SRGB8)
                             : (im.components == 1 ? GL_R8
                                : im.components == 2 ? GL_RG8
                                : im.components == 3 ? GL_RGB8 : GL_RGBA8);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexImage2D(GL_TEXTURE_2D, 0, internal, im.width, im.height, 0, srcFmt,
                   GL_UNSIGNED_BYTE, im.pixels.data());
      if (minF == GL_LINEAR_MIPMAP_LINEAR || minF == GL_NEAREST_MIPMAP_LINEAR ||
          minF == GL_LINEAR_MIPMAP_NEAREST || minF == GL_NEAREST_MIPMAP_NEAREST)
        glGenerateMipmap_(GL_TEXTURE_2D);
      glBindTexture(GL_TEXTURE_2D, 0);
    }
  }
  g.gpuTextures[key] = tex;
  return tex;
}

static void BuildGrid() {
  if (g.gridVao) { glDeleteVertexArrays_(1, &g.gridVao); g.gridVao = 0; }
  if (g.gridVbo) { glDeleteBuffers_(1, &g.gridVbo); g.gridVbo = 0; }
  float r = std::max(g.modelRadius, 0.001f);
  float extent = r * 2.5f;
  int divisions = 20;
  float step = extent * 2 / divisions;
  std::vector<float> verts;
  for (int i = 0; i <= divisions; i++) {
    float p = -extent + i * step;
    float cx = g.modelCenter.x, cz = g.modelCenter.z;
    verts.insert(verts.end(), {cx + p, g.groundY, cz - extent,
                               cx + p, g.groundY, cz + extent,
                               cx - extent, g.groundY, cz + p,
                               cx + extent, g.groundY, cz + p});
  }
  glGenVertexArrays_(1, &g.gridVao);
  glGenBuffers_(1, &g.gridVbo);
  glBindVertexArray_(g.gridVao);
  glBindBuffer_(GL_ARRAY_BUFFER, g.gridVbo);
  glBufferData_(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(),
                GL_STATIC_DRAW);
  glVertexAttribPointer_(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
  glEnableVertexAttribArray_(0);
  glBindVertexArray_(0);
  g.gridCount = (GLsizei)(verts.size() / 3);
}

static void FrameModel() {
  if (g.model.hasBbox) {
    g.modelCenter = (g.model.bboxMin + g.model.bboxMax) * 0.5f;
    Vec3 half = (g.model.bboxMax - g.model.bboxMin) * 0.5f;
    g.modelRadius = std::max(Length(half), 0.001f);
    g.groundY = g.model.bboxMin.y;
  } else {
    g.modelCenter = {0, 0, 0};
    g.modelRadius = 1;
    g.groundY = 0;
  }
  g.target = g.modelCenter;
  g.yaw = 0.6f;
  g.pitch = 0.35f;
  float fov = 0.7853981f;  // 45 deg
  float aspect = (float)g.width / (float)std::max(1, g.height - g.statusHeight - g.toolbarHeight);
  float fitH = g.modelRadius / std::tan(fov * 0.5f);
  float fitW = g.modelRadius / (std::tan(fov * 0.5f) * std::max(aspect, 0.1f));
  g.distance = std::max(fitH, fitW) * 0.92f;
  g.dirty = true;
}

// Upload CPU model to GPU, then release CPU vertex/image copies.
static void UploadModel() {
  FreeGpuModel();
  g.gpuMeshes.resize(g.model.meshes.size());
  for (size_t mi = 0; mi < g.model.meshes.size(); mi++) {
    auto& mesh = g.model.meshes[mi];
    g.gpuMeshes[mi].resize(mesh.primitives.size());
    for (size_t pi = 0; pi < mesh.primitives.size(); pi++) {
      Primitive& prim = mesh.primitives[pi];
      GpuPrimitive& gp = g.gpuMeshes[mi][pi];
      glGenVertexArrays_(1, &gp.vao);
      glGenBuffers_(1, &gp.vbo);
      glBindVertexArray_(gp.vao);
      glBindBuffer_(GL_ARRAY_BUFFER, gp.vbo);
      glBufferData_(GL_ARRAY_BUFFER,
                    (GLsizeiptr)(prim.vertices.size() * sizeof(Vertex)),
                    prim.vertices.data(), GL_STATIC_DRAW);
      auto attrib = [&](GLuint loc, GLint size, GLenum type, GLboolean norm,
                        size_t offset) {
        glVertexAttribPointer_(loc, size, type, norm, sizeof(Vertex),
                               (const void*)offset);
        glEnableVertexAttribArray_(loc);
      };
      attrib(0, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, pos));
      attrib(1, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, normal));
      attrib(2, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, uv0));
      attrib(3, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, uv1));
      attrib(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Vertex, color));
      attrib(5, 4, GL_BYTE, GL_TRUE, offsetof(Vertex, tangent));
      attrib(6, 4, GL_UNSIGNED_BYTE, GL_FALSE, offsetof(Vertex, joints));
      attrib(7, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Vertex, weights));
      if (!prim.indices.empty()) {
        glGenBuffers_(1, &gp.ebo);
        glBindBuffer_(GL_ELEMENT_ARRAY_BUFFER, gp.ebo);
        glBufferData_(GL_ELEMENT_ARRAY_BUFFER,
                      (GLsizeiptr)(prim.indices.size() * sizeof(uint32_t)),
                      prim.indices.data(), GL_STATIC_DRAW);
        gp.count = (GLsizei)prim.indices.size();
        gp.indexed = true;
      } else {
        gp.count = (GLsizei)prim.vertices.size();
      }
      gp.mode = (GLenum)prim.mode;
      glBindVertexArray_(0);
      // free CPU copy
      std::vector<Vertex>().swap(prim.vertices);
      std::vector<uint32_t>().swap(prim.indices);
    }
  }
  // textures: upload both sRGB and linear variants that materials reference
  for (const Material& mat : g.model.materials) {
    struct Ref { const TexRef* ref; bool srgb; };
    Ref refs[] = {{&mat.baseColorTex, true},
                  {&mat.metallicRoughnessTex, false},
                  {&mat.normalTex, false},
                  {&mat.occlusionTex, false},
                  {&mat.emissiveTex, true}};
    for (auto& r : refs) {
      if (r.ref->texture >= 0 &&
          r.ref->texture < (int)g.model.textures.size()) {
        const Texture& td = g.model.textures[r.ref->texture];
        UploadTexture(td.image, r.srgb, td);
      }
    }
  }
  for (auto& im : g.model.images) std::vector<uint8_t>().swap(im.pixels);

  // skins: joint matrix buffer textures
  g.gpuSkins.resize(g.model.skins.size());
  for (size_t i = 0; i < g.model.skins.size(); i++) {
    GpuSkin& gs = g.gpuSkins[i];
    gs.jointCount = g.model.skins[i].joints.size();
    glGenBuffers_(1, &gs.buffer);
    glBindBuffer_(GL_TEXTURE_BUFFER, gs.buffer);
    glBufferData_(GL_TEXTURE_BUFFER,
                  (GLsizeiptr)(std::max<size_t>(gs.jointCount, 1) * sizeof(Mat4)),
                  nullptr, GL_DYNAMIC_DRAW);
    glGenTextures(1, &gs.texture);
    glBindTexture(GL_TEXTURE_BUFFER, gs.texture);
    glTexBuffer_(GL_TEXTURE_BUFFER, GL_RGBA32F, gs.buffer);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glBindBuffer_(GL_TEXTURE_BUFFER, 0);
  }

  // draw items
  g.drawItems.clear();
  for (size_t ni = 0; ni < g.model.nodes.size(); ni++) {
    const Node& n = g.model.nodes[ni];
    if (n.mesh < 0 || n.mesh >= (int)g.model.meshes.size()) continue;
    for (size_t pi = 0; pi < g.model.meshes[n.mesh].primitives.size(); pi++) {
      DrawItem item;
      item.node = (int)ni;
      item.mesh = n.mesh;
      item.prim = (int)pi;
      item.skin = n.skin;
      int matIdx = g.model.meshes[n.mesh].primitives[pi].material;
      if (matIdx >= 0 && matIdx < (int)g.model.materials.size())
        item.alphaMode = g.model.materials[matIdx].alphaMode;
      g.drawItems.push_back(item);
    }
  }
}


static Vec3 CameraEye();
// ---------------- overlay (info panel, axis gizmo, skeleton) ----------------
static int ViewHeight() {
  return std::max(1, g.height - g.statusHeight - g.toolbarHeight);
}
static std::string FormatCount(size_t n) {
  std::string s = std::to_string(n), out;
  int c = 0;
  for (int i = (int)s.size() - 1; i >= 0; i--) {
    out = s[i] + out;
    if (++c % 3 == 0 && i > 0) out = "," + out;
  }
  return out;
}

struct OverlayVertex { float x, y, u, v, r, g, b, a; };
static void OvPush(std::vector<OverlayVertex>& verts, float px, float py,
                   float u, float v, float r, float gg, float b, float a) {
  float ndcX = px / std::max(1, g.width) * 2.0f - 1.0f;
  float ndcY = 1.0f - py / ViewHeight() * 2.0f;
  verts.push_back({ndcX, ndcY, u, v, r, gg, b, a});
}
static void OvRect(std::vector<OverlayVertex>& verts, float x, float y, float w,
                   float h, float r, float gg, float b, float a) {
  OvPush(verts, x, y, 0, 0, r, gg, b, a);
  OvPush(verts, x + w, y, 0, 0, r, gg, b, a);
  OvPush(verts, x, y + h, 0, 0, r, gg, b, a);
  OvPush(verts, x + w, y, 0, 0, r, gg, b, a);
  OvPush(verts, x + w, y + h, 0, 0, r, gg, b, a);
  OvPush(verts, x, y + h, 0, 0, r, gg, b, a);
}
static void OvCircle(std::vector<OverlayVertex>& verts, float cx, float cy,
                     float radius, float r, float gg, float b, float a) {
  const int kSeg = 24;
  for (int i = 0; i < kSeg; i++) {
    float a0 = i * 6.2831853f / kSeg, a1 = (i + 1) * 6.2831853f / kSeg;
    OvPush(verts, cx, cy, 0, 0, r, gg, b, a);
    OvPush(verts, cx + std::cos(a0) * radius, cy + std::sin(a0) * radius, 0, 0, r, gg, b, a);
    OvPush(verts, cx + std::cos(a1) * radius, cy + std::sin(a1) * radius, 0, 0, r, gg, b, a);
  }
}
static void OvLine(std::vector<OverlayVertex>& verts, float x0, float y0,
                   float x1, float y1, float width, float r, float gg, float b,
                   float a) {
  float dx = x1 - x0, dy = y1 - y0;
  float len = std::sqrt(dx * dx + dy * dy);
  if (len < 0.001f) return;
  float nx = -dy / len * width * 0.5f, ny = dx / len * width * 0.5f;
  OvPush(verts, x0 + nx, y0 + ny, 0, 0, r, gg, b, a);
  OvPush(verts, x1 + nx, y1 + ny, 0, 0, r, gg, b, a);
  OvPush(verts, x0 - nx, y0 - ny, 0, 0, r, gg, b, a);
  OvPush(verts, x1 + nx, y1 + ny, 0, 0, r, gg, b, a);
  OvPush(verts, x1 - nx, y1 - ny, 0, 0, r, gg, b, a);
  OvPush(verts, x0 - nx, y0 - ny, 0, 0, r, gg, b, a);
}
// Font atlas: 16x6 cells of 32x40, glyphs for ASCII 32..126 drawn at 30px.
static float OvTextWidth(const std::string& text, float size) {
  float scale = size / 30.0f, w = 0;
  for (char ch : text) {
    unsigned char c = (unsigned char)ch;
    w += (c >= 32 && c < 127 ? g.glyphAdvance[c] : 15.0f) * scale;
  }
  return w;
}
static void OvText(std::vector<OverlayVertex>& verts, const std::string& text,
                   float x, float y, float size, float r, float gg, float b,
                   float a) {
  float scale = size / 30.0f;
  float cellW = 32 * scale, cellH = 40 * scale;
  for (char ch : text) {
    unsigned char c = (unsigned char)ch;
    if (c < 32 || c >= 127) { x += 15 * scale; continue; }
    int idx = c - 32;
    int col = idx % 16, row = idx / 16;
    float u0 = col * 32.0f / 512.0f, u1 = (col + 1) * 32.0f / 512.0f;
    // Atlas was uploaded from a top-down DIB: first memory row = t 0.
    float v1 = row * 40.0f / 240.0f;          // cell top
    float v0 = (row + 1) * 40.0f / 240.0f;    // cell bottom
    OvPush(verts, x, y, u0, v1, r, gg, b, a);
    OvPush(verts, x + cellW, y, u1, v1, r, gg, b, a);
    OvPush(verts, x, y + cellH, u0, v0, r, gg, b, a);
    OvPush(verts, x + cellW, y, u1, v1, r, gg, b, a);
    OvPush(verts, x + cellW, y + cellH, u1, v0, r, gg, b, a);
    OvPush(verts, x, y + cellH, u0, v0, r, gg, b, a);
    x += g.glyphAdvance[c] * scale;
  }
}
static void DrawOverlayBatch(const std::vector<OverlayVertex>& verts,
                             bool useTex) {
  if (verts.empty() || !g.overlayProgram) return;
  glUseProgram_(g.overlayProgram);
  glUniform1i_(Uniform(g.overlayProgram, "uUseTex"), useTex ? 1 : 0);
  if (useTex) {
    glActiveTexture_(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g.fontTexture);
    glUniform1i_(Uniform(g.overlayProgram, "uTex"), 0);
  }
  glBindVertexArray_(g.overlayVao);
  glBindBuffer_(GL_ARRAY_BUFFER, g.overlayVbo);
  glBufferData_(GL_ARRAY_BUFFER,
                (GLsizeiptr)(verts.size() * sizeof(OverlayVertex)),
                verts.data(), GL_DYNAMIC_DRAW);
  glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts.size());
  glBindVertexArray_(0);
}

static void DrawInfoAndGizmo() {
  if (!g.overlayProgram || g.width < 360) return;
  glDisable(GL_CULL_FACE);
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);

  std::vector<OverlayVertex> shapes, texts;
  float panelX = g.width - 324.0f, panelY = 10.0f;
  bool lightBg = (g.bgMode == 1 || g.bgMode == 3);
  if (g.hasModel) {
    OvRect(shapes, panelX, panelY, 314, 92, 0.05f, 0.06f, 0.08f,
           lightBg ? 0.55f : 0.45f);
    float labelR = lightBg ? 0.85f : 0.62f, labelG = lightBg ? 0.88f : 0.66f,
          labelB = lightBg ? 0.92f : 0.72f;
    struct Row { const char* label; std::string value; };
    Row rows[] = {{"Topology", g.infoTopology},
                  {"Faces", FormatCount(g.model.totalTriangles)},
                  {"Vertices", FormatCount(g.model.totalVertices)}};
    for (int i = 0; i < 3; i++) {
      float y = panelY + 8 + i * 27.0f;
      OvText(texts, rows[i].label, panelX + 16, y, 16, labelR, labelG, labelB, 1);
      float vw = OvTextWidth(rows[i].value, 16);
      OvText(texts, rows[i].value, panelX + 208 - vw, y, 16, 1, 1, 1, 1);
    }
  }
  // Axis gizmo
  Vec3 eye = CameraEye();
  Vec3 fwd = Normalize(g.target - eye);
  Vec3 right = Normalize(Cross(fwd, Vec3{0, 1, 0}));
  Vec3 camUp = Cross(right, fwd);
  float cx = g.width - 56.0f, cy = 56.0f, radius = 34.0f;
  struct Axis { Vec3 dir; float r, gg, b; const char* letter; float depth; };
  Axis axes[] = {{{1, 0, 0}, 0.90f, 0.28f, 0.30f, "X", 0},
                 {{0, 1, 0}, 0.30f, 0.75f, 0.35f, "Y", 0},
                 {{0, 0, 1}, 0.25f, 0.45f, 0.95f, "Z", 0}};
  for (auto& ax : axes) ax.depth = Dot(ax.dir, fwd) * -1.0f;
  std::sort(std::begin(axes), std::end(axes),
            [](const Axis& a, const Axis& b) { return a.depth < b.depth; });
  for (auto& ax : axes) {
    float sx = Dot(ax.dir, right), sy = Dot(ax.dir, camUp);
    float ex = cx + sx * radius, ey = cy - sy * radius;
    // negative stub
    OvCircle(shapes, cx - sx * radius * 0.82f, cy + sy * radius * 0.82f, 4.5f,
             ax.r, ax.gg, ax.b, 0.35f);
    OvLine(shapes, cx, cy, ex, ey, 3.0f, ax.r, ax.gg, ax.b, 0.95f);
    OvCircle(shapes, ex, ey, 11.0f, ax.r, ax.gg, ax.b, 1.0f);
    float tw = OvTextWidth(ax.letter, 15);
    OvText(texts, ax.letter, ex - tw * 0.5f, ey - 10.0f, 15, 1, 1, 1, 1);
  }
  DrawOverlayBatch(shapes, false);
  DrawOverlayBatch(texts, true);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
}

struct LineVertex { float x, y, z, r, g, b, a; };
static void DrawBones(const std::vector<Mat4>& world, const Mat4& vp) {
  if (!g.showBones || g.model.skins.empty() || !g.lineProgram) return;
  std::vector<LineVertex> lines, points;
  for (const Skin& skin : g.model.skins) {
    std::vector<bool> isJoint(g.model.nodes.size(), false);
    for (int j : skin.joints)
      if (j >= 0 && j < (int)isJoint.size()) isJoint[j] = true;
    for (int j : skin.joints) {
      if (j < 0 || j >= (int)world.size()) continue;
      Vec3 p = TransformPoint(world[j], Vec3{0, 0, 0});
      points.push_back({p.x, p.y, p.z, 1.0f, 0.62f, 0.15f, 1.0f});
      int parent = (j < (int)g.nodeParents.size()) ? g.nodeParents[j] : -1;
      if (parent >= 0 && parent < (int)world.size() && isJoint[parent]) {
        Vec3 pp = TransformPoint(world[parent], Vec3{0, 0, 0});
        lines.push_back({pp.x, pp.y, pp.z, 1.0f, 0.85f, 0.30f, 0.95f});
        lines.push_back({p.x, p.y, p.z, 1.0f, 0.85f, 0.30f, 0.95f});
      }
    }
  }
  if (lines.empty() && points.empty()) return;
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  glUseProgram_(g.lineProgram);
  glUniformMatrix4fv_(Uniform(g.lineProgram, "uMVP"), 1, GL_FALSE, vp.m);
  glBindVertexArray_(g.lineVao);
  glBindBuffer_(GL_ARRAY_BUFFER, g.lineVbo);
  glUniform1i_(Uniform(g.lineProgram, "uRoundPoints"), 0);
  glUniform1f_(Uniform(g.lineProgram, "uPointSize"), 1.0f);
  if (!lines.empty()) {
    glBufferData_(GL_ARRAY_BUFFER,
                  (GLsizeiptr)(lines.size() * sizeof(LineVertex)),
                  lines.data(), GL_DYNAMIC_DRAW);
    glLineWidth(2.0f);
    glDrawArrays(GL_LINES, 0, (GLsizei)lines.size());
    glLineWidth(1.0f);
  }
  if (!points.empty()) {
    glBufferData_(GL_ARRAY_BUFFER,
                  (GLsizeiptr)(points.size() * sizeof(LineVertex)),
                  points.data(), GL_DYNAMIC_DRAW);
    glUniform1i_(Uniform(g.lineProgram, "uRoundPoints"), 1);
    glUniform1f_(Uniform(g.lineProgram, "uPointSize"), 9.0f);
    glDrawArrays(GL_POINTS, 0, (GLsizei)points.size());
  }
  glBindVertexArray_(0);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
}

// ---------------- rendering ----------------
static Vec3 CameraEye() {
  float cp = std::cos(g.pitch), sp = std::sin(g.pitch);
  Vec3 dir{std::sin(g.yaw) * cp, sp, std::cos(g.yaw) * cp};
  return g.target + dir * g.distance;
}

static void BindMaterialTexture(GLuint prog, const char* samplerName, int unit,
                                const TexRef& ref, bool srgb, int mapIndex,
                                int& flags) {
  GLuint tex = 0;
  if (ref.texture >= 0 && ref.texture < (int)g.model.textures.size()) {
    int image = g.model.textures[ref.texture].image;
    auto it = g.gpuTextures.find(std::make_pair(image, srgb));
    if (it != g.gpuTextures.end()) tex = it->second;
  }
  glActiveTexture_(GL_TEXTURE0 + unit);
  glBindTexture(GL_TEXTURE_2D, tex ? tex : g.whiteTexture);
  glUniform1i_(Uniform(prog, samplerName), unit);
  if (tex) flags |= (1 << mapIndex);
  char name[64];
  snprintf(name, sizeof(name), "uTexCoordSel[%d]", mapIndex);
  glUniform1i_(Uniform(prog, name), ref.texCoord == 1 ? 1 : 0);
  snprintf(name, sizeof(name), "uTexXform[%d]", mapIndex);
  glUniform4f_(Uniform(prog, name), ref.offset[0], ref.offset[1], ref.scale[0],
               ref.scale[1]);
  snprintf(name, sizeof(name), "uTexRot[%d]", mapIndex);
  glUniform1f_(Uniform(prog, name), ref.rotation);
}

static void Render() {
  int viewH = ViewHeight();
  glViewport(0, g.statusHeight + g.toolbarHeight, g.width, viewH);
  glEnable(GL_MULTISAMPLE);
  glClearColor(0.1f, 0.11f, 0.13f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  // background gradient / checker
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glUseProgram_(g.bgProgram);
  glUniform1i_(Uniform(g.bgProgram, "uMode"), g.bgMode);
  {
    GLint loc = Uniform(g.bgProgram, "uResolution");
    // vec2 uniform via glUniform2f equivalent: use 4f slot trick is wrong, so
    // load glUniform2f lazily.
    static auto glUniform2f_ =
        (void(APIENTRY*)(GLint, GLfloat, GLfloat))wglGetProcAddress("glUniform2f");
    if (glUniform2f_) glUniform2f_(loc, (float)g.width, (float)viewH);
  }
  {
    static GLuint bgVao = 0, bgVbo = 0;
    if (!bgVao) {
      float tri[] = {-1, -1, 3, -1, -1, 3};
      glGenVertexArrays_(1, &bgVao);
      glGenBuffers_(1, &bgVbo);
      glBindVertexArray_(bgVao);
      glBindBuffer_(GL_ARRAY_BUFFER, bgVbo);
      glBufferData_(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
      glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
      glEnableVertexAttribArray_(0);
    }
    glBindVertexArray_(bgVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray_(0);
  }
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);

  Vec3 eye = CameraEye();
  float aspect = (float)g.width / (float)viewH;
  float nearZ = std::max(g.distance / 1000.0f, 1e-5f);
  float farZ = g.distance + g.modelRadius * 30.0f + 10.0f;
  Mat4 proj = Mat4::Perspective(0.7853981f, aspect, nearZ, farZ);
  Mat4 view = Mat4::LookAt(eye, g.target, Vec3{0, 1, 0});
  Mat4 vp = proj * view;

  // grid
  if (g.showGrid && g.gridVao) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUseProgram_(g.gridProgram);
    glUniformMatrix4fv_(Uniform(g.gridProgram, "uMVP"), 1, GL_FALSE, vp.m);
    glUniform3f_(Uniform(g.gridProgram, "uCenter"), g.modelCenter.x,
                 g.groundY, g.modelCenter.z);
    glUniform1f_(Uniform(g.gridProgram, "uRadius"), g.modelRadius * 2.5f);
    if (g.bgMode == 1 || g.bgMode == 3)
      glUniform3f_(Uniform(g.gridProgram, "uColor"), 0.35f, 0.38f, 0.42f);
    else
      glUniform3f_(Uniform(g.gridProgram, "uColor"), 0.55f, 0.60f, 0.68f);
    glBindVertexArray_(g.gridVao);
    glDrawArrays(GL_LINES, 0, g.gridCount);
    glBindVertexArray_(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }

  if (!g.hasModel) {
    DrawInfoAndGizmo();
    SwapBuffers(g.hdc);
    return;
  }

  // pose
  std::vector<Mat4> world;
  EvaluateWorldMatrices(g.model, g.animIndex, (float)g.animTime, world,
                        g.inPlace);
  for (size_t i = 0; i < g.model.skins.size(); i++) {
    std::vector<Mat4> jointMats;
    ComputeJointMatrices(g.model, g.model.skins[i], world, jointMats);
    if (!jointMats.empty() && g.gpuSkins[i].buffer) {
      glBindBuffer_(GL_TEXTURE_BUFFER, g.gpuSkins[i].buffer);
      glBufferSubData_(GL_TEXTURE_BUFFER, 0,
                       (GLsizeiptr)(jointMats.size() * sizeof(Mat4)),
                       jointMats.data());
      glBindBuffer_(GL_TEXTURE_BUFFER, 0);
    }
  }

  GLuint prog = g.meshProgram;
  glUseProgram_(prog);
  glUniform3f_(Uniform(prog, "uCamPos"), eye.x, eye.y, eye.z);
  glUniform1f_(Uniform(prog, "uExposure"), g.exposure);

  // lights: model punctual lights if present, else a studio key+fill rig
  struct LightUniform {
    float posType[4], color[4], dirRange[4], cone[2];
  };
  std::vector<LightUniform> lights;
  for (size_t ni = 0; ni < g.model.nodes.size() && lights.size() < 4; ni++) {
    const Node& n = g.model.nodes[ni];
    if (n.light < 0 || n.light >= (int)g.model.lights.size()) continue;
    const Light& l = g.model.lights[n.light];
    LightUniform u{};
    Vec3 pos = TransformPoint(world[ni], {0, 0, 0});
    Vec3 dir = Normalize(TransformDir(world[ni], {0, 0, -1}));
    u.posType[0] = pos.x; u.posType[1] = pos.y; u.posType[2] = pos.z;
    u.posType[3] = (float)l.type;
    u.color[0] = l.color.x * l.intensity;
    u.color[1] = l.color.y * l.intensity;
    u.color[2] = l.color.z * l.intensity;
    u.color[3] = 1;
    u.dirRange[0] = dir.x; u.dirRange[1] = dir.y; u.dirRange[2] = dir.z;
    u.dirRange[3] = l.range;
    u.cone[0] = std::cos(l.innerCone);
    u.cone[1] = std::cos(l.outerCone);
    lights.push_back(u);
  }
  if (lights.empty()) {
    LightUniform key{};
    Vec3 kd = Normalize(Vec3{-0.5f, -0.8f, -0.6f});
    key.posType[3] = 0;
    key.color[0] = 2.6f; key.color[1] = 2.5f; key.color[2] = 2.35f; key.color[3] = 1;
    key.dirRange[0] = kd.x; key.dirRange[1] = kd.y; key.dirRange[2] = kd.z;
    lights.push_back(key);
    LightUniform fill{};
    Vec3 fd = Normalize(Vec3{0.7f, -0.25f, 0.5f});
    fill.posType[3] = 0;
    fill.color[0] = 0.55f; fill.color[1] = 0.60f; fill.color[2] = 0.70f; fill.color[3] = 1;
    fill.dirRange[0] = fd.x; fill.dirRange[1] = fd.y; fill.dirRange[2] = fd.z;
    lights.push_back(fill);
  }
  glUniform1i_(Uniform(prog, "uLightCount"), (GLint)lights.size());
  for (size_t i = 0; i < lights.size(); i++) {
    char name[64];
    snprintf(name, sizeof(name), "uLightPosType[%zu]", i);
    glUniform4f_(Uniform(prog, name), lights[i].posType[0], lights[i].posType[1],
                 lights[i].posType[2], lights[i].posType[3]);
    snprintf(name, sizeof(name), "uLightColor[%zu]", i);
    glUniform4f_(Uniform(prog, name), lights[i].color[0], lights[i].color[1],
                 lights[i].color[2], lights[i].color[3]);
    snprintf(name, sizeof(name), "uLightDirRange[%zu]", i);
    glUniform4f_(Uniform(prog, name), lights[i].dirRange[0],
                 lights[i].dirRange[1], lights[i].dirRange[2],
                 lights[i].dirRange[3]);
    snprintf(name, sizeof(name), "uLightCone[%zu]", i);
    static auto glUniform2f_ =
        (void(APIENTRY*)(GLint, GLfloat, GLfloat))wglGetProcAddress("glUniform2f");
    if (glUniform2f_)
      glUniform2f_(Uniform(prog, name), lights[i].cone[0], lights[i].cone[1]);
  }

  // draw order: opaque + mask first, blend last (far to near)
  std::vector<const DrawItem*> order;
  order.reserve(g.drawItems.size());
  for (const auto& item : g.drawItems)
    if (item.alphaMode != 2) order.push_back(&item);
  std::vector<const DrawItem*> blended;
  for (const auto& item : g.drawItems)
    if (item.alphaMode == 2) blended.push_back(&item);
  std::sort(blended.begin(), blended.end(),
            [&](const DrawItem* a, const DrawItem* b) {
              Vec3 pa = TransformPoint(world[a->node], {0, 0, 0});
              Vec3 pb = TransformPoint(world[b->node], {0, 0, 0});
              return Length(pa - eye) > Length(pb - eye);
            });
  order.insert(order.end(), blended.begin(), blended.end());

  static const Material kDefaultMaterial;
  int passCount = g.wireframe ? 2 : 1;
  for (int pass = 0; pass < passCount; pass++) {
  bool wirePass = pass == 1;
  glUniform1i_(Uniform(prog, "uFlatMode"), wirePass ? 1 : 0);
  if (wirePass) {
    bool lightBg = (g.bgMode == 1 || g.bgMode == 3);
    glUniform4f_(Uniform(prog, "uFlatColor"), lightBg ? 0.08f : 0.75f,
                 lightBg ? 0.09f : 0.82f, lightBg ? 0.12f : 0.92f, 0.38f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_LINE);
    glPolygonOffset(-1.0f, -1.0f);
  }
  for (const DrawItem* itemPtr : order) {
    const DrawItem& item = *itemPtr;
    const Primitive& prim = g.model.meshes[item.mesh].primitives[item.prim];
    const GpuPrimitive& gp = g.gpuMeshes[item.mesh][item.prim];
    const Material& mat =
        (prim.material >= 0 && prim.material < (int)g.model.materials.size())
            ? g.model.materials[prim.material]
            : kDefaultMaterial;
    bool skinned = item.skin >= 0 && item.skin < (int)g.gpuSkins.size() &&
                   prim.hasSkinData;

    Mat4 modelMat = skinned ? Mat4::Identity() : world[item.node];
    Mat4 mvp = vp * modelMat;
    glUniformMatrix4fv_(Uniform(prog, "uMVP"), 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv_(Uniform(prog, "uModel"), 1, GL_FALSE, modelMat.m);
    float nm[9];
    NormalMatrix(modelMat, nm);
    glUniformMatrix3fv_(Uniform(prog, "uNormalMat"), 1, GL_FALSE, nm);
    glUniform1i_(Uniform(prog, "uSkinned"), skinned ? 1 : 0);
    glActiveTexture_(GL_TEXTURE0 + 8);
    glBindTexture(GL_TEXTURE_BUFFER,
                  skinned ? g.gpuSkins[item.skin].texture
                          : g.dummyJointTexture);
    glUniform1i_(Uniform(prog, "uJoints"), 8);

    bool clay = g.displayMode == 1 && !wirePass;
    if (clay) {
      glUniform4f_(Uniform(prog, "uBaseColor"), 0.72f, 0.74f, 0.78f, 1.0f);
      glUniform1f_(Uniform(prog, "uMetallic"), 0.0f);
      glUniform1f_(Uniform(prog, "uRoughness"), 0.62f);
      glUniform3f_(Uniform(prog, "uEmissive"), 0, 0, 0);
      glUniform1i_(Uniform(prog, "uAlphaMode"), 0);
      glUniform1i_(Uniform(prog, "uUnlit"), 0);
      glUniform1i_(Uniform(prog, "uIgnoreVertexColor"), 1);
    } else {
      glUniform4f_(Uniform(prog, "uBaseColor"), mat.baseColor.x, mat.baseColor.y,
                   mat.baseColor.z, mat.baseColor.w);
      glUniform1f_(Uniform(prog, "uMetallic"), mat.metallic);
      glUniform1f_(Uniform(prog, "uRoughness"), mat.roughness);
      glUniform3f_(Uniform(prog, "uEmissive"),
                   mat.emissive.x * mat.emissiveStrength,
                   mat.emissive.y * mat.emissiveStrength,
                   mat.emissive.z * mat.emissiveStrength);
      glUniform1i_(Uniform(prog, "uAlphaMode"), mat.alphaMode);
      glUniform1i_(Uniform(prog, "uUnlit"), mat.unlit ? 1 : 0);
      glUniform1i_(Uniform(prog, "uIgnoreVertexColor"), 0);
    }
    glUniform1f_(Uniform(prog, "uAlphaCutoff"), mat.alphaCutoff);
    glUniform1i_(Uniform(prog, "uHasTangent"), prim.hasTangent ? 1 : 0);
    glUniform1f_(Uniform(prog, "uNormalScale"), mat.normalScale);
    glUniform1f_(Uniform(prog, "uOcclusionStrength"), mat.occlusionStrength);
    glUniform1f_(Uniform(prog, "uSpecularFactor"), mat.specularFactor);
    glUniform3f_(Uniform(prog, "uSpecularColor"), mat.specularColor.x,
                 mat.specularColor.y, mat.specularColor.z);

    int flags = 0;
    BindMaterialTexture(prog, "uTexBase", 0, mat.baseColorTex, true, 0, flags);
    BindMaterialTexture(prog, "uTexMR", 1, mat.metallicRoughnessTex, false, 1, flags);
    BindMaterialTexture(prog, "uTexNormal", 2, mat.normalTex, false, 2, flags);
    BindMaterialTexture(prog, "uTexOcc", 3, mat.occlusionTex, false, 3, flags);
    BindMaterialTexture(prog, "uTexEmissive", 4, mat.emissiveTex, true, 4, flags);
    glUniform1i_(Uniform(prog, "uTexFlags"), clay ? 0 : flags);

    if (mat.doubleSided) glDisable(GL_CULL_FACE);
    else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }
    if (wirePass) {
      // blend/depth state set once for the whole wire pass
    } else if (mat.alphaMode == 2 && !clay) {
      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glDepthMask(GL_FALSE);
    } else {
      glDisable(GL_BLEND);
      glDepthMask(GL_TRUE);
    }
    glPolygonMode(GL_FRONT_AND_BACK, wirePass ? GL_LINE : GL_FILL);

    glBindVertexArray_(gp.vao);
    if (gp.indexed)
      glDrawElements(gp.mode, gp.count, GL_UNSIGNED_INT, nullptr);
    else
      glDrawArrays(gp.mode, 0, gp.count);
    glBindVertexArray_(0);
  }
  if (wirePass) {
    glDisable(GL_POLYGON_OFFSET_LINE);
    glUniform1i_(Uniform(prog, "uFlatMode"), 0);
  }
  }  // passes
  glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);

  DrawBones(world, vp);
  DrawInfoAndGizmo();
  SwapBuffers(g.hdc);
}

// ---------------- loading ----------------
#define WM_APP_LOAD_DONE (WM_APP + 1)
struct LoadJob {
  int generation;
  std::wstring path;
  LoadResult result;
};

static void StartLoad(const std::wstring& path) {
  int gen = ++g.loadGeneration;
  g.loading = true;
  SetStatus(L"Loading " + BaseName(path) + L" …");
  SetCursor(LoadCursorW(nullptr, IDC_WAIT));
  std::thread([gen, path]() {
    LoadJob* job = new LoadJob();
    job->generation = gen;
    job->path = path;
    LoadOptions opts;
    opts.decodeImages = true;
    job->result = LoadModel(WideToUtf8(path), opts);
    // file size for info
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d))
      job->result.model.fileSize =
          ((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    PostMessageW(g.hwnd, WM_APP_LOAD_DONE, 0, (LPARAM)job);
  }).detach();
}

static void FinishLoad(LoadJob* job) {
  std::unique_ptr<LoadJob> holder(job);
  if (job->generation != g.loadGeneration) return;  // superseded
  g.loading = false;
  SetCursor(LoadCursorW(nullptr, IDC_ARROW));
  if (!job->result.ok) {
    std::wstring msg = L"Could not open " + BaseName(job->path) + L"\n\n" +
                       Utf8ToWide(job->result.error);
    MessageBoxW(g.hwnd, msg.c_str(), kAppName, MB_OK | MB_ICONERROR);
    UpdateStatus();
    return;
  }
  FreeGpuModel();
  g.model = std::move(job->result.model);
  g.currentPath = job->path;
  g.hasModel = true;
  UploadModel();
  FrameModel();
  BuildGrid();
  g.animIndex = PreferredAnimationIndex(g.model);
  g.playing = g.animIndex >= 0;
  g.animTime = 0;
  if (g.emptyLabel) ShowWindow(g.emptyLabel, SW_HIDE);
  g.nodeParents.assign(g.model.nodes.size(), -1);
  for (size_t ni = 0; ni < g.model.nodes.size(); ni++)
    for (int child : g.model.nodes[ni].children)
      if (child >= 0 && child < (int)g.nodeParents.size())
        g.nodeParents[child] = (int)ni;
  {
    bool allTri = true, anyPrim = false;
    for (const auto& mesh : g.model.meshes)
      for (const auto& prim : mesh.primitives) {
        anyPrim = true;
        if (prim.mode != 4 && prim.mode != 5 && prim.mode != 6) allTri = false;
      }
    g.infoTopology = !anyPrim ? "None" : allTri ? "Triangle" : "Mixed";
  }
  SyncToolbar();
  UpdateTitle();
  UpdateStatus();
  g.dirty = true;
  if (!job->result.warnings.empty()) {
    std::wstring w;
    for (auto& s : job->result.warnings) w += Utf8ToWide(s) + L"\n";
    // Non-blocking: show in status briefly via a modeless note box only when
    // something materially affects the picture.
    if (w.find(L"could not be decoded") != std::wstring::npos ||
        w.find(L"morph") != std::wstring::npos)
      MessageBoxW(g.hwnd, w.c_str(), L"GLBViewer — notes",
                  MB_OK | MB_ICONINFORMATION);
  }
}

// ---------------- actions ----------------
static void OpenFileDialog() {
  wchar_t path[MAX_PATH * 4] = {};
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = g.hwnd;
  ofn.lpstrFilter = L"glTF models (*.glb;*.gltf)\0*.glb;*.gltf\0All files\0*.*\0";
  ofn.lpstrFile = path;
  ofn.nMaxFile = MAX_PATH * 4;
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
  ofn.lpstrTitle = L"Open glTF model";
  if (GetOpenFileNameW(&ofn)) StartLoad(path);
}

static void SaveScreenshot() {
  int viewH = ViewHeight();
  Render();
  std::vector<uint8_t> pixels((size_t)g.width * viewH * 3);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, g.statusHeight + g.toolbarHeight, g.width, viewH, GL_RGB, GL_UNSIGNED_BYTE,
               pixels.data());
  // flip vertically
  std::vector<uint8_t> flipped(pixels.size());
  size_t row = (size_t)g.width * 3;
  for (int y = 0; y < viewH; y++)
    std::memcpy(&flipped[(size_t)y * row],
                &pixels[(size_t)(viewH - 1 - y) * row], row);

  PWSTR pictures = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &pictures))) {
    dir = pictures;
    CoTaskMemFree(pictures);
  } else {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    dir = tmp;
  }
  SYSTEMTIME st;
  GetLocalTime(&st);
  wchar_t name[128];
  swprintf(name, 128, L"\\GLBViewer_%04d%02d%02d_%02d%02d%02d.png", st.wYear,
           st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
  std::wstring full = dir + name;
  // stb write needs a narrow path; use wide fopen + write to memory instead.
  int pngLen = 0;
  unsigned char* png = stbi_write_png_to_mem(flipped.data(), (int)row, g.width,
                                             viewH, 3, &pngLen);
  bool ok = false;
  if (png) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, full.c_str(), L"wb") == 0 && f) {
      ok = fwrite(png, 1, pngLen, f) == (size_t)pngLen;
      fclose(f);
    }
    free(png);
  }
  SetStatus(ok ? L"Screenshot saved: " + full
               : L"Screenshot failed (could not write " + full + L")");
}

static void ShowInfo() {
  if (!g.hasModel) {
    MessageBoxW(g.hwnd, L"No model loaded yet.", kAppName, MB_OK);
    return;
  }
  std::string info = ModelInfoText(g.model, WideToUtf8(g.currentPath));
  MessageBoxW(g.hwnd, Utf8ToWide(info).c_str(), L"Model info",
              MB_OK | MB_ICONINFORMATION);
}

static void ShowHelp() {
  MessageBoxW(
      g.hwnd,
      L"GLBViewer 1.2.6 — lightweight .glb / .gltf previewer\n\n"
      L"Open: drag & drop, double-click a .glb (once associated), or Ctrl+O\n"
      L"Rotate: left-drag      Pan: right-drag      Zoom: mouse wheel\n"
      L"Reset view: F or double-click\n"
      L"Animation: Space play/pause, [ ] switch, R restart\n"
      L"Toolbar: play, Material/Solid, Wire, Grid, Bones, animation picker,\n"
      L"zoom and reset. Top-right shows topology/faces/vertices and axes.\n"
      L"Grid: G    Wireframe: W    Bones: K    Background: B\n"
      L"Exposure: + / -        Screenshot: S (saved to Pictures)\n"
      L"Model info: I\n\n"
      L"Supports PBR metallic-roughness, normal/emissive/occlusion maps,\n"
      L"alpha mask/blend, double-sided, vertex colors, skinning,\n"
      L"TRS animation (linear/step/cubic), KHR_lights_punctual,\n"
      L"KHR_texture_transform, unlit and emissive-strength materials.\n"
      L"Not yet: Draco / Meshopt / KTX2 compression, morph targets.",
      L"GLBViewer — help", MB_OK | MB_ICONINFORMATION);
}

static bool RegSetString(HKEY root, const wchar_t* subkey, const wchar_t* name,
                         const std::wstring& value) {
  HKEY key;
  if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &key,
                      nullptr) != ERROR_SUCCESS)
    return false;
  LSTATUS st = RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(),
                              (DWORD)((value.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(key);
  return st == ERROR_SUCCESS;
}

static void RegisterAssociation() {
  wchar_t exePath[MAX_PATH * 2];
  GetModuleFileNameW(nullptr, exePath, MAX_PATH * 2);
  std::wstring exe = exePath;
  std::wstring command = L"\"" + exe + L"\" \"%1\"";
  bool ok = true;
  ok &= RegSetString(HKEY_CURRENT_USER, L"Software\\Classes\\.glb", nullptr,
                     L"GLBViewer.glb");
  ok &= RegSetString(HKEY_CURRENT_USER, L"Software\\Classes\\.gltf", nullptr,
                     L"GLBViewer.glb");
  ok &= RegSetString(HKEY_CURRENT_USER, L"Software\\Classes\\GLBViewer.glb",
                     nullptr, L"glTF 3D Model");
  ok &= RegSetString(HKEY_CURRENT_USER,
                     L"Software\\Classes\\GLBViewer.glb\\DefaultIcon", nullptr,
                     L"\"" + exe + L"\",0");
  ok &= RegSetString(
      HKEY_CURRENT_USER,
      L"Software\\Classes\\GLBViewer.glb\\shell\\open\\command", nullptr,
      command);
  ok &= RegSetString(HKEY_CURRENT_USER,
                     L"Software\\Classes\\Applications\\GLBViewer.exe\\shell\\open\\command",
                     nullptr, command);
  ok &= RegSetString(HKEY_CURRENT_USER,
                     L"Software\\Classes\\Applications\\GLBViewer.exe\\SupportedTypes",
                     L".glb", L"");
  ok &= RegSetString(HKEY_CURRENT_USER,
                     L"Software\\Classes\\Applications\\GLBViewer.exe\\SupportedTypes",
                     L".gltf", L"");
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  if (!ok) {
    MessageBoxW(g.hwnd, L"Could not write the registry entries.",
                kAppName, MB_OK | MB_ICONERROR);
    return;
  }
  int answer = MessageBoxW(
      g.hwnd,
      L"GLBViewer is now registered for .glb / .gltf (current user only).\n\n"
      L"Windows 10/11 does not let apps force themselves as the default, so "
      L"the last step is yours: in Settings > Apps > Default apps, pick "
      L"GLBViewer for .glb. Or right-click a .glb > Open with > GLBViewer > "
      L"Always.\n\nOpen Default apps settings now?",
      kAppName, MB_YESNO | MB_ICONINFORMATION);
  if (answer == IDYES)
    ShellExecuteW(g.hwnd, L"open", L"ms-settings:defaultapps", nullptr, nullptr,
                  SW_SHOWNORMAL);
}

// ---------------- window ----------------
enum MenuId {
  ID_FILE_OPEN = 101,
  ID_FILE_SCREENSHOT,
  ID_FILE_REGISTER,
  ID_FILE_EXIT,
  ID_VIEW_RESET,
  ID_VIEW_GRID,
  ID_VIEW_WIREFRAME,
  ID_VIEW_BACKGROUND,
  ID_ANIM_PLAY,
  ID_ANIM_NEXT,
  ID_ANIM_PREV,
  ID_HELP_KEYS,
  ID_HELP_INFO,
  ID_TB_PLAY = 201,
  ID_TB_MATERIAL,
  ID_TB_SOLID,
  ID_TB_WIRE,
  ID_TB_GRID,
  ID_TB_BONES,
  ID_TB_ANIM,
  ID_TB_INPLACE,
  ID_TB_ZOOM_OUT,
  ID_TB_RESET,
  ID_TB_ZOOM_IN,
};

static HMENU BuildMenu() {
  HMENU menu = CreateMenu();
  HMENU file = CreatePopupMenu();
  AppendMenuW(file, MF_STRING, ID_FILE_OPEN, L"&Open…\tCtrl+O");
  AppendMenuW(file, MF_STRING, ID_FILE_SCREENSHOT, L"&Screenshot\tS");
  AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file, MF_STRING, ID_FILE_REGISTER,
              L"Register .glb file association…");
  AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file, MF_STRING, ID_FILE_EXIT, L"E&xit");
  AppendMenuW(menu, MF_POPUP, (UINT_PTR)file, L"&File");

  HMENU view = CreatePopupMenu();
  AppendMenuW(view, MF_STRING, ID_VIEW_RESET, L"&Reset view\tF");
  AppendMenuW(view, MF_STRING, ID_VIEW_GRID, L"&Grid\tG");
  AppendMenuW(view, MF_STRING, ID_VIEW_WIREFRAME, L"&Wireframe\tW");
  AppendMenuW(view, MF_STRING, ID_VIEW_BACKGROUND, L"&Background\tB");
  AppendMenuW(menu, MF_POPUP, (UINT_PTR)view, L"&View");

  HMENU anim = CreatePopupMenu();
  AppendMenuW(anim, MF_STRING, ID_ANIM_PLAY, L"&Play / pause\tSpace");
  AppendMenuW(anim, MF_STRING, ID_ANIM_NEXT, L"&Next animation\t]");
  AppendMenuW(anim, MF_STRING, ID_ANIM_PREV, L"P&revious animation\t[");
  AppendMenuW(menu, MF_POPUP, (UINT_PTR)anim, L"&Animation");

  HMENU help = CreatePopupMenu();
  AppendMenuW(help, MF_STRING, ID_HELP_INFO, L"Model &info\tI");
  AppendMenuW(help, MF_STRING, ID_HELP_KEYS, L"&Keys && about");
  AppendMenuW(menu, MF_POPUP, (UINT_PTR)help, L"&Help");
  return menu;
}

static void TogglePlay() {
  if (g.animIndex < 0) return;
  g.playing = !g.playing;
  g.dirty = true;
  UpdateStatus();
  SyncToolbar();
}
static void SwitchAnimation(int delta) {
  if (g.model.animations.empty()) return;
  int n = (int)g.model.animations.size();
  g.animIndex = ((g.animIndex + delta) % n + n) % n;
  g.animTime = 0;
  g.playing = true;
  g.dirty = true;
  UpdateStatus();
  SyncToolbar();
}


// Toolbar background: dark rounded "pill" bar like common web viewers.
static LRESULT CALLBACK ToolbarPanelProc(HWND hwnd, UINT msg, WPARAM wp,
                                         LPARAM lp) {
  if (msg == WM_PAINT) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    bool lightBg = (g.bgMode == 1 || g.bgMode == 3);
    COLORREF strip = g.bgMode == 2 ? RGB(0, 0, 0)
                     : lightBg     ? RGB(226, 229, 233)
                                   : RGB(27, 29, 35);
    HBRUSH stripBrush = CreateSolidBrush(strip);
    FillRect(dc, &rc, stripBrush);
    DeleteObject(stripBrush);
    if (g.toolbarContentWidth > 0) {
      int pillX = g.toolbarContentX - 12;
      int pillW = g.toolbarContentWidth + 24;
      int pillY = 4, pillH = g.toolbarHeight - 8;
      HBRUSH pillBrush = CreateSolidBrush(RGB(52, 54, 61));
      HPEN pillPen = CreatePen(PS_SOLID, 1, RGB(74, 78, 88));
      HGDIOBJ oldBrush = SelectObject(dc, pillBrush);
      HGDIOBJ oldPen = SelectObject(dc, pillPen);
      RoundRect(dc, pillX, pillY, pillX + pillW, pillY + pillH, 20, 20);
      SelectObject(dc, oldBrush);
      SelectObject(dc, oldPen);
      DeleteObject(pillBrush);
      DeleteObject(pillPen);
      HPEN sepPen = CreatePen(PS_SOLID, 1, RGB(86, 90, 100));
      oldPen = SelectObject(dc, sepPen);
      const int widths[] = {46, 82, 60, 60, 60, 68, 168, 76, 42, 66, 42};
      const int gap = 6;
      int offsets[3];
      int acc = g.toolbarContentX;
      int sepIdx = 0;
      for (int i = 0; i < 11; i++) {
        acc += widths[i];
        if (i == 0 || i == 5 || i == 7) offsets[sepIdx++] = acc + gap / 2;
        acc += (i == 1) ? 0 : gap;  // Material|Solid segmented: no gap
      }
      for (int i = 0; i < 3; i++) {
        MoveToEx(dc, offsets[i], pillY + 9, nullptr);
        LineTo(dc, offsets[i], pillY + pillH - 9);
      }
      SelectObject(dc, oldPen);
      DeleteObject(sepPen);
    }
    EndPaint(hwnd, &ps);
    return 0;
  }
  if (msg == WM_ERASEBKGND) return 1;
  return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK ToolbarButtonSubclass(HWND hwnd, UINT msg, WPARAM wp,
                                               LPARAM lp, UINT_PTR, DWORD_PTR) {
  if (msg == WM_MOUSEMOVE && g.hoverButton != hwnd) {
    HWND old = g.hoverButton;
    g.hoverButton = hwnd;
    if (old) InvalidateRect(old, nullptr, FALSE);
    InvalidateRect(hwnd, nullptr, FALSE);
    TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
    TrackMouseEvent(&tme);
  } else if (msg == WM_MOUSELEAVE && g.hoverButton == hwnd) {
    g.hoverButton = nullptr;
    InvalidateRect(hwnd, nullptr, FALSE);
  } else if (msg == WM_SETCURSOR) {
    SetCursor(LoadCursorW(nullptr, IDC_HAND));
    return TRUE;
  }
  return DefSubclassProc(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE: {
      DragAcceptFiles(hwnd, TRUE);
      INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_BAR_CLASSES};
      InitCommonControlsEx(&icc);
      g.status = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr,
                                 WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0,
                                 0, 0, hwnd, nullptr, nullptr, nullptr);
      // Bottom toolbar (like the reference viewer): play, material/solid,
      // wireframe, grid, bones, animation picker, zoom, reset.
      g.toolbarBrush = CreateSolidBrush(RGB(52, 54, 61));
      {
        WNDCLASSW panelClass{};
        panelClass.lpfnWndProc = ToolbarPanelProc;
        panelClass.hInstance = GetModuleHandleW(nullptr);
        panelClass.lpszClassName = L"GLBViewerToolbarPanel";
        RegisterClassW(&panelClass);
      }
      g.toolbarPanel = CreateWindowExW(0, L"GLBViewerToolbarPanel", nullptr,
                                       WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                       0, 0, 0, 0, hwnd, nullptr, nullptr,
                                       nullptr);
      {
        HFONT tbFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH, L"Segoe UI");
        g.tbFont = tbFont;
        g.tbIconFont = CreateFontW(19, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH, L"Segoe UI");
        g.tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                                    WS_POPUP | TTS_ALWAYSTIP, 0, 0, 0, 0, hwnd,
                                    nullptr, nullptr, nullptr);
        auto makeButton = [&](const wchar_t* text, int id, bool toggle,
                              const wchar_t* tip) -> HWND {
          DWORD style = WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | BS_CENTER |
                        BS_VCENTER;
          if (toggle) style |= BS_PUSHLIKE;
          HWND btn = CreateWindowExW(0, L"BUTTON", text, style, 0, 0, 10, 10,
                                     hwnd, (HMENU)(INT_PTR)id, nullptr,
                                     nullptr);
          if (tbFont) SendMessageW(btn, WM_SETFONT, (WPARAM)tbFont, TRUE);
          SetWindowSubclass(btn, ToolbarButtonSubclass, 1, 0);
          if (g.tooltip && tip) {
            TOOLINFOW ti{};
            ti.cbSize = sizeof(ti);
            ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            ti.hwnd = hwnd;
            ti.uId = (UINT_PTR)btn;
            ti.lpszText = const_cast<wchar_t*>(tip);
            SendMessageW(g.tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
          }
          return btn;
        };
        g.tbPlay = makeButton(L"▶", ID_TB_PLAY, false, L"Play / pause animation (Space)");
        g.tbMaterial = makeButton(L"Material", ID_TB_MATERIAL, true, L"Textured PBR material view");
        g.tbSolid = makeButton(L"Solid", ID_TB_SOLID, true, L"Solid clay view (no textures)");
        g.tbWire = makeButton(L"Wire", ID_TB_WIRE, true, L"Wireframe overlay (W)");
        g.tbGrid = makeButton(L"Grid", ID_TB_GRID, true, L"Floor grid (G)");
        g.tbBones = makeButton(L"Bones", ID_TB_BONES, true, L"Show skeleton bones");
        g.tbZoomOut = makeButton(L"−", ID_TB_ZOOM_OUT, false, L"Zoom out");
        g.tbReset = makeButton(L"Reset", ID_TB_RESET, false, L"Reset view (F)");
        g.tbZoomIn = makeButton(L"+", ID_TB_ZOOM_IN, false, L"Zoom in");
        g.tbAnimCombo = makeButton(L"No animation", ID_TB_ANIM, false,
                                   L"Choose animation");
        g.tbInPlace = makeButton(L"In-place", ID_TB_INPLACE, true,
                                 L"In-place: lock horizontal position, keep height (P)");
      }
      // Panel and buttons are siblings. The panel was created first, so it
      // sits above the buttons in Z-order and swallows every click. Push it
      // to the bottom so the buttons receive mouse input.
      SetWindowPos(g.toolbarPanel, HWND_BOTTOM, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
      SyncToolbar();
      g.emptyLabel = CreateWindowExW(
          0, L"STATIC",
          L"Drop a .glb / .gltf file here\nor press Ctrl+O to open",
          WS_CHILD | WS_VISIBLE | SS_CENTER, 0, 0, 420, 60, hwnd, nullptr,
          nullptr, nullptr);
      {
        HFONT font = CreateFontW(22, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH, L"Segoe UI");
        if (font) SendMessageW(g.emptyLabel, WM_SETFONT, (WPARAM)font, TRUE);
      }
      return 0;
    }
    case WM_CTLCOLORSTATIC: {
      if ((HWND)lp == g.toolbarPanel && g.toolbarBrush)
        return (LRESULT)g.toolbarBrush;
      HDC dc = (HDC)wp;
      SetTextColor(dc, RGB(200, 208, 220));
      SetBkMode(dc, TRANSPARENT);
      return (LRESULT)GetStockObject(NULL_BRUSH);
    }
    case WM_SIZE: {
      g.width = LOWORD(lp);
      g.height = HIWORD(lp);
      if (g.status) {
        SendMessageW(g.status, WM_SIZE, 0, 0);
        RECT r;
        GetWindowRect(g.status, &r);
        g.statusHeight = r.bottom - r.top;
      }
      if (g.emptyLabel) {
        int w = 420, h = 60;
        MoveWindow(g.emptyLabel, (g.width - w) / 2,
                   (g.height - g.statusHeight - g.toolbarHeight - h) / 2, w, h,
                   TRUE);
      }
      if (g.toolbarPanel) {
        int panelY = g.height - g.statusHeight - g.toolbarHeight;
        MoveWindow(g.toolbarPanel, 0, panelY, g.width, g.toolbarHeight, TRUE);
        struct Item { HWND hwnd; int w; };
        Item items[] = {{g.tbPlay, 46},     {g.tbMaterial, 82},
                        {g.tbSolid, 60},    {g.tbWire, 60},
                        {g.tbGrid, 60},     {g.tbBones, 68},
                        {g.tbAnimCombo, 168}, {g.tbInPlace, 76},
                        {g.tbZoomOut, 42},
                        {g.tbReset, 66},    {g.tbZoomIn, 42}};
        int gap = 6, total = -gap;
        // Material|Solid form one segmented control: no gap between them.
        auto gapAfter = [&](int i) { return i == 1 ? 0 : gap; };
        for (int i = 0; i < 11; i++) total += items[i].w + gapAfter(i);
        total += gap - gapAfter(10);
        int x = std::max(18, (g.width - total) / 2);
        int y = panelY + 6, h = g.toolbarHeight - 12;
        g.toolbarContentX = x;
        g.toolbarContentWidth = total;
        for (int i = 0; i < 11; i++) {
          if (items[i].hwnd) MoveWindow(items[i].hwnd, x, y, items[i].w, h, TRUE);
          x += items[i].w + gapAfter(i);
        }
        InvalidateRect(g.toolbarPanel, nullptr, TRUE);
      }
      g.dirty = true;
      return 0;
    }
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      BeginPaint(hwnd, &ps);
      EndPaint(hwnd, &ps);
      g.dirty = true;
      return 0;
    }
    case WM_DROPFILES: {
      HDROP drop = (HDROP)wp;
      wchar_t path[MAX_PATH * 4];
      if (DragQueryFileW(drop, 0, path, MAX_PATH * 4)) StartLoad(path);
      DragFinish(drop);
      return 0;
    }
    case WM_COPYDATA: {
      COPYDATASTRUCT* cds = (COPYDATASTRUCT*)lp;
      if (cds && cds->dwData == 1 && cds->cbData > 0) {
        std::wstring path((const wchar_t*)cds->lpData,
                          cds->cbData / sizeof(wchar_t));
        if (!path.empty() && path.back() == L'\0') path.pop_back();
        if (!path.empty()) StartLoad(path);
      }
      return TRUE;
    }
    case WM_APP_LOAD_DONE:
      FinishLoad((LoadJob*)lp);
      return 0;
    case WM_DRAWITEM: {
      DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lp;
      if (dis->CtlType != ODT_BUTTON) return FALSE;
      HDC dc = dis->hDC;
      RECT rc = dis->rcItem;
      bool checked = false;
      switch (dis->CtlID) {
        case ID_TB_MATERIAL: checked = g.displayMode == 0; break;
        case ID_TB_SOLID: checked = g.displayMode == 1; break;
        case ID_TB_WIRE: checked = g.wireframe; break;
        case ID_TB_GRID: checked = g.showGrid; break;
        case ID_TB_BONES: checked = g.showBones; break;
        case ID_TB_INPLACE: checked = g.inPlace; break;
        default: break;
      }
      bool pressed = (dis->itemState & ODS_SELECTED) != 0;
      bool disabled = (dis->itemState & ODS_DISABLED) != 0 ||
                      !IsWindowEnabled(dis->hwndItem);
      bool hover = g.hoverButton == dis->hwndItem;
      // erase with pill colour, then rounded highlight
      HBRUSH pillBrush = CreateSolidBrush(RGB(52, 54, 61));
      FillRect(dc, &rc, pillBrush);
      DeleteObject(pillBrush);
      bool segment = dis->CtlID == ID_TB_MATERIAL || dis->CtlID == ID_TB_SOLID;
      if (segment) {
        // Segmented switch: both buttons share one dark track (each draws its
        // half, overdrawing past the inner edge so the seam disappears); the
        // active side gets an inset blue thumb.
        HBRUSH track = CreateSolidBrush(RGB(32, 34, 40));
        HPEN trackPen = CreatePen(PS_SOLID, 1, RGB(74, 78, 88));
        HGDIOBJ ob = SelectObject(dc, track), op = SelectObject(dc, trackPen);
        bool left = dis->CtlID == ID_TB_MATERIAL;
        RoundRect(dc, left ? rc.left + 1 : rc.left - 24, rc.top + 1,
                  left ? rc.right + 24 : rc.right - 1, rc.bottom - 1, 14, 14);
        SelectObject(dc, ob); SelectObject(dc, op);
        DeleteObject(track); DeleteObject(trackPen);
        if (checked || hover || pressed) {
          COLORREF th = checked ? RGB(10, 110, 240) : RGB(62, 66, 76);
          HBRUSH b = CreateSolidBrush(th);
          HPEN pn = CreatePen(PS_SOLID, 1, th);
          ob = SelectObject(dc, b); op = SelectObject(dc, pn);
          RoundRect(dc, rc.left + (left ? 4 : 1), rc.top + 4,
                    rc.right - (left ? 1 : 4), rc.bottom - 4, 10, 10);
          SelectObject(dc, ob); SelectObject(dc, op);
          DeleteObject(b); DeleteObject(pn);
        }
      }
      COLORREF bg = checked  ? RGB(10, 110, 240)
                    : pressed ? RGB(72, 76, 86)
                    : hover   ? RGB(68, 72, 82)
                              : RGB(52, 54, 61);
      if (!segment && (checked || pressed || hover)) {
        HBRUSH brush = CreateSolidBrush(bg);
        HPEN pen = CreatePen(PS_SOLID, 1, bg);
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        RoundRect(dc, rc.left + 1, rc.top + 1, rc.right - 1, rc.bottom - 1,
                  12, 12);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(brush);
        DeleteObject(pen);
      }
      wchar_t text[128] = {};
      GetWindowTextW(dis->hwndItem, text, 128);
      bool iconBtn = dis->CtlID == ID_TB_PLAY || dis->CtlID == ID_TB_ZOOM_OUT ||
                     dis->CtlID == ID_TB_ZOOM_IN;
      HFONT font = iconBtn && g.tbIconFont ? g.tbIconFont : g.tbFont;
      HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, disabled ? RGB(125, 129, 138)
                       : (segment && !checked) ? RGB(170, 175, 185)
                                               : RGB(240, 242, 245));
      DrawTextW(dc, text, -1, &rc,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      if (oldFont) SelectObject(dc, oldFont);
      return TRUE;
    }
    case WM_COMMAND: {
      int cmdId = LOWORD(wp);
      if (cmdId >= 400 && cmdId < 400 + (int)g.model.animations.size()) {
        g.animIndex = cmdId - 400;
        g.animTime = 0;
        g.playing = true;
        g.dirty = true;
        UpdateStatus();
        SyncToolbar();
        SetFocus(hwnd);
        return 0;
      }
      switch (LOWORD(wp)) {
        case ID_FILE_OPEN: OpenFileDialog(); break;
        case ID_FILE_SCREENSHOT: SaveScreenshot(); break;
        case ID_FILE_REGISTER: RegisterAssociation(); break;
        case ID_FILE_EXIT: PostMessageW(hwnd, WM_CLOSE, 0, 0); break;
        case ID_VIEW_RESET: FrameModel(); break;
        case ID_VIEW_GRID: g.showGrid = !g.showGrid; g.dirty = true; SyncToolbar(); break;
        case ID_VIEW_WIREFRAME:
          g.wireframe = !g.wireframe; g.dirty = true; SyncToolbar(); break;
        case ID_VIEW_BACKGROUND:
          g.bgMode = (g.bgMode + 1) % 4; g.dirty = true; if (g.toolbarPanel) InvalidateRect(g.toolbarPanel, nullptr, TRUE); break;
        case ID_ANIM_PLAY: TogglePlay(); break;
        case ID_ANIM_NEXT: SwitchAnimation(1); break;
        case ID_ANIM_PREV: SwitchAnimation(-1); break;
        case ID_HELP_KEYS: ShowHelp(); break;
        case ID_HELP_INFO: ShowInfo(); break;
        case ID_TB_PLAY: TogglePlay(); break;
        case ID_TB_MATERIAL:
          g.displayMode = 0; g.dirty = true; SyncToolbar(); break;
        case ID_TB_SOLID:
          g.displayMode = 1; g.dirty = true; SyncToolbar(); break;
        case ID_TB_WIRE:
          g.wireframe = !g.wireframe; g.dirty = true; SyncToolbar(); break;
        case ID_TB_GRID:
          g.showGrid = !g.showGrid; g.dirty = true; SyncToolbar(); break;
        case ID_TB_BONES:
          g.showBones = !g.showBones; g.dirty = true; SyncToolbar(); break;
        case ID_TB_INPLACE:
          g.inPlace = !g.inPlace; g.dirty = true; SyncToolbar(); break;
        case ID_TB_ZOOM_OUT:
        case ID_TB_ZOOM_IN: {
          float factor = LOWORD(wp) == ID_TB_ZOOM_IN ? 0.8f : 1.25f;
          g.distance = std::min(g.modelRadius * 100.0f,
                                std::max(g.modelRadius * 0.02f,
                                         g.distance * factor));
          g.dirty = true;
          break;
        }
        case ID_TB_RESET: FrameModel(); break;
        case ID_TB_ANIM: {
          if (g.model.animations.empty()) break;
          HMENU menu = CreatePopupMenu();
          for (size_t i = 0; i < g.model.animations.size(); i++) {
            std::wstring name = Utf8ToWide(
                g.model.animations[i].name.empty()
                    ? "(unnamed)"
                    : g.model.animations[i].name);
            AppendMenuW(menu,
                        MF_STRING | ((int)i == g.animIndex ? MF_CHECKED : 0),
                        400 + i, name.c_str());
          }
          RECT br;
          GetWindowRect(g.tbAnimCombo, &br);
          TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_BOTTOMALIGN, br.left, br.top,
                         0, hwnd, nullptr);
          DestroyMenu(menu);
          break;
        }
      }
      SetFocus(hwnd);
      return 0;
    }
    case WM_KEYDOWN: {
      bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
      switch (wp) {
        case 'O': if (ctrl) OpenFileDialog(); break;
        case 'F': FrameModel(); break;
        case 'G': g.showGrid = !g.showGrid; g.dirty = true; SyncToolbar(); break;
        case 'W': g.wireframe = !g.wireframe; g.dirty = true; SyncToolbar(); break;
        case 'B': g.bgMode = (g.bgMode + 1) % 4; g.dirty = true; if (g.toolbarPanel) InvalidateRect(g.toolbarPanel, nullptr, TRUE); break;
        case 'S': if (!ctrl) SaveScreenshot(); break;
        case 'I': ShowInfo(); break;
        case 'R': g.animTime = 0; g.dirty = true; break;
        case 'K': g.showBones = !g.showBones; g.dirty = true; SyncToolbar(); break;
        case 'P': g.inPlace = !g.inPlace; g.dirty = true; SyncToolbar(); break;
        case VK_SPACE: TogglePlay(); break;
        case VK_OEM_4: SwitchAnimation(-1); break;  // [
        case VK_OEM_6: SwitchAnimation(1); break;   // ]
        case VK_OEM_PLUS:
        case VK_ADD:
          g.exposure = std::min(g.exposure * 1.15f, 8.0f); g.dirty = true;
          break;
        case VK_OEM_MINUS:
        case VK_SUBTRACT:
          g.exposure = std::max(g.exposure / 1.15f, 0.05f); g.dirty = true;
          break;
        case VK_ESCAPE: PostMessageW(hwnd, WM_CLOSE, 0, 0); break;
      }
      return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN: {
      g.dragging = true;
      g.dragButton = (msg == WM_LBUTTONDOWN) ? 0 : 1;
      g.lastMouse = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      SetCapture(hwnd);
      SetFocus(hwnd);
      return 0;
    }
    case WM_LBUTTONDBLCLK:
      FrameModel();
      return 0;
    case WM_MOUSEMOVE: {
      if (!g.dragging) return 0;
      POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      int dx = p.x - g.lastMouse.x;
      int dy = p.y - g.lastMouse.y;
      g.lastMouse = p;
      if (g.dragButton == 0) {
        g.yaw -= dx * 0.005f;
        g.pitch += dy * 0.005f;
        g.pitch = std::min(1.55f, std::max(-1.55f, g.pitch));
      } else {
        Vec3 eye = CameraEye();
        Vec3 fwd = Normalize(g.target - eye);
        Vec3 right = Normalize(Cross(fwd, Vec3{0, 1, 0}));
        Vec3 up = Cross(right, fwd);
        float scale = g.distance * 0.0016f;
        g.target = g.target - right * (dx * scale) + up * (dy * scale);
      }
      g.dirty = true;
      return 0;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
      g.dragging = false;
      ReleaseCapture();
      return 0;
    case WM_MOUSEWHEEL: {
      int delta = GET_WHEEL_DELTA_WPARAM(wp);
      g.distance *= std::exp(-delta * 0.0012f);
      float minD = g.modelRadius * 0.02f;
      float maxD = g.modelRadius * 100.0f;
      g.distance = std::min(maxD, std::max(minD, g.distance));
      g.dirty = true;
      return 0;
    }
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------- GL context ----------------
typedef BOOL(WINAPI* PFN_wglChoosePixelFormatARB)(HDC, const int*, const FLOAT*,
                                                  UINT, int*, UINT*);
typedef HGLRC(WINAPI* PFN_wglCreateContextAttribsARB)(HDC, HGLRC, const int*);
typedef BOOL(WINAPI* PFN_wglSwapIntervalEXT)(int);
#define WGL_DRAW_TO_WINDOW_ARB 0x2001
#define WGL_SUPPORT_OPENGL_ARB 0x2010
#define WGL_DOUBLE_BUFFER_ARB 0x2011
#define WGL_PIXEL_TYPE_ARB 0x2013
#define WGL_TYPE_RGBA_ARB 0x202B
#define WGL_COLOR_BITS_ARB 0x2014
#define WGL_DEPTH_BITS_ARB 0x2022
#define WGL_STENCIL_BITS_ARB 0x2023
#define WGL_SAMPLE_BUFFERS_ARB 0x2041
#define WGL_SAMPLES_ARB 0x2042
#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001

static bool CreateGLContext(HWND hwnd, std::string& err) {
  // Dummy window/context to load WGL extension entry points.
  WNDCLASSW dummyClass{};
  dummyClass.lpfnWndProc = DefWindowProcW;
  dummyClass.hInstance = GetModuleHandleW(nullptr);
  dummyClass.lpszClassName = L"GLBViewerDummy";
  dummyClass.style = CS_OWNDC;
  RegisterClassW(&dummyClass);
  HWND dummy = CreateWindowExW(0, dummyClass.lpszClassName, L"", 0, 0, 0, 1, 1,
                               nullptr, nullptr, dummyClass.hInstance, nullptr);
  PFN_wglChoosePixelFormatARB wglChoosePixelFormatARB = nullptr;
  PFN_wglCreateContextAttribsARB wglCreateContextAttribsARB = nullptr;
  if (dummy) {
    HDC dummyDc = GetDC(dummy);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    int pf = ChoosePixelFormat(dummyDc, &pfd);
    if (pf && SetPixelFormat(dummyDc, pf, &pfd)) {
      HGLRC dummyRc = wglCreateContext(dummyDc);
      if (dummyRc && wglMakeCurrent(dummyDc, dummyRc)) {
        wglChoosePixelFormatARB = (PFN_wglChoosePixelFormatARB)
            wglGetProcAddress("wglChoosePixelFormatARB");
        wglCreateContextAttribsARB = (PFN_wglCreateContextAttribsARB)
            wglGetProcAddress("wglCreateContextAttribsARB");
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(dummyRc);
      }
    }
    ReleaseDC(dummy, dummyDc);
    DestroyWindow(dummy);
  }

  g.hdc = GetDC(hwnd);
  bool formatSet = false;
  if (wglChoosePixelFormatARB) {
    for (int samples : {4, 2, 0}) {
      int attribs[] = {WGL_DRAW_TO_WINDOW_ARB, TRUE,
                       WGL_SUPPORT_OPENGL_ARB, TRUE,
                       WGL_DOUBLE_BUFFER_ARB, TRUE,
                       WGL_PIXEL_TYPE_ARB, WGL_TYPE_RGBA_ARB,
                       WGL_COLOR_BITS_ARB, 32,
                       WGL_DEPTH_BITS_ARB, 24,
                       WGL_STENCIL_BITS_ARB, 8,
                       WGL_SAMPLE_BUFFERS_ARB, samples > 0 ? TRUE : FALSE,
                       WGL_SAMPLES_ARB, samples,
                       0};
      int pf = 0;
      UINT count = 0;
      if (wglChoosePixelFormatARB(g.hdc, attribs, nullptr, 1, &pf, &count) &&
          count > 0) {
        PIXELFORMATDESCRIPTOR pfd{};
        DescribePixelFormat(g.hdc, pf, sizeof(pfd), &pfd);
        if (SetPixelFormat(g.hdc, pf, &pfd)) { formatSet = true; break; }
      }
    }
  }
  if (!formatSet) {
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    int pf = ChoosePixelFormat(g.hdc, &pfd);
    if (!pf || !SetPixelFormat(g.hdc, pf, &pfd)) {
      err = "could not set an OpenGL pixel format";
      return false;
    }
  }

  if (wglCreateContextAttribsARB) {
    int attribs[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
                     WGL_CONTEXT_MINOR_VERSION_ARB, 3,
                     WGL_CONTEXT_PROFILE_MASK_ARB,
                     WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
    g.glrc = wglCreateContextAttribsARB(g.hdc, nullptr, attribs);
  }
  if (!g.glrc) g.glrc = wglCreateContext(g.hdc);
  if (!g.glrc || !wglMakeCurrent(g.hdc, g.glrc)) {
    err = "could not create an OpenGL 3.3 context. Update your GPU driver.";
    return false;
  }
  if (!LoadGLFunctions()) {
    err = "OpenGL 3.3 functions are unavailable. Update your GPU driver.";
    return false;
  }
  auto swapInterval =
      (PFN_wglSwapIntervalEXT)wglGetProcAddress("wglSwapIntervalEXT");
  if (swapInterval) swapInterval(1);
  return true;
}

static bool InitRenderer(std::string& err) {
  g.meshProgram = CompileProgram(kMeshVert, kMeshFrag, err);
  if (!g.meshProgram) { err = "mesh shader: " + err; return false; }
  g.bgProgram = CompileProgram(kBgVert, kBgFrag, err);
  if (!g.bgProgram) { err = "background shader: " + err; return false; }
  g.gridProgram = CompileProgram(kGridVert, kGridFrag, err);
  if (!g.gridProgram) { err = "grid shader: " + err; return false; }
  g.overlayProgram = CompileProgram(kOverlayVert, kOverlayFrag, err);
  if (!g.overlayProgram) { err = "overlay shader: " + err; return false; }
  g.lineProgram = CompileProgram(kLineVert, kLineFrag, err);
  if (!g.lineProgram) { err = "line shader: " + err; return false; }
  // dynamic buffers for overlay / skeleton lines
  glGenVertexArrays_(1, &g.overlayVao);
  glGenBuffers_(1, &g.overlayVbo);
  glBindVertexArray_(g.overlayVao);
  glBindBuffer_(GL_ARRAY_BUFFER, g.overlayVbo);
  glVertexAttribPointer_(0, 2, GL_FLOAT, GL_FALSE, 32, nullptr);
  glEnableVertexAttribArray_(0);
  glVertexAttribPointer_(1, 2, GL_FLOAT, GL_FALSE, 32, (const void*)8);
  glEnableVertexAttribArray_(1);
  glVertexAttribPointer_(2, 4, GL_FLOAT, GL_FALSE, 32, (const void*)16);
  glEnableVertexAttribArray_(2);
  glBindVertexArray_(0);
  glGenVertexArrays_(1, &g.lineVao);
  glGenBuffers_(1, &g.lineVbo);
  glBindVertexArray_(g.lineVao);
  glBindBuffer_(GL_ARRAY_BUFFER, g.lineVbo);
  glVertexAttribPointer_(0, 3, GL_FLOAT, GL_FALSE, 28, nullptr);
  glEnableVertexAttribArray_(0);
  glVertexAttribPointer_(1, 4, GL_FLOAT, GL_FALSE, 28, (const void*)12);
  glEnableVertexAttribArray_(1);
  glBindVertexArray_(0);
  // Font atlas rendered once with GDI (ASCII 32..126, 32x40 cells).
  {
    const int kW = 512, kH = 240;
    HDC memDc = CreateCompatibleDC(nullptr);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kW;
    bmi.bmiHeader.biHeight = -kH;  // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib && bits) {
      HGDIOBJ oldBmp = SelectObject(memDc, dib);
      HFONT font = CreateFontW(30, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                               DEFAULT_PITCH, L"Segoe UI");
      HGDIOBJ oldFont = SelectObject(memDc, font);
      RECT full{0, 0, kW, kH};
      FillRect(memDc, &full, (HBRUSH)GetStockObject(BLACK_BRUSH));
      SetBkMode(memDc, TRANSPARENT);
      SetTextColor(memDc, RGB(255, 255, 255));
      for (int c = 32; c < 127; c++) {
        wchar_t ch[2] = {(wchar_t)c, 0};
        SIZE sz{};
        GetTextExtentPoint32W(memDc, ch, 1, &sz);
        g.glyphAdvance[c] = (float)sz.cx;
        int idx = c - 32;
        TextOutW(memDc, (idx % 16) * 32 + 2, (idx / 16) * 40 + 3, ch, 1);
      }
      GdiFlush();
      std::vector<uint8_t> rgba((size_t)kW * kH * 4);
      const uint8_t* src = (const uint8_t*)bits;
      for (size_t i = 0; i < (size_t)kW * kH; i++) {
        rgba[i * 4 + 0] = 255;
        rgba[i * 4 + 1] = 255;
        rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = src[i * 4 + 2];  // red channel as alpha
      }
      glGenTextures(1, &g.fontTexture);
      glBindTexture(GL_TEXTURE_2D, g.fontTexture);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kW, kH, 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, rgba.data());
      glBindTexture(GL_TEXTURE_2D, 0);
      SelectObject(memDc, oldFont);
      DeleteObject(font);
      SelectObject(memDc, oldBmp);
      DeleteObject(dib);
    }
    DeleteDC(memDc);
  }
  uint8_t white[4] = {255, 255, 255, 255};
  glGenTextures(1, &g.whiteTexture);
  glBindTexture(GL_TEXTURE_2D, g.whiteTexture);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               white);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glBindTexture(GL_TEXTURE_2D, 0);
  // Dummy joint buffer texture: the uJoints samplerBuffer must always point
  // at a buffer texture, even for non-skinned draws, or GL rejects the draw.
  Mat4 identity = Mat4::Identity();
  glGenBuffers_(1, &g.dummyJointBuffer);
  glBindBuffer_(GL_TEXTURE_BUFFER, g.dummyJointBuffer);
  glBufferData_(GL_TEXTURE_BUFFER, sizeof(Mat4), identity.m, GL_STATIC_DRAW);
  glGenTextures(1, &g.dummyJointTexture);
  glBindTexture(GL_TEXTURE_BUFFER, g.dummyJointTexture);
  glTexBuffer_(GL_TEXTURE_BUFFER, GL_RGBA32F, g.dummyJointBuffer);
  glBindTexture(GL_TEXTURE_BUFFER, 0);
  glBindBuffer_(GL_TEXTURE_BUFFER, 0);
  return true;
}

// ---------------- CLI / entry ----------------
static void AttachToConsole() {
  if (!AttachConsole(ATTACH_PARENT_PROCESS)) AllocConsole();
  FILE* f = nullptr;
  freopen_s(&f, "CONOUT$", "w", stdout);
  freopen_s(&f, "CONOUT$", "w", stderr);
  SetConsoleOutputCP(CP_UTF8);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  std::wstring fileArg;
  bool infoMode = false;
  bool newInstance = false;
  for (int i = 1; i < argc; i++) {
    std::wstring a = argv[i];
    if (a == L"--info" || a == L"--selftest") infoMode = true;
    else if (a == L"--new-instance") newInstance = true;
    else if (a == L"--version") {
      AttachToConsole();
      printf("GLBViewer %s\n", WideToUtf8(kVersion).c_str());
      return 0;
    } else if (a == L"--help" || a == L"-h") {
      AttachToConsole();
      printf(
          "GLBViewer %s - lightweight .glb/.gltf previewer\n"
          "Usage: GLBViewer.exe [model.glb]\n"
          "       GLBViewer.exe --info model.glb   print model info, no window\n"
          "       GLBViewer.exe --new-instance [model.glb]\n",
          WideToUtf8(kVersion).c_str());
      return 0;
    } else if (!a.empty() && a[0] != L'-') {
      fileArg = a;
    }
  }

  if (infoMode) {
    AttachToConsole();
    if (fileArg.empty()) {
      printf("usage: GLBViewer.exe --info <model.glb>\n");
      return 2;
    }
    LoadOptions opts;
    opts.decodeImages = false;
    LoadResult r = LoadModel(WideToUtf8(fileArg), opts);
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (GetFileAttributesExW(fileArg.c_str(), GetFileExInfoStandard, &d))
      r.model.fileSize = ((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    if (!r.ok) {
      printf("ERROR: %s\n", r.error.c_str());
      return 1;
    }
    for (auto& w : r.warnings) printf("warning: %s\n", w.c_str());
    printf("%s", ModelInfoText(r.model, WideToUtf8(fileArg)).c_str());
    return 0;
  }

  // Single instance: forward the file to the running window.
  HANDLE mutex = nullptr;
  if (!newInstance) {
    mutex = CreateMutexW(nullptr, FALSE, L"GLBViewerSingleInstanceMutex");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
      HWND existing = FindWindowW(kWindowClass, nullptr);
      if (existing) {
        if (!fileArg.empty()) {
          COPYDATASTRUCT cds{};
          cds.dwData = 1;
          cds.cbData = (DWORD)((fileArg.size() + 1) * sizeof(wchar_t));
          cds.lpData = (void*)fileArg.c_str();
          SendMessageW(existing, WM_COPYDATA, 0, (LPARAM)&cds);
        }
        if (IsIconic(existing)) ShowWindow(existing, SW_RESTORE);
        SetForegroundWindow(existing);
        return 0;
      }
    }
  }

  // Per-monitor DPI awareness (Win10 1703+), graceful fallback.
  {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    typedef BOOL(WINAPI * SetDpiContextFn)(HANDLE);
    auto setDpi = (SetDpiContextFn)GetProcAddress(
        user32, "SetProcessDpiAwarenessContext");
    if (setDpi) setDpi((HANDLE)-4);  // PER_MONITOR_AWARE_V2
    else SetProcessDPIAware();
  }

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_OWNDC | CS_DBLCLKS;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hInstance;
  wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(1));
  if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kWindowClass;
  RegisterClassExW(&wc);

  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  int winW = std::min(1180, (int)(work.right - work.left) - 40);
  int winH = std::min(820, (int)(work.bottom - work.top) - 40);
  g.hwnd = CreateWindowExW(0, kWindowClass, kAppName,
                           WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                           CW_USEDEFAULT, CW_USEDEFAULT, winW, winH, nullptr,
                           BuildMenu(), hInstance, nullptr);
  if (!g.hwnd) return 1;

  std::string err;
  if (!CreateGLContext(g.hwnd, err) || !InitRenderer(err)) {
    MessageBoxW(g.hwnd, Utf8ToWide(err).c_str(), kAppName,
                MB_OK | MB_ICONERROR);
    return 1;
  }

  RECT client;
  GetClientRect(g.hwnd, &client);
  g.width = client.right;
  g.height = client.bottom;
  FrameModel();
  BuildGrid();
  UpdateTitle();
  UpdateStatus();
  ShowWindow(g.hwnd, nCmdShow);
  UpdateWindow(g.hwnd);
  SetFocus(g.hwnd);
  if (!fileArg.empty()) StartLoad(fileArg);

  QueryPerformanceCounter(&g.lastTick);
  MSG msg{};
  bool running = true;
  while (running) {
    bool animating = g.playing && g.animIndex >= 0;
    if (!animating && !g.dirty && !g.loading) {
      // Idle: block until a message arrives. Near-zero CPU when static.
      if (GetMessageW(&msg, nullptr, 0, 0) <= 0) break;
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
      QueryPerformanceCounter(&g.lastTick);
      continue;
    }
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) { running = false; break; }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    if (!running) break;

    LARGE_INTEGER now, freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    double dt = (double)(now.QuadPart - g.lastTick.QuadPart) / freq.QuadPart;
    g.lastTick = now;
    if (animating) {
      g.animTime += std::min(dt, 0.1);
      g.dirty = true;
      double t = NowSeconds();
      if (t - g.lastStatusUpdate > 0.25) {
        g.lastStatusUpdate = t;
        UpdateStatus();
      }
    }
    if (g.dirty) {
      Render();
      g.dirty = false;
    } else if (g.loading) {
      Sleep(10);
    }
  }

  FreeGpuModel();
  if (g.glrc) {
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(g.glrc);
  }
  if (mutex) CloseHandle(mutex);
  return 0;
}
