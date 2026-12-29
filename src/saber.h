// Simulated-weight saber: the hand is a target; the saber is a rigid body pulled to it with limited force and torque.
#pragma once
#include "common.h"
#include "config.h"
struct SaberSim {
 Pose s; V3 vel,ang; bool live=false;
 // hand poses in RUF playspace. two = left hand also grips. Blade runs along +z of the saber pose.
 static Pose target(const Pose&R,const Pose&L,bool two,const Config&c){
  const float d=(float)M_PI/180;Q4 off=axisAngle({0,1,0},c.hiltYaw*d)*axisAngle({1,0,0},c.hiltPitch*d)*axisAngle({0,0,1},c.hiltRoll*d);
  Pose t;t.q=qnorm(R.q*off);
  if(two){V3 ax=R.p-L.p;float l=len(ax);V3 cur=rot(t.q,{0,0,1});
   if(l>.04f){ax=ax*(1/l);if(dot(ax,cur)<0)ax=ax*-1.f;                      // either hand may be the upper one
    float w=clampf((l-.04f)/.08f,0,1);V3 b=norm(cur*(1-w)+ax*w);V3 k=cross(cur,b);float sn=len(k),cs=dot(cur,b);
    if(sn>1e-5f)t.q=qnorm(axisAngle(k,atan2f(sn,cs))*t.q);}}
  t.p=R.p+rot(t.q,{c.hiltX,c.hiltY,c.hiltZ});return t;}
 void step(const Pose&t,bool two,float dt,const Config&c){
  if(!live||len(t.p-s.p)>1.5f){s=t;vel=ang={};live=true;return;}
  dt=clampf(dt,0,.1f);int n=(int)ceilf(dt/.002f);if(n<1)return;float h=dt/n,g=1+(two?c.twoHandBoost:0);
  float m=c.sabWeight,I=m*(c.sabBalance*c.sabBalance+.02f);
  float k=9000*c.sabStrength*g,fmax=900*c.sabStrength*g,kr=330*c.sabWrist*g,tmax=110*c.sabWrist*g;
  float cd=2*c.sabDamping*sqrtf(k*m),cr=2*c.sabDamping*sqrtf(kr*I);
  for(int i=0;i<n;i++){
   V3 F=(t.p-s.p)*k;float l=len(F);if(l>fmax)F=F*(fmax/l);
   vel=(vel+F*(h/m))*(1/(1+cd*h/m));s.p=s.p+vel*h;                          // implicit damping: stable at any slider value
   Q4 e=t.q*conj(s.q);if(e.w<0)e={-e.x,-e.y,-e.z,-e.w};V3 v{e.x,e.y,e.z};float sn=len(v);
   V3 T=sn>1e-6f?v*(2*atan2f(sn,e.w)/sn*kr):V3{};l=len(T);if(l>tmax)T=T*(tmax/l);
   ang=(ang+T*(h/I))*(1/(1+cr*h/I));float w=len(ang);if(w>1e-6f)s.q=qnorm(axisAngle(ang,w*h)*s.q);}}
};

// Takes the trembling out of a hand that is held still and lets go of it as soon as the hand moves: the faster, the less is smoothed.
// Pictures only. amount 0 = off, 1 = most.
struct Steady{Pose s;V3 v,w;bool any=false;
 Pose step(const Pose&p,float dt,float amount){
  if(!any||amount<=.001f||dt>.25f||len(p.p-s.p)>.35f){s=was=p;v=w={0,0,0};any=true;return s;}if(dt<=0)return s;
  const float low=12*powf(.04f,amount),pi2=6.2831853f;auto k=[&](float hz){return 1-expf(-pi2*hz*dt);};
  const V3 dp=(p.p-was.p)*(1/dt);Q4 c=was.q;if(c.x*p.q.x+c.y*p.q.y+c.z*p.q.z+c.w*p.q.w<0)c={-c.x,-c.y,-c.z,-c.w};const V3 dr=rot(c,V3{0,0,1})-rot(p.q,V3{0,0,1}),du=rot(c,V3{0,1,0})-rot(p.q,V3{0,1,0});
  v=v+(dp-v)*k(5);const V3 r{len(dr)/dt,len(du)/dt,0};w=w+(r-w)*k(5);
  s.p=s.p+(p.p-s.p)*k(low+38*fmaxf(0,len(v)-.02f));s.q=slerp(s.q,p.q,k(low+11*fmaxf(0,fmaxf(w.x,w.y)-.08f)));was=p;return s;}
 Pose was;
};
