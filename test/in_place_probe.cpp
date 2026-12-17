#include "model.h"
#include <cstdio>
using namespace glbv;
int main(int c,char**v){auto r=LoadModel(v[1],{});if(!r.ok){puts(r.error.c_str());return 1;}
auto&m=r.model; auto&sk=m.skins[0]; std::printf("joints:");for(int j:sk.joints)std::printf(" %d",j);puts("");
for(size_t a=0;a<m.animations.size();a++){float d=m.animations[a].duration;std::printf("%s dur=%.2f\n",m.animations[a].name.c_str(),d);
 for(int ip=0;ip<2;ip++){std::printf(" ip=%d",ip);for(int k=0;k<=4;k++){std::vector<Mat4>w;EvaluateWorldMatrices(m,a,d*k/4,w,ip);
  std::vector<Mat4>J;ComputeJointMatrices(m,sk,w,J);
  // skinned vertex centroid
  double sx=0,sz=0,sy=0;size_t n=0;for(auto&p:m.meshes[0].primitives)for(size_t i=0;i<p.vertices.size();i+=97){auto&vv=p.vertices[i];Vec3 acc{0,0,0};for(int q=0;q<4;q++){float wt=vv.weights[q]/255.f;if(wt<=0)continue;Vec3 t=TransformPoint(J[vv.joints[q]],{vv.pos[0],vv.pos[1],vv.pos[2]});acc=acc+t*wt;}sx+=acc.x;sy+=acc.y;sz+=acc.z;n++;}
  std::printf(" (%.3f,%.3f,%.3f)",sx/n,sy/n,sz/n);}puts("");}}}
