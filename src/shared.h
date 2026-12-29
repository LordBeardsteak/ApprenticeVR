#pragma once
#include "common.h"
#include "config.h"
#include "saber.h"
#include <windows.h>
#include <mutex>
#include <atomic>
// ---- VR state published by the headset thread
struct Hands { Pose aim[2],grip[2]; V3 vel[2]; bool valid[2]={}; float trig[2]={},sqz[2]={},sx[2]={},sy[2]={}; bool a=0,b=0,x=0,y=0,menu=0,clk[2]={}; };
struct ViewState { Pose head,eye[2]; Fov fov[2]; Hands h; bool tracking=false; uint32_t seq=0; };
extern std::mutex g_viewMx; extern ViewState g_view; extern Pose g_recenter;      // g_recenter: yaw+position taken as "standing at the player"
void vrStart(); bool vrRunning(); bool vrTried(); void inputStats(char*,int); void vrHaptic(int hand,float amp,float sec); void vrRecenter(); void vrSwapSize(int w,int h);
ViewState viewNow();                                                             // recentred copy
struct FrameOut { HANDLE tex[2]; bool cpu; int w,h; Pose eye[2]; Fov fov[2]; bool flat; int slot; };
extern std::atomic<bool> g_shareFail; extern std::mutex g_cpuMx; extern uint32_t*g_cpuPix[2]; // backup path when textures cannot be shared
void vrSubmit(const FrameOut&);                                                  // textures are finished when this is called
// ---- camera handshake between the script tick and the renderer
struct CamReq { V3 enginePos; Base base; uint32_t id; };
void camPush(const CamReq&); extern Base g_base; extern std::atomic<bool> g_modeA;
extern float g_matchPct; extern std::atomic<uint32_t> g_frame; extern V3 g_engineEye,g_engineFwd; extern std::atomic<int> g_flat;
// ---- input / menu
extern std::atomic<bool> g_canCharge;   // the push can be charged: from its second rank on
struct QtePad{int btn=0;float lx=0;bool grip=false;uint32_t at=0,his=0,lesson=0;float rx=0,ry=0;}; extern QtePad g_qte; extern std::mutex g_qteMx; extern std::atomic<int> g_qteOn; extern std::atomic<uint32_t> g_qteAt;   // answers to quick-time events
struct PadOut { WORD btn=0; BYTE lt=0,rt=0; SHORT lx=0,ly=0,rx=0,ry=0; };
void inputInstall(); void inputUpdate(float dt); extern std::atomic<int> g_force;   // bits: 1 push 2 lightning 4 grip
extern std::atomic<bool> g_menuOpen; bool menuDraw(uint32_t*px,int w,int h); void menuInput(const Hands&h,float dt); extern std::atomic<float> g_turn;
struct SaberDraw{bool on=false;V3 weapon;int axis=2;bool flip=false;uint32_t frame=0,seq=0;}; extern SaberDraw g_saber; extern std::mutex g_saberMx; // where the game keeps its own weapon
struct ZapDraw{bool on=false;V3 to;uint32_t frame=0;}; extern ZapDraw g_zap; struct MarkDraw{V3 at;float h=0,w=0;uint32_t frame=0;}; extern MarkDraw g_mark; extern std::atomic<uint32_t> g_bodyHide,g_armSeen; extern std::atomic<int> g_armGot; extern V3 g_feet;      // lightning from the left hand to this place
void stuckWatch(); extern DWORD g_mainThread; extern std::atomic<DWORD> g_drawThread; extern std::atomic<const char*> g_stage;   // where a game that has stopped is standing
double nowMs(); Pose saberNow(const ViewState&v,bool&live);                      // the weighted saber, moved on to this very moment
extern std::atomic<float> g_periodMs;                                            // time between two headset pictures
// ---- lua
float steerStick(float angle,float&out); void steerIdle();                               // how much of the stick to pass on (0 while stopping to turn round)
extern std::atomic<float> g_fovMul; extern std::atomic<int> g_holdView; extern std::atomic<uint32_t> g_heldFrame; // wider game camera when the eyes need it; pictures to keep the last view; last step with an object in the grip
extern std::atomic<int> g_who,g_worldDraws; extern V3 g_heldPos; extern float g_heldMid; extern std::atomic<bool> g_bladeOn; extern std::atomic<uint32_t> g_personFrame,g_guardFrame; extern std::atomic<bool> g_twoHand; extern std::atomic<int> g_partCount; extern std::atomic<bool> g_newPlayer; // left hand on the saber too; pieces of the game's hilt we hold
extern std::atomic<uint32_t> g_hudGone; extern std::atomic<int> g_uiCount;                                               // interface pieces in the last picture: many = a game menu is open
void luaInstall(); void luaStats(char*out,int n);
extern char g_dir[MAX_PATH];
