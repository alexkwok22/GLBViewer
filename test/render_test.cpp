// Linux-only render harness: runs the exact shaders from main_win32.cpp
// under Xvfb+Mesa to verify rendering (the exe itself needs Windows).
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <map>
#include <utility>
#include <vector>
#include "../src/model.h"
#include "shaders.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace glbv;
typedef unsigned int GLenum; typedef unsigned int GLuint; typedef int GLint;
typedef int GLsizei; typedef float GLfloat; typedef unsigned char GLboolean;
typedef char GLchar; typedef ptrdiff_t GLsizeiptr; typedef ptrdiff_t GLintptr;
#define GL_TRIANGLES 0x0004
#define GL_LINES 0x0001
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_BLEND 0x0BE2
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_UNSIGNED_BYTE 0x1401
#define GL_BYTE 0x1400
#define GL_UNSIGNED_INT 0x1405
#define GL_FLOAT 0x1406
#define GL_RGBA 0x1908
#define GL_RGB 0x1907
#define GL_RED 0x1903
#define GL_RG 0x8227
#define GL_R8 0x8229
#define GL_RG8 0x822B
#define GL_RGB8 0x8051
#define GL_RGBA8 0x8058
#define GL_SRGB8 0x8C41
#define GL_SRGB8_ALPHA8 0x8C43
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_BUFFER 0x8C2A
#define GL_RGBA32F 0x8814
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_NEAREST 0x2600
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_TEXTURE0 0x84C0
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_BACK 0x0405
#define GL_LEQUAL 0x0203
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_TRUE 1
#define GL_FALSE 0

