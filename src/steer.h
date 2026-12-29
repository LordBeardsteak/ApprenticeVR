// Left stick always walks where the player looks.
// Measured from the build 11 log (typical error 0.4 degrees): each step the game turns the body, by at most 24 degrees, towards
//    (line from the camera it had TWO steps ago to the character now) + stick angle.
// So: the game's camera is put behind the place where the character will be in two steps, and what is still off when that step
// comes is known exactly and taken out of the stick angle. The picture is still drawn from the real eyes.
#pragma once
#include "common.h"
static inline float wrapPi(float a){while(a>(float)M_PI)a-=2*(float)M_PI;while(a<-(float)M_PI)a+=2*(float)M_PI;return a;}
struct Steer {
 static constexpr float BACK=.35f, TURN=.4189f;                              // behind the character: its own radius; more only while moving away from there
 float hand=1,view=0,th=0,want=0,vel=0,speed=0,held=0,brakeT=0,rest=0,body=0,step=1/30.f; bool on=false,any=false,braking=false; V3 last;
 V3 C[4]; int nC=0,miss=0; float inj=0,used=0,basis=0,fix=0; bool walk=false;       // C[0] newest camera place; used = stick angle the coming move will take
 float stuck=0,trim=0,lastE=0; int same=0; float sum=0,worst=0; int n=0,brakes=0; float calm=0,lastWant=0;
 static V3 dir(float a){return {sinf(a),0,cosf(a)};}
 float turned(float h,float to)const{float m=TURN*clampf(step*30,.5f,2);return wrapPi(h+clampf(wrapPi(to-h),-m,m));}
 float line(V3 p,V3 c)const{V3 d=p-c;return d.x*d.x+d.z*d.z>1e-6f?atan2f(d.x,d.z):view;}
 // where the character will be after the move of this step, and which way it will face
 V3 next(float&h,int k)const{h=body;if(walk&&nC>k)h=turned(body,wrapPi(line(last,C[k])+hand*used));return last+dir(h)*(speed*step);}
 // at the end of a picture: stick angle (clockwise from forward) -> angle to give the game for the next move. Returns how much of the stick to pass on.
 float stick(float t,float viewYaw,float h,float&out){hand=h;view=viewYaw;th=t;if(!on){on=true;held=0;}want=wrapPi(view+hand*th);
  float g;V3 p=next(g,2);basis=nC>1&&len(V3{p.x-C[1].x,0,p.z-C[1].z})>.08f?line(p,C[1]):view;inj=wrapPi(hand*(want+trim-basis));fix=wrapPi(inj-th);out=inj;
  if(!braking&&rest<=0&&speed>3&&fabsf(wrapPi(want-vel))>1.9f){braking=true;brakeT=.25f;brakes++;}walk=!braking;return braking?0.f:1.f;}
 void idle(){on=false;braking=false;walk=false;inj=0;}
 // once per game step. true = slow enough to be turned on the spot: face 'want' now
 bool see(float dt,V3 feet,float facing){
  if(++miss>2)nC=0;V3 d=feet-last;last=feet;body=facing;used=inj;if(dt>0)step=clampf(dt,.01f,.07f);if(!any||dt<=0){any=true;return on;}if(len(d)>3){speed=0;nC=0;return on;}d.y=0;speed=len(d)/dt;if(speed>.05f)vel=atan2f(d.x,d.z);
  if(braking){brakeT-=dt;if(speed<2.5f||brakeT<=0){braking=false;rest=.35f;}}else rest-=dt;
  calm=fabsf(wrapPi(want-lastWant))>.12f?0:calm+dt;lastWant=want;if(!on)return false;held+=dt;
  if(held>.4f&&calm>.3f&&speed>2){float e=fabsf(wrapPi(vel-want));sum+=e;worst=fmaxf(worst,e);n++;}
  // a steady leftover error is worked off slowly
  {float e=wrapPi(want-vel);same=fabsf(e-lastE)<.05f?same+1:0;lastE=e;}
  if(calm>.12f&&speed>5&&!braking&&same>4)trim=clampf(trim+clampf(wrapPi(want-vel),-.4f,.4f)*.12f,-.6f,.6f);else if(calm<=0)trim*=.7f;
  if(speed<3)body=want;return speed<3;}
 // The game's camera for this step (height is the caller's); it counts two steps from now. Moving off, the character jumps from 2 to 8 m/s
 // within one step: going backwards it must not overtake its camera, or "forward" flips. So there the full running speed is allowed for.
 V3 camera(){miss=0;float h;V3 F=dir(view),p=next(h,1);if(walk){h=turned(h,want);p=p+dir(h)*(speed*step);}
  float go=dot(p-last,F),side=0;stuck=walk&&speed<.5f?stuck+step:0;V3 R=dir(view+1.5708f);side=dot(p-last,R);float w=walk?cosf(wrapPi(want-view)):0;
  float back=BACK+(walk&&stuck<.3f?.3f*clampf(1.2f-w,0,1):0)+(w<0&&stuck<.3f?fmaxf(-go,-w*8.3f*2*step):fmaxf(0,-go));V3 c=last+R*side-F*back;
  for(int i=3;i>0;i--)C[i]=C[i-1];C[0]=c;if(nC<4)nC++;return c;}
};
// X: tap twice = push, keep the second tap held = charged push
struct TwoTap { float since=9,min=0; bool was=false,on=false;
 bool step(bool x,float dt){since+=dt;min-=dt;if(x&&!was){if(since<.4f){on=true;min=.12f;since=9;}else since=0;}if(!x&&min<=0)on=false;was=x;return on;} };
