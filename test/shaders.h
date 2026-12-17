// extracted from src/main_win32.cpp by script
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
uniform vec3 uCenter;
uniform float uRadius;
out float vFade;
void main() {
  float d = length(aPos.xz - uCenter.xz) / max(uRadius, 1e-6);
  vFade = clamp(1.0 - d, 0.0, 1.0);
  gl_Position = uMVP * vec4(aPos, 1.0);
}
)GLSL";
static const char* kGridFrag = R"GLSL(
#version 330 core
in float vFade;
out vec4 fragColor;
uniform vec3 uColor;
void main() { fragColor = vec4(uColor, vFade * 0.55); }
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