extern "C" {
typedef struct __GLXcontextRec* GLXContext;
typedef struct __GLXFBConfigRec* GLXFBConfig;
typedef XID GLXDrawable;
GLXFBConfig* glXChooseFBConfig(Display*, int, const int*, int*);
XVisualInfo* glXGetVisualFromFBConfig(Display*, GLXFBConfig);
GLXContext glXCreateContextAttribsARB(Display*, GLXFBConfig, GLXContext, int, const int*);
int glXMakeCurrent(Display*, GLXDrawable, GLXContext);
void glXSwapBuffers(Display*, GLXDrawable);
void* glXGetProcAddress(const unsigned char*);
const char* glGetString(GLenum);
void glViewport(int,int,int,int);
void glClearColor(float,float,float,float);
void glClear(unsigned int);
void glEnable(GLenum); void glDisable(GLenum);
void glDepthMask(GLboolean); void glDepthFunc(GLenum);
void glBlendFunc(GLenum,GLenum); void glCullFace(GLenum);
void glGenTextures(int,GLuint*); void glBindTexture(GLenum,GLuint);
void glTexParameteri(GLenum,GLenum,GLint);
void glTexImage2D(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
void glPixelStorei(GLenum,GLint);
void glDrawArrays(GLenum,GLint,GLsizei);
void glDrawElements(GLenum,GLsizei,GLenum,const void*);
void glReadPixels(int,int,int,int,GLenum,GLenum,void*);
void glFinish();
GLenum glGetError();
}
#define GL_VERSION 0x1F02
#define GL_RENDERER 0x1F01
#define GLX_RGBA_TYPE 0x8014
#define GLX_RENDER_TYPE 0x8011
#define GLX_DRAWABLE_TYPE 0x8010
#define GLX_WINDOW_BIT 0x0001
#define GLX_DOUBLEBUFFER 5
#define GLX_RED_SIZE 8
#define GLX_GREEN_SIZE 9
#define GLX_BLUE_SIZE 10
#define GLX_ALPHA_SIZE 11
#define GLX_DEPTH_SIZE 12
#define GLX_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define GLX_CONTEXT_MINOR_VERSION_ARB 0x2092
#define GLX_CONTEXT_PROFILE_MASK_ARB 0x9126
#define GLX_CONTEXT_CORE_PROFILE_BIT_ARB 0x1
#define None 0L

#define DCL(ret,name,...) typedef ret (*PFN_##name)(__VA_ARGS__); static PFN_##name name##_
DCL(void,glGenBuffers,GLsizei,GLuint*);
DCL(void,glBindBuffer,GLenum,GLuint);
DCL(void,glBufferData,GLenum,GLsizeiptr,const void*,GLenum);
DCL(void,glBufferSubData,GLenum,GLintptr,GLsizeiptr,const void*);
DCL(void,glGenVertexArrays,GLsizei,GLuint*);
DCL(void,glBindVertexArray,GLuint);
DCL(void,glVertexAttribPointer,GLuint,GLint,GLenum,GLboolean,GLsizei,const void*);
DCL(void,glEnableVertexAttribArray,GLuint);
DCL(GLuint,glCreateShader,GLenum);
DCL(void,glShaderSource,GLuint,GLsizei,const GLchar* const*,const GLint*);
DCL(void,glCompileShader,GLuint);
DCL(void,glGetShaderiv,GLuint,GLenum,GLint*);
DCL(void,glGetShaderInfoLog,GLuint,GLsizei,GLsizei*,GLchar*);
DCL(GLuint,glCreateProgram);
DCL(void,glAttachShader,GLuint,GLuint);
DCL(void,glLinkProgram,GLuint);
DCL(void,glGetProgramiv,GLuint,GLenum,GLint*);
DCL(void,glGetProgramInfoLog,GLuint,GLsizei,GLsizei*,GLchar*);
DCL(void,glUseProgram,GLuint);
DCL(GLint,glGetUniformLocation,GLuint,const GLchar*);
DCL(void,glUniform1i,GLint,GLint);
DCL(void,glUniform1f,GLint,GLfloat);
DCL(void,glUniform2f,GLint,GLfloat,GLfloat);
DCL(void,glUniform3f,GLint,GLfloat,GLfloat,GLfloat);
DCL(void,glUniform4f,GLint,GLfloat,GLfloat,GLfloat,GLfloat);
DCL(void,glUniformMatrix4fv,GLint,GLsizei,GLboolean,const GLfloat*);
DCL(void,glUniformMatrix3fv,GLint,GLsizei,GLboolean,const GLfloat*);
DCL(void,glActiveTexture,GLenum);
DCL(void,glGenerateMipmap,GLenum);
DCL(void,glTexBuffer,GLenum,GLenum,GLuint);
#define LOAD(name) name##_=(PFN_##name)glXGetProcAddress((const unsigned char*)#name); if(!name##_){printf("missing %s\n",#name);return 1;}

static GLuint CompileProgram(const char* vs, const char* fs) {
  auto comp=[&](GLenum t,const char* s)->GLuint{
    GLuint sh=glCreateShader_(t); glShaderSource_(sh,1,&s,nullptr); glCompileShader_(sh);
    GLint ok=0; glGetShaderiv_(sh,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[4096]={};glGetShaderInfoLog_(sh,4096,nullptr,log);printf("shader error: %s\n",log);exit(1);}
    return sh;};
  GLuint prog=glCreateProgram_();
  glAttachShader_(prog,comp(GL_VERTEX_SHADER,vs));
  glAttachShader_(prog,comp(GL_FRAGMENT_SHADER,fs));
  glLinkProgram_(prog);
  GLint ok=0; glGetProgramiv_(prog,GL_LINK_STATUS,&ok);
  if(!ok){char log[4096]={};glGetProgramInfoLog_(prog,4096,nullptr,log);printf("link error: %s\n",log);exit(1);}
  return prog;
}
static GLint U(GLuint p,const char* n){return glGetUniformLocation_(p,n);}

int main(int argc,char**argv){
  if(argc<3){printf("usage: render_test model.glb out.png [time] [yaw] [pitch]\n");return 2;}
  float animT=argc>3?atof(argv[3]):0.5f;
  float yaw=argc>4?atof(argv[4]):0.6f;
  float pitch=argc>5?atof(argv[5]):0.35f;
  Display* dpy=XOpenDisplay(nullptr);
  if(!dpy){printf("no display\n");return 1;}
  int attribs[]={GLX_DOUBLEBUFFER,True,GLX_RED_SIZE,8,GLX_GREEN_SIZE,8,
    GLX_BLUE_SIZE,8,GLX_DEPTH_SIZE,24,0};
  int n=0; GLXFBConfig* fbc=glXChooseFBConfig(dpy,DefaultScreen(dpy),attribs,&n);
  if(!fbc||!n){printf("no fbconfig\n");return 1;}
  XVisualInfo* vi=glXGetVisualFromFBConfig(dpy,fbc[0]);
  XSetWindowAttributes swa{}; swa.colormap=XCreateColormap(dpy,RootWindow(dpy,vi->screen),vi->visual,AllocNone);
  const int W=900,H=700;
  Window win=XCreateWindow(dpy,RootWindow(dpy,vi->screen),0,0,W,H,0,vi->depth,InputOutput,vi->visual,CWColormap,&swa);
  XMapWindow(dpy,win);
  int ctxAttribs[]={GLX_CONTEXT_MAJOR_VERSION_ARB,3,GLX_CONTEXT_MINOR_VERSION_ARB,3,
    GLX_CONTEXT_PROFILE_MASK_ARB,GLX_CONTEXT_CORE_PROFILE_BIT_ARB,0};
  GLXContext ctx=glXCreateContextAttribsARB(dpy,fbc[0],nullptr,True,ctxAttribs);
  if(!ctx){printf("no gl3.3 ctx\n");return 1;}
  glXMakeCurrent(dpy,win,ctx);
  printf("GL %s | %s\n",glGetString(GL_VERSION),glGetString(GL_RENDERER));
  LOAD(glGenBuffers);LOAD(glBindBuffer);LOAD(glBufferData);LOAD(glBufferSubData);
  LOAD(glGenVertexArrays);LOAD(glBindVertexArray);LOAD(glVertexAttribPointer);
  LOAD(glEnableVertexAttribArray);LOAD(glCreateShader);LOAD(glShaderSource);
  LOAD(glCompileShader);LOAD(glGetShaderiv);LOAD(glGetShaderInfoLog);
  LOAD(glCreateProgram);LOAD(glAttachShader);LOAD(glLinkProgram);
  LOAD(glGetProgramiv);LOAD(glGetProgramInfoLog);LOAD(glUseProgram);
  LOAD(glGetUniformLocation);LOAD(glUniform1i);LOAD(glUniform1f);LOAD(glUniform2f);
  LOAD(glUniform3f);LOAD(glUniform4f);LOAD(glUniformMatrix4fv);
  LOAD(glUniformMatrix3fv);LOAD(glActiveTexture);LOAD(glGenerateMipmap);LOAD(glTexBuffer);

  LoadOptions opts; opts.decodeImages=true;
  LoadResult r=LoadModel(argv[1],opts);
  if(!r.ok){printf("load fail: %s\n",r.error.c_str());return 1;}
  Model& m=r.model;
  printf("%s",ModelInfoText(m,argv[1]).c_str());

  GLuint prog=CompileProgram(kMeshVert,kMeshFrag);
  GLuint bgProg=CompileProgram(kBgVert,kBgFrag);
  CompileProgram(kOverlayVert,kOverlayFrag);
  CompileProgram(kLineVert,kLineFrag);
  printf("overlay+line shaders compile OK\n");
  // white texture
  GLuint white=0; glGenTextures(1,&white); glBindTexture(GL_TEXTURE_2D,white);
  unsigned char wp[4]={255,255,255,255};
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,wp);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  // textures
  std::map<std::pair<int,bool>,GLuint> texMap;
  auto uploadTex=[&](int image,bool srgb,const Texture& td)->GLuint{
    auto key=std::make_pair(image,srgb);
    auto it=texMap.find(key); if(it!=texMap.end()) return it->second;
    GLuint t=0;
    if(image>=0&&image<(int)m.images.size()&&!m.images[image].pixels.empty()){
      const Image& im=m.images[image];
      glGenTextures(1,&t); glBindTexture(GL_TEXTURE_2D,t);
      glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,td.wrapS);
      glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,td.wrapT);
      glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
      glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
      GLenum sf=im.components==1?GL_RED:im.components==2?GL_RG:im.components==3?GL_RGB:GL_RGBA;
      GLenum inf=srgb?(im.components==4?GL_SRGB8_ALPHA8:GL_SRGB8)
        :(im.components==1?GL_R8:im.components==2?GL_RG8:im.components==3?GL_RGB8:GL_RGBA8);
      glPixelStorei(GL_UNPACK_ALIGNMENT,1);
      glTexImage2D(GL_TEXTURE_2D,0,inf,im.width,im.height,0,sf,GL_UNSIGNED_BYTE,im.pixels.data());
      glGenerateMipmap_(GL_TEXTURE_2D);
    }
    texMap[key]=t; return t;
  };
  for(auto& mat:m.materials){
    struct Ref{const TexRef* r;bool s;};
    Ref refs[]={{&mat.baseColorTex,true},{&mat.metallicRoughnessTex,false},
      {&mat.normalTex,false},{&mat.occlusionTex,false},{&mat.emissiveTex,true}};
    for(auto& rf:refs) if(rf.r->texture>=0&&rf.r->texture<(int)m.textures.size())
      uploadTex(m.textures[rf.r->texture].image,rf.s,m.textures[rf.r->texture]);
  }
  // geometry
  struct GP{GLuint vao=0;GLsizei count=0;GLenum mode=4;bool indexed=false;};
  std::vector<std::vector<GP>> gpu(m.meshes.size());
  for(size_t mi=0;mi<m.meshes.size();mi++){
    gpu[mi].resize(m.meshes[mi].primitives.size());
    for(size_t pi=0;pi<m.meshes[mi].primitives.size();pi++){
      Primitive& prim=m.meshes[mi].primitives[pi]; GP& gp=gpu[mi][pi];
      GLuint vbo=0,ebo=0;
      glGenVertexArrays_(1,&gp.vao); glGenBuffers_(1,&vbo);
      glBindVertexArray_(gp.vao); glBindBuffer_(GL_ARRAY_BUFFER,vbo);
      glBufferData_(GL_ARRAY_BUFFER,prim.vertices.size()*sizeof(Vertex),prim.vertices.data(),GL_STATIC_DRAW);
      auto at=[&](GLuint loc,GLint sz,GLenum ty,GLboolean norm,size_t off){
        glVertexAttribPointer_(loc,sz,ty,norm,sizeof(Vertex),(const void*)off);
        glEnableVertexAttribArray_(loc);};
      at(0,3,GL_FLOAT,GL_FALSE,offsetof(Vertex,pos));
      at(1,3,GL_FLOAT,GL_FALSE,offsetof(Vertex,normal));
      at(2,2,GL_FLOAT,GL_FALSE,offsetof(Vertex,uv0));
      at(3,2,GL_FLOAT,GL_FALSE,offsetof(Vertex,uv1));
      at(4,4,GL_UNSIGNED_BYTE,GL_TRUE,offsetof(Vertex,color));
      at(5,4,GL_BYTE,GL_TRUE,offsetof(Vertex,tangent));
      at(6,4,GL_UNSIGNED_BYTE,GL_FALSE,offsetof(Vertex,joints));
      at(7,4,GL_UNSIGNED_BYTE,GL_TRUE,offsetof(Vertex,weights));
      if(!prim.indices.empty()){
        glGenBuffers_(1,&ebo); glBindBuffer_(GL_ELEMENT_ARRAY_BUFFER,ebo);
        glBufferData_(GL_ELEMENT_ARRAY_BUFFER,prim.indices.size()*4,prim.indices.data(),GL_STATIC_DRAW);
        gp.count=prim.indices.size(); gp.indexed=true;
      } else gp.count=prim.vertices.size();
      gp.mode=prim.mode;
      glBindVertexArray_(0);
    }
  }
  // skins
  std::vector<Mat4> world;
  int animIndex=m.animations.empty()?-1:0;
  EvaluateWorldMatrices(m,animIndex,animT,world);
  std::vector<GLuint> skinTex(m.skins.size(),0);
  for(size_t i=0;i<m.skins.size();i++){
    std::vector<Mat4> jm; ComputeJointMatrices(m,m.skins[i],world,jm);
    GLuint buf=0; glGenBuffers_(1,&buf); glBindBuffer_(GL_TEXTURE_BUFFER,buf);
    glBufferData_(GL_TEXTURE_BUFFER,std::max<size_t>(jm.size(),1)*sizeof(Mat4),jm.data(),GL_DYNAMIC_DRAW);
    glGenTextures(1,&skinTex[i]); glBindTexture(GL_TEXTURE_BUFFER,skinTex[i]);
    glTexBuffer_(GL_TEXTURE_BUFFER,GL_RGBA32F,buf);
  }
  GLuint dummyJointTex=0;
  { GLuint buf=0; Mat4 id=Mat4::Identity();
    glGenBuffers_(1,&buf); glBindBuffer_(GL_TEXTURE_BUFFER,buf);
    glBufferData_(GL_TEXTURE_BUFFER,sizeof(Mat4),id.m,GL_STATIC_DRAW);
    glGenTextures(1,&dummyJointTex); glBindTexture(GL_TEXTURE_BUFFER,dummyJointTex);
    glTexBuffer_(GL_TEXTURE_BUFFER,GL_RGBA32F,buf); }
  // camera frame
  Vec3 center=(m.bboxMin+m.bboxMax)*0.5f;
  Vec3 half=(m.bboxMax-m.bboxMin)*0.5f;
  float radius=std::max(Length(half),0.001f);
  float dist=radius/std::tan(0.7853981f*0.5f)*1.15f;
  Vec3 dir{std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)};
  Vec3 eye=center+dir*dist;
  Mat4 proj=Mat4::Perspective(0.7853981f,(float)W/H,dist/1000.0f,dist+radius*30+10);
  Mat4 view=Mat4::LookAt(eye,center,Vec3{0,1,0});
  Mat4 vp=proj*view;

  glViewport(0,0,W,H);
  glClearColor(0.1f,0.11f,0.13f,1);
  glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  // bg
  glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE);
  glUseProgram_(bgProg);
  glUniform1i_(U(bgProg,"uMode"),0);
  glUniform2f_(U(bgProg,"uResolution"),W,H);
  {
    GLuint vao=0,vbo=0; float tri[]={-1,-1,3,-1,-1,3};
    glGenVertexArrays_(1,&vao); glGenBuffers_(1,&vbo);
    glBindVertexArray_(vao); glBindBuffer_(GL_ARRAY_BUFFER,vbo);
    glBufferData_(GL_ARRAY_BUFFER,sizeof(tri),tri,GL_STATIC_DRAW);
    glVertexAttribPointer_(0,2,GL_FLOAT,GL_FALSE,8,nullptr);
    glEnableVertexAttribArray_(0);
    glDrawArrays(GL_TRIANGLES,0,3); glBindVertexArray_(0);
  }
  glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);

  glUseProgram_(prog);
  glUniform3f_(U(prog,"uCamPos"),eye.x,eye.y,eye.z);
  glUniform1f_(U(prog,"uExposure"),1.0f);
  // default studio lights (same as app)
  glUniform1i_(U(prog,"uLightCount"),2);
  Vec3 kd=Normalize(Vec3{-0.5f,-0.8f,-0.6f});
  glUniform4f_(U(prog,"uLightPosType[0]"),0,0,0,0);
  glUniform4f_(U(prog,"uLightColor[0]"),2.6f,2.5f,2.35f,1);
  glUniform4f_(U(prog,"uLightDirRange[0]"),kd.x,kd.y,kd.z,0);
  glUniform2f_(U(prog,"uLightCone[0]"),1,0);
  Vec3 fd=Normalize(Vec3{0.7f,-0.25f,0.5f});
  glUniform4f_(U(prog,"uLightPosType[1]"),0,0,0,0);
  glUniform4f_(U(prog,"uLightColor[1]"),0.55f,0.60f,0.70f,1);
  glUniform4f_(U(prog,"uLightDirRange[1]"),fd.x,fd.y,fd.z,0);
  glUniform2f_(U(prog,"uLightCone[1]"),1,0);

  struct Item{int node,mesh,prim,skin,alpha;};
  std::vector<Item> items;
  for(size_t ni=0;ni<m.nodes.size();ni++){
    const Node& nd=m.nodes[ni];
    if(nd.mesh<0||nd.mesh>=(int)m.meshes.size()) continue;
    for(size_t pi=0;pi<m.meshes[nd.mesh].primitives.size();pi++){
      int matIdx=m.meshes[nd.mesh].primitives[pi].material;
      int alpha=(matIdx>=0&&matIdx<(int)m.materials.size())?m.materials[matIdx].alphaMode:0;
      items.push_back({(int)ni,nd.mesh,(int)pi,nd.skin,alpha});
    }
  }
  std::stable_sort(items.begin(),items.end(),[](const Item&a,const Item&b){
    return (a.alpha==2)<(b.alpha==2);});
  static const Material kDef;
  for(auto& item:items){
    const Primitive& prim=m.meshes[item.mesh].primitives[item.prim];
    const GP& gp=gpu[item.mesh][item.prim];
    const Material& mat=(prim.material>=0&&prim.material<(int)m.materials.size())
      ?m.materials[prim.material]:kDef;
    bool skinned=item.skin>=0&&item.skin<(int)skinTex.size()&&prim.hasSkinData;
    Mat4 modelMat=skinned?Mat4::Identity():world[item.node];
    Mat4 mvp=vp*modelMat;
    glUniformMatrix4fv_(U(prog,"uMVP"),1,GL_FALSE,mvp.m);
    glUniformMatrix4fv_(U(prog,"uModel"),1,GL_FALSE,modelMat.m);
    float nm[9]; NormalMatrix(modelMat,nm);
    glUniformMatrix3fv_(U(prog,"uNormalMat"),1,GL_FALSE,nm);
    glUniform1i_(U(prog,"uSkinned"),skinned?1:0);
    glActiveTexture_(GL_TEXTURE0+8);
    glBindTexture(GL_TEXTURE_BUFFER,skinned?skinTex[item.skin]:dummyJointTex);
    glUniform1i_(U(prog,"uJoints"),8);
    glUniform4f_(U(prog,"uBaseColor"),mat.baseColor.x,mat.baseColor.y,mat.baseColor.z,mat.baseColor.w);
    glUniform1f_(U(prog,"uMetallic"),mat.metallic);
    glUniform1f_(U(prog,"uRoughness"),mat.roughness);
    glUniform3f_(U(prog,"uEmissive"),mat.emissive.x*mat.emissiveStrength,
      mat.emissive.y*mat.emissiveStrength,mat.emissive.z*mat.emissiveStrength);
    glUniform1f_(U(prog,"uAlphaCutoff"),mat.alphaCutoff);
    glUniform1i_(U(prog,"uAlphaMode"),mat.alphaMode);
    glUniform1i_(U(prog,"uUnlit"),mat.unlit?1:0);
    glUniform1i_(U(prog,"uHasTangent"),prim.hasTangent?1:0);
    glUniform1f_(U(prog,"uNormalScale"),mat.normalScale);
    glUniform1f_(U(prog,"uOcclusionStrength"),mat.occlusionStrength);
    glUniform1f_(U(prog,"uSpecularFactor"),mat.specularFactor);
    glUniform3f_(U(prog,"uSpecularColor"),mat.specularColor.x,mat.specularColor.y,mat.specularColor.z);
    int flags=0;
    auto bind=[&](const char* name,int unit,const TexRef& ref,bool srgb,int idx){
      GLuint t=0;
      if(ref.texture>=0&&ref.texture<(int)m.textures.size()){
        auto it=texMap.find(std::make_pair(m.textures[ref.texture].image,srgb));
        if(it!=texMap.end()) t=it->second;
      }
      glActiveTexture_(GL_TEXTURE0+unit);
      glBindTexture(GL_TEXTURE_2D,t?t:white);
      glUniform1i_(U(prog,name),unit);
      if(t) flags|=(1<<idx);
      char nm2[64];
      snprintf(nm2,64,"uTexCoordSel[%d]",idx); glUniform1i_(U(prog,nm2),ref.texCoord==1?1:0);
      snprintf(nm2,64,"uTexXform[%d]",idx);
      glUniform4f_(U(prog,nm2),ref.offset[0],ref.offset[1],ref.scale[0],ref.scale[1]);
      snprintf(nm2,64,"uTexRot[%d]",idx); glUniform1f_(U(prog,nm2),ref.rotation);
    };
    bind("uTexBase",0,mat.baseColorTex,true,0);
    bind("uTexMR",1,mat.metallicRoughnessTex,false,1);
    bind("uTexNormal",2,mat.normalTex,false,2);
    bind("uTexOcc",3,mat.occlusionTex,false,3);
    bind("uTexEmissive",4,mat.emissiveTex,true,4);
    glUniform1i_(U(prog,"uTexFlags"),flags);
    if(mat.doubleSided) glDisable(GL_CULL_FACE);
    else {glEnable(GL_CULL_FACE);glCullFace(GL_BACK);}
    if(mat.alphaMode==2){glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);}
    else {glDisable(GL_BLEND);glDepthMask(GL_TRUE);}
    glBindVertexArray_(gp.vao);
    if(gp.indexed) glDrawElements(gp.mode,gp.count,GL_UNSIGNED_INT,nullptr);
    else glDrawArrays(gp.mode,0,gp.count);
    glBindVertexArray_(0);
  }
  glFinish();
  std::vector<unsigned char> px((size_t)W*H*3);
  glPixelStorei(GL_PACK_ALIGNMENT,1);
  glReadPixels(0,0,W,H,GL_RGB,GL_UNSIGNED_BYTE,px.data());
  // flip + stats
  std::vector<unsigned char> flip(px.size());
  for(int y=0;y<H;y++) memcpy(&flip[(size_t)y*W*3],&px[(size_t)(H-1-y)*W*3],W*3);
  long nonBg=0; double lum=0;
  for(size_t i=0;i<(size_t)W*H;i++){
    int r=flip[i*3],g=flip[i*3+1],b=flip[i*3+2];
    lum+=(r+g+b)/3.0;
    // background gradient is dark blue-grey, roughly r<70
    if(r>80||g>95) nonBg++;
  }
  printf("items=%zu center=%.2f,%.2f,%.2f radius=%.2f dist=%.2f eye=%.2f,%.2f,%.2f glErr=0x%x\n",items.size(),center.x,center.y,center.z,radius,dist,eye.x,eye.y,eye.z,glGetError());
  printf("pixels: non-bg %.1f%%  avg-lum %.1f\n",100.0*nonBg/(W*H),lum/(W*H));
  stbi_write_png(argv[2],W,H,3,flip.data(),W*3);
  printf("wrote %s\n",argv[2]);
  glXSwapBuffers(dpy,win);
  return nonBg>1000?0:3;
}
