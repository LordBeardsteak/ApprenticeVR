// TFU-VR shared types. Everything spatial is in "RUF" space: x=right, y=up, z=forward (left-handed, like D3D).
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#define TFUVR_BUILD 40
#define TFUVR_VERSION "0.1.0"
struct V3 { float x=0,y=0,z=0; };
static inline V3 operator+(V3 a,V3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
static inline V3 operator-(V3 a,V3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
static inline V3 operator*(V3 a,float s){return {a.x*s,a.y*s,a.z*s};}
static inline float dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static inline V3 cross(V3 a,V3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static inline float len(V3 a){return sqrtf(dot(a,a));}
static inline V3 norm(V3 a){float l=len(a);return l>1e-8f?a*(1/l):V3{0,0,1};}
static inline float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
struct Q4 { float x=0,y=0,z=0,w=1; };
static inline Q4 operator*(Q4 a,Q4 b){return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};}
static inline Q4 conj(Q4 q){return {-q.x,-q.y,-q.z,q.w};}
static inline Q4 qnorm(Q4 q){float l=sqrtf(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);if(l<1e-8f)return {};return {q.x/l,q.y/l,q.z/l,q.w/l};}
static inline V3 rot(Q4 q,V3 v){V3 u{q.x,q.y,q.z};V3 t=cross(u,v)*2.f;return v+t*q.w+cross(u,t);}
static inline Q4 axisAngle(V3 a,float r){a=norm(a);float s=sinf(r/2);return {a.x*s,a.y*s,a.z*s,cosf(r/2)};}
// quaternion whose rotated axes are r,u,f (orthonormal, left-handed numeric basis r x u = f)
static inline Q4 fromAxes(V3 r,V3 u,V3 f){float t=r.x+u.y+f.z;Q4 q;
 if(t>0){float s=sqrtf(t+1)*2;q={(u.z-f.y)/s,(f.x-r.z)/s,(r.y-u.x)/s,s/4};}
 else if(r.x>u.y&&r.x>f.z){float s=sqrtf(1+r.x-u.y-f.z)*2;q={s/4,(r.y+u.x)/s,(f.x+r.z)/s,(u.z-f.y)/s};}
 else if(u.y>f.z){float s=sqrtf(1+u.y-r.x-f.z)*2;q={(r.y+u.x)/s,s/4,(u.z+f.y)/s,(f.x-r.z)/s};}
 else{float s=sqrtf(1+f.z-r.x-u.y)*2;q={(f.x+r.z)/s,(u.z+f.y)/s,s/4,(r.y-u.x)/s};}
 return qnorm(q);}
static inline Q4 lookDir(V3 f,V3 upHint){f=norm(f);V3 r=cross(upHint,f);if(len(r)<1e-4f)r=cross(V3{0,0,1},f);r=norm(r);return fromAxes(r,cross(f,r),f);}
static inline Q4 slerp(Q4 a,Q4 b,float t){float d=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;if(d<0){b={-b.x,-b.y,-b.z,-b.w};}return qnorm({a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t});}
struct Pose { V3 p; Q4 q; };
// Maps RUF playspace -> game world. hand=+1 left-handed world, -1 right-handed (right axis mirrored).
struct Base { V3 origin; float yaw=0; float scale=1; float hand=1;
 V3 dir(V3 v)const{float s=sinf(yaw),c=cosf(yaw);V3 F{s,0,c},R{c*hand,0,-s*hand};return R*v.x+V3{0,1,0}*v.y+F*v.z;}
 V3 pos(V3 v)const{return origin+dir(v)*scale;} };
typedef double M4[4][4];
static inline bool inv4(const M4 m,M4 o){double a[4][8];for(int i=0;i<4;i++)for(int j=0;j<4;j++){a[i][j]=m[i][j];a[i][j+4]=i==j;}
 for(int c=0;c<4;c++){int p=c;for(int r=c+1;r<4;r++)if(fabs(a[r][c])>fabs(a[p][c]))p=r;if(fabs(a[p][c])<1e-14)return false;
  if(p!=c)for(int k=0;k<8;k++){double t=a[c][k];a[c][k]=a[p][k];a[p][k]=t;}
  double d=1/a[c][c];for(int k=0;k<8;k++)a[c][k]*=d;for(int r=0;r<4;r++)if(r!=c){double f=a[r][c];if(f)for(int k=0;k<8;k++)a[r][k]-=f*a[c][k];}}
 for(int i=0;i<4;i++)for(int j=0;j<4;j++)o[i][j]=a[i][j+4];return true;}
static inline void mul4(const M4 a,const M4 b,M4 o){for(int i=0;i<4;i++)for(int j=0;j<4;j++){double s=0;for(int k=0;k<4;k++)s+=a[i][k]*b[k][j];o[i][j]=s;}}
struct Fov { float l=-1,r=1,u=1,d=-1; }; // tangents
// What the engine's world->projection registers (clip = M * p, one row per register) say about its camera.
struct EngineCam { V3 pos,r,u,f; float sx=1,sy=1,A=1,B=0; bool ok=false; };
static inline EngineCam decodeVP(const float*m){EngineCam c;V3 r0{m[0],m[1],m[2]},r1{m[4],m[5],m[6]},r2{m[8],m[9],m[10]},r3{m[12],m[13],m[14]};
 float lf=len(r3);if(!(lf>0.9f&&lf<1.1f))return c;                     // clip.w must be view depth: perspective, unit scale
 c.f=norm(r3);c.sx=len(r0);c.sy=len(r1);if(!(c.sx>0.05f&&c.sx<50&&c.sy>0.05f&&c.sy<50))return c;
 c.r=norm(r0);c.u=norm(r1);if(fabsf(dot(c.r,c.u))>0.02f||fabsf(dot(c.r,c.f))>0.02f||fabsf(dot(c.u,c.f))>0.02f)return c;
 c.A=dot(r2,c.f);c.B=m[11]-c.A*m[15];
 c.pos=c.r*(-m[3]/c.sx)+c.u*(-m[7]/c.sy)+c.f*(-m[15]);c.ok=true;return c;}
// Sparks and smoke that hang on an object are given to the graphics card in that object's own axes, with a camera matrix that has the object's place and
// turn built in. Seen from there the real camera m looks like camera c. This carries a point or direction of the world into those axes.
static inline V3 intoAxes(const EngineCam&m,const EngineCam&c,V3 v){return c.r*dot(v,m.r)+c.u*dot(v,m.u)+c.f*dot(v,m.f);}
static inline V3 intoPlace(const EngineCam&m,const EngineCam&c,V3 p){return c.pos+intoAxes(m,c,p-m.pos);}
static inline bool sameAxes(const EngineCam&m,const EngineCam&c){return dot(m.r,c.r)>.99999f&&dot(m.u,c.u)>.99999f&&dot(m.f,c.f)>.99999f;}
static inline void eyeVP(V3 pos,V3 r,V3 u,V3 f,Fov v,float A,float B,M4 o){
 double sx=2/(v.r-v.l),ox=-(v.r+v.l)/(v.r-v.l),sy=2/(v.u-v.d),oy=-(v.u+v.d)/(v.u-v.d);
 V3 x=r*(float)sx+f*(float)ox,y=u*(float)sy+f*(float)oy;double e[3]={pos.x,pos.y,pos.z};
 double R[4][3]={{x.x,x.y,x.z},{y.x,y.y,y.z},{A*f.x,A*f.y,A*f.z},{f.x,f.y,f.z}};
 for(int i=0;i<4;i++){double t=0;for(int k=0;k<3;k++){o[i][k]=R[i][k];t-=R[i][k]*e[k];}o[i][3]=t+(i==2?B:0);}}
void logf(const char*fmt,...);
