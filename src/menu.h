// The menu in the headset: a list of categories on the left, the settings of the chosen one on the right.
// Lettering: Michroma, an open relative of the extended Eurostile the game itself writes with.
#pragma once
#include "font.h"
#include <vector>
struct Cat{const char*name;std::vector<const char*> rows;};   // "#x" = a small heading, "@x" = something to do, anything else = the setting's key
static const std::vector<Cat>&cats(){static const std::vector<Cat> c={
 {"VIEW",{"@recenter","firstPerson","sceneFirst","hideBody","#Size","eyeHeight","worldScale","vaderTall","#Camera offset","camX","camY","camZ"}},
 {"COMFORT",{"snapTurn","noBlur","#Smoothness","smooth","smoothWorld"}},
 {"COMBAT",{"autoQte","#Attack","dmgMul","minSwing","#Defence","guard"}},
 {"LIGHTSABER",{"#Blade","bladeColor","bladeGlow","sabLength","bladeBase","hideBlade","#Weight","sabWeight","sabStrength","sabWrist","sabDamping","sabBalance","twoHandBoost"}},
 {"HILT",{"gameHilt","#Position","hiltX","hiltY","hiltZ","#Angle","hiltPitch","hiltYaw","hiltRoll"}},
 {"FORCE",{"#Aim","aimCone","ownMark","#Push","pushSpeed","blast","#Charged push","drawPush","@charge","chargeX","chargeY","chargeZ","chargeSize"}},
 {"GRIP",{"#Lift","gripLift","liftPeople","liftThings","#Movement","gripReach","gripPull","gripTurn","throwPower","#Weight","gripDelay","gripHeavy"}},
 {"HANDS",{"hands","handSize","vaderHand","handLight","handSmooth","#Right hand","handSlide","#Left hand","handX","handY","handZ","handPitch","#Arms","elbowOut","elbowUp","elbowFwd","wristBend"}},
 {"SOUND",{"saberSound","saberHum","swingSound"}},
 {"DISPLAY",{"#HUD","hideHud","hudSize","hudDist","#Effects","reflect","gripFx","pushFx","#Scenery","keepNear"}},
 {"SYSTEM",{"picHeight","fastStereo","skipIntro","lockWin","@reset"}}};return c;}
