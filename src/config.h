// Every live setting. X(key, label, default, min, max, step, group)
#pragma once
#define SETTINGS(X) \
 X(camX,"Camera left/right (m)",0,-1,1,.01f,0) X(camY,"Camera height (m)",0,-1.5f,1.5f,.01f,0) X(camZ,"Camera forward/back (m)",0,-3,3,.01f,0) \
 X(worldScale,"World scale",1,.3f,3,.01f,0) X(eyeHeight,"Eye height above feet (m)",1.7f,.5f,2.5f,.01f,0) X(vaderTall,"Darth Vader: extra height (m)",.15f,0,.4f,.01f,0) X(snapTurn,"Snap turn degrees (0 = smooth)",30,0,90,5,0) \
 X(hiltX,"Hilt left/right (m)",0,-.3f,.3f,.005f,1) X(hiltY,"Hilt up/down (m)",0,-.3f,.3f,.005f,1) X(hiltZ,"Hilt forward/back (m)",0,-.3f,.3f,.005f,1) \
 X(hiltPitch,"Hilt pitch",0,-180,180,1,1) X(hiltYaw,"Hilt yaw",0,-180,180,1,1) X(hiltRoll,"Hilt roll",0,-180,180,1,1) \
 X(sabLength,"Blade length (m)",1.05f,.5f,2,.01f,1) X(bladeBase,"Blade starts at (m from hand)",.14f,-.1f,.4f,.005f,1) X(bladeColor,"Blade colour",0,0,7,1,1) X(bladeGlow,"Blade glow",1,0,3,.05f,1) \
 X(sabWeight,"Saber weight (kg)",1.2f,.1f,6,.05f,2) X(sabStrength,"Arm strength",1,.2f,4,.05f,2) X(sabWrist,"Wrist strength",1,.2f,4,.05f,2) \
 X(sabDamping,"Damping",1,.3f,2,.05f,2) X(sabBalance,"Balance point from hand (m)",.12f,0,.5f,.01f,2) X(twoHandBoost,"Two-hand strength bonus",1,0,3,.05f,2) \
 X(dmgMul,"Saber damage",1,.1f,5,.1f,3) X(minSwing,"Slowest speed that cuts (m/s)",1,0,5,.1f,3) X(swingSound,"Swing sound from (m/s)",1.2f,.3f,6,.1f,3) \
 X(pushSpeed,"Push gesture speed (m/s)",1.8f,.5f,5,.1f,4) X(chargeY,"Charge spot: below the eyes (m)",.2f,-.3f,.8f,.01f,4) X(chargeX,"Charge spot: out to the left (m)",.3f,-.1f,.6f,.01f,4) X(chargeZ,"Charge spot: behind you (m)",.08f,-.4f,.4f,.01f,4) X(chargeSize,"Charge spot: size (m)",.15f,.05f,.4f,.01f,4) X(gripLift,"Grip: lift speed (m/s)",.6f,0,6,.05f,4) X(liftPeople,"Grip: lift height, people",.5f,0,1.5f,.05f,4) X(liftThings,"Grip: lift height, objects and droids",1,0,1.5f,.05f,4) X(gripDelay,"Grip: follow delay (s)",.2f,0,2,.02f,4) X(gripHeavy,"Grip: extra delay when heavy",1,0,3,.1f,4) X(gripPull,"Grip: pull and push speed (m/s)",3,0,12,.25f,4) X(gripReach,"Grip: hand movement multiplier",1,1,12,.25f,4) X(throwPower,"Throw strength",8,0,25,.5f,4) X(aimCone,"Hand targeting cone (deg)",18,3,60,1,4) \
 X(blast,"Blast force on objects",1,.1f,1,.05f,2) X(hudSize,"HUD size",.55f,.2f,1,.01f,5) X(hudDist,"HUD distance (m)",2.5f,.5f,10,.1f,5) \
 X(picHeight,"Picture height (after restart)",1440,1080,2160,60,5) \
 X(handSmooth,"Hand smoothing (0 = off)",.5f,0,1,.05f,6) X(handSize,"Hand size",1,.7f,1.4f,.01f,6) X(vaderHand,"Darth Vader: hand size",1.15f,.7f,1.6f,.01f,6) X(handLight,"Hand brightness",1,.1f,3,.05f,6) X(handSlide,"Right hand along the hilt (m)",0,-.15f,.15f,.005f,6) X(handX,"Left hand left/right (m)",0,-.15f,.15f,.005f,6) X(handY,"Left hand up/down (m)",0,-.15f,.15f,.005f,6) X(handZ,"Left hand forward/back (m)",0,-.15f,.15f,.005f,6) X(handPitch,"Left hand pitch",0,-90,90,1,6) X(elbowOut,"Elbows: outwards (m)",0,-.4f,.6f,.01f,6) X(elbowUp,"Elbows: up/down (m)",0,-.5f,.5f,.01f,6) X(elbowFwd,"Elbows: forward/back (m)",0,-.5f,.5f,.01f,6) X(wristBend,"Wrist: most it bends (deg)",50,0,90,1,6)
#define TOGGLES(X) X(hideBody,"Hide body",1) X(firstPerson,"First person",1) X(hands,"Show hands",1) X(hideHud,"Hide HUD",0) X(drawPush,"Charge push at the shoulder",1) X(noBlur,"Turn off blur effects",1) X(fastStereo,"Fast stereo drawing",1) X(smooth,"Smooth movement (extra pictures)",1) X(smoothWorld,"Smooth world (enemies, objects)",1) X(guard,"Raised blade blocks",1) X(hideBlade,"Hide the game's own blade",1) X(ownMark,"Own target marker, hide the game's",1) X(saberSound,"Saber sounds",1) X(saberHum,"Saber hum",1) X(gameHilt,"Use the game's own hilt",1) X(stayFirst,"First person in short scenes",1) X(keepNear,"Keep nearby scenery drawn",1) X(gripFx,"Force grip glow and waves",0) X(pushFx,"Force push glow",0) X(lockWin,"Keep the game window in place",1) X(reflect,"Floor reflections",1) X(gripTurn,"Held objects turn with hand",1) X(skipIntro,"Skip the opening logos",1)
struct Config {
#define X(k,l,d,a,b,s,g) float k=d;
 SETTINGS(X)
#undef X
#define X(k,l,d) int k=d;
 TOGGLES(X)
#undef X
};
extern Config cfg; void cfgLoad(); void cfgSave();