static int g_cat=0,g_row=0,g_roll=0; static bool g_inRail=true;   // which side the left stick moves in
struct Row{const char*head;Item*it;};
static std::vector<Row> rowsOf(int c){std::vector<Row> r;for(const char*k:cats()[c].rows){if(*k=='#'){r.push_back({k+1,0});continue;}for(auto&i:items())if(!strcmp(i.key,k)){r.push_back({0,&i});break;}}return r;}
static int stepRow(const std::vector<Row>&r,int at,int d){const int n=(int)r.size();for(int k=0;k<n;k++){at=(at+d+n)%n;if(r[at].it)break;}return at;}
static const int ROW=68,HEADH=52,PANE_T=150,PANE_B=976;
bool menuDraw(uint32_t*px,int w,int h){
 static HDC dc=0;static HBITMAP bm=0;static uint32_t*bits=0;static HFONT fTitle,fRow,fSmall,fHead;
 if(!dc){dc=CreateCompatibleDC(0);BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB,0,0,0,0,0};bm=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&bits,0,0);if(!bm)return false;SelectObject(dc,bm);SetBkMode(dc,TRANSPARENT);
  DWORD n=0;const HANDLE f=AddFontMemResourceEx((void*)FONT_TTF,sizeof FONT_TTF,0,&n);const char*face=f&&n?"Michroma":"Segoe UI";logf("MENU lettering: %s",face);
  auto make=[&](int size,float squeeze,int weight){HFONT a=CreateFontA(-size,0,0,0,weight,0,0,0,DEFAULT_CHARSET,OUT_TT_PRECIS,0,ANTIALIASED_QUALITY,0,face);if(squeeze>=1||!f)return a;TEXTMETRICA m;SelectObject(dc,a);GetTextMetricsA(dc,&m);HFONT b=CreateFontA(-size,(int)(m.tmAveCharWidth*squeeze+.5f),0,0,weight,0,0,0,DEFAULT_CHARSET,OUT_TT_PRECIS,0,ANTIALIASED_QUALITY,0,face);return b?b:a;};
  fTitle=make(30,1,FW_NORMAL);fRow=make(29,.76f,FW_NORMAL);fSmall=make(21,.8f,FW_NORMAL);fHead=make(19,1,FW_NORMAL);}
 std::lock_guard<std::mutex> l(g_menuMx);const COLORREF ICE=RGB(126,196,255),WHITE=RGB(240,246,252),SOFT=RGB(196,208,224),DIM=RGB(130,146,168);
 auto wash=[&](int x,int y,int X,int Y,COLORREF a,COLORREF b){GdiFlush();for(int i=x<0?0:x;i<X&&i<w;i++){const float t=(float)(i-x)/(X-x);auto m=[&](int s){return (uint32_t)(((a>>s)&255)*(1-t)+((b>>s)&255)*t);};const uint32_t c=m(0)<<16|m(8)<<8|m(16);for(int j=y<0?0:y;j<Y&&j<h;j++)bits[j*w+i]=c;}};
 auto box=[&](int x,int y,int X,int Y,COLORREF c){wash(x,y,X,Y,c,c);};
 auto text=[&](int x,int y,const char*s,COLORREF c,HFONT f,int side=0){SelectObject(dc,f);SetTextColor(dc,c);SIZE z;GetTextExtentPoint32A(dc,s,(int)strlen(s),&z);TextOutA(dc,side==1?x-(int)z.cx:x,y-(int)(z.cy*.62f),s,(int)strlen(s));return (int)z.cx;};   // y = middle of the line
 GdiFlush();for(int j=0;j<h;j++){const float t=(float)j/h;const uint32_t c=(uint32_t)(13-6*t)<<16|(uint32_t)(18-8*t)<<8|(uint32_t)(28-12*t);for(int i=0;i<w;i++)bits[j*w+i]=c;}
 const COLORREF BG=RGB(10,14,22),LINE=RGB(46,66,92);char t[120];
 text(48,54,"THE FORCE UNLEASHED",WHITE,fTitle);text(w-48,54,"VR",ICE,fTitle,1);wash(48,92,w-48,94,ICE,BG);
 const auto&C=cats();const int railW=342,n=(int)C.size(),rh=(PANE_B-PANE_T+40)/n;
 for(int i=0;i<n;i++){const int y=112+i*rh,m=y+rh/2;const bool s=i==g_cat;if(s){wash(48,y+4,railW,y+rh-4,g_inRail?RGB(38,88,140):RGB(24,42,64),BG);box(48,y+4,53,y+rh-4,ICE);}text(76,m,C[i].name,s?WHITE:SOFT,fSmall);}
 box(railW+10,112,railW+12,PANE_B+20,LINE);
 const auto R=rowsOf(g_cat);const int L=railW+44,E=w-48;auto high=[&](int i){return R[i].head?HEADH:ROW;};
 if(g_row>=(int)R.size()||!R[g_row].it)g_row=stepRow(R,-1,1);
 {if(g_roll>g_row)g_roll=g_row;for(;;){int y=PANE_T;for(int i=g_roll;i<=g_row;i++)y+=high(i);if(y<=PANE_B||g_roll>=g_row)break;g_roll++;}if(g_row>0&&g_roll==g_row&&R[g_row-1].head)g_roll--;if(g_roll==1&&R[0].head)g_roll=0;}
 int y=PANE_T-22,i=g_roll;for(;i<(int)R.size()&&y+high(i)<=PANE_B+8;i++){const int H=high(i),m=y+H/2;
  if(R[i].head){for(int k=0;R[i].head[k]&&k<100;k++){t[k]=(char)toupper(R[i].head[k]);t[k+1]=0;}const int tw=text(L,m+6,t,ICE,fHead);wash(L+tw+18,m+6,E,m+7,LINE,BG);y+=H;continue;}
  Item&it=*R[i].it;const bool s=i==g_row&&!g_inRail;if(s){wash(L-20,y+3,E+16,y+H-3,RGB(34,78,124),BG);box(L-20,y+3,L-16,y+H-3,ICE);}
  text(L,m,it.label,s?WHITE:SOFT,fRow);
  if(it.b){const bool on=*it.b!=0;const int a=E-62;box(a,m-14,E,m+14,on?RGB(44,104,162):RGB(30,38,52));box(on?E-27:a+3,m-11,on?E-3:a+27,m+11,on?WHITE:DIM);text(a-18,m,on?"ON":"OFF",on?WHITE:DIM,fSmall,1);}
  if(it.f){snprintf(t,sizeof t,it.step>=1?"%.0f":it.step>=.1f?"%.1f":it.step>=.01f?"%.2f":"%.3f",*it.f);text(E,m,t,WHITE,fRow,1);const int b=E-116,a=b-190,k=a+(int)((b-a)*(*it.f-it.lo)/(it.hi-it.lo)),d=a+(int)((b-a)*(it.def-it.lo)/(it.hi-it.lo));
   box(a,m-2,b,m+2,RGB(44,56,76));box(d-1,m-8,d+1,m+8,DIM);wash(a,m-2,k,m+2,RGB(44,104,162),ICE);box(k-5,m-13,k+5,m+13,s?WHITE:SOFT);}
  if(it.cmd)text(E,m,"PRESS A",s?ICE:DIM,fSmall,1);
  y+=H;}
 if(g_roll>0)text(E,PANE_T-36,"MORE ABOVE",DIM,fHead,1);if(i<(int)R.size())text(E,PANE_B+18,"MORE BELOW",DIM,fHead,1);
 wash(48,h-72,w-48,h-71,LINE,BG);text(48,h-40,g_inRail?"Left stick: choose a category, right to open it":"Left stick: move, left for categories    Right stick: change    A: switch / default",SOFT,fSmall);snprintf(t,sizeof t,"B: close     " TFUVR_VERSION " / %d",TFUVR_BUILD);text(w-48,h-40,t,DIM,fSmall,1);
 GdiFlush();for(int k=0;k<w*h;k++)px[k]=bits[k]|0xff000000u;return true;}
// Where the left hand is, seen from the head: out to the left, below the eyes, behind. And how far that is from the charging spot (1 = its edge).
static V3 atShoulder(const ViewState&v){const V3 r=rot(v.head.q,{1,0,0}),R=norm(V3{r.x,0,r.z}),F{-R.z,0,R.x},d=v.h.grip[0].p-v.head.p;return {-dot(d,R),-d.y,-dot(d,F)};}
static float spot(V3 a){return len(a-V3{cfg.chargeX,cfg.chargeY,cfg.chargeZ})/cfg.chargeSize;}
void menuInput(const Hands&h,float dt){std::lock_guard<std::mutex> l(g_menuMx);static float ry=0,lx=0,rx=0,hold=0;static bool pa=false,pb=false;const int nc=(int)cats().size();
 auto R=rowsOf(g_cat);if(g_row>=(int)R.size()||!R[g_row].it)g_row=stepRow(R,-1,1);
 const bool side=fabsf(h.sx[0])>.6f&&fabsf(h.sx[0])>fabsf(h.sy[0])*1.3f;if(side){if(!lx){lx=1;g_inRail=h.sx[0]<0;if(!g_inRail&&g_roll)g_roll=0;}}else if(fabsf(h.sx[0])<.35f)lx=0;
 const bool was=g_inRail;ry-=dt;if(!side&&fabsf(h.sy[0])>.5f){if(ry<=0){const int d=h.sy[0]<0?1:-1;ry=ry<-50?.32f:.16f;if(g_inRail){g_cat=(g_cat+d+nc)%nc;g_roll=0;g_row=stepRow(rowsOf(g_cat),-1,1);}else g_row=stepRow(R,g_row,d);}}else if(fabsf(h.sy[0])<.35f)ry=-100;
 R=rowsOf(g_cat);auto&it=*R[g_row].it;float s=g_inRail?0:h.sx[1];rx-=dt;if(fabsf(s)>.4f){hold+=dt;if(rx<=0&&it.f){float k=hold>1.5f?5:1;*it.f=clampf(floorf(*it.f/it.step+.5f)*it.step+(s>0?1:-1)*it.step*k,it.lo,it.hi);rx=.06f;}else if(it.b&&rx<=0){*it.b=s>0;rx=.06f;}}else{hold=0;rx=0;}
 if(h.a&&!pa){if(was)g_inRail=false;else if(it.b)*it.b=!*it.b;else if(it.cmd==1)vrRecenter();else if(it.cmd==3){if(h.valid[0]){const V3 a=atShoulder(viewNow());cfg.chargeX=clampf(a.x,-.1f,.6f);cfg.chargeY=clampf(a.y,-.3f,.8f);cfg.chargeZ=clampf(a.z,-.4f,.4f);vrHaptic(0,.8f,.15f);logf("CHARGE spot set: %.2f left, %.2f down, %.2f behind",a.x,a.y,a.z);}}else if(it.cmd==2)for(auto&q:items()){if(q.f)*q.f=q.def;if(q.b)*q.b=q.def>.5f;}else if(it.f)*it.f=it.def;}
 {static float b=0;b-=dt;const bool on=!g_inRail&&(it.cmd==3||!strncmp(it.key,"charge",6));if(on&&it.cmd!=3&&h.valid[0]&&b<=0&&spot(atShoulder(viewNow()))<1){b=.15f;vrHaptic(0,.25f,.05f);}}   // choosing the spot: the hand feels when it is inside
 if(h.b&&!pb){g_menuOpen=false;cfgSave();}pa=h.a;pb=h.b;}
