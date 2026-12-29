THE FORCE UNLEASHED VR - BUILD 35 (0.1.0 release candidate)

FILES      d3d9.dll next to SWTFU.exe, and this tfuvr folder. tfuvr\hands holds the arms (arms.bin for Starkiller, vader.bin for Darth Vader) and their pictures; without it there are simply no hands.
           To repaint them: copy arms_template.png in tfuvr\hands, name the copy arms.png, paint on it. The mod uses it from the next start. The same goes for vader_template.png and vader.png. It follows your own UV layout.
GO BACK    Copy tfuvr\old\d3d9_build34.dll over d3d9.dll, and tfuvr\old\tfuvr_build34.lua over tfuvr\tfuvr.lua.
REMOVE     Delete d3d9.dll. The game is then exactly as before.
START      Headset connected first, then start the game from Steam.
           Leave the launcher's options alone: the mod sets the picture size and controller mode itself.
           Picture height can be changed in the VR menu (System), then restart the game.

CONTROLS
  Right hand          lightsaber: swing to cut. Standing still with the blade held across your body: block. Both hands on the hilt: always blocks while you stand still, however you hold the blade
  Left grip           force grip: point and hold. Turn your hand to turn the object. Let go in motion to throw.
     + left trigger         brings it closer, the further you pull the faster
     + left stick forward   moves it away
  Left grip on the hilt      second hand on the saber
  Left Y (hold)       force lightning
  Left X              force push. Hold for a charged push. A fast push with the left hand also works.
  Left hand drawn back beside the left shoulder, a quarter of a second: charges the push. Push out to let it go.
     The spot can be moved: VR menu, Force, or hold the hand there and choose "Put it where my left hand is".
  In the game's menus: left stick chooses, A accepts, B goes back
  A jump    Right trigger dash    B = X button (button prompts, combos)    Menu button = pause
  Left stick move     Right stick turn
  Both sticks clicked together      VR menu (B closes and saves)
                                   left stick up/down: move, left/right: categories or settings
                                   right stick left/right: change    A: switch, or back to the default
  Button prompts (finishing moves, saber locks, force locks) are answered by the mod.
  To press them yourself: VR menu, Combat, "Quick-time events: automatic" off. Then
    A = A    left X = B    right B = X    left Y = Y    side to side = left stick
  Left stick held in = block. Right stick: short click = blade on or off, held in = lock on

TEST 36, ABOUT 6 MINUTES
  1. Open the VR menu (both sticks clicked). Categories on the left, settings on the right. Everything readable?
  2. Prologue: cut a big Wookiee. He should fall after one to three good cuts.
  3. Grip something and hold Y: the ball of sparks should sit on it, the same in both eyes.
  4. Prologue: walk the way where the ground blinked. Still a blink?
  5. Prologue boss: when he is weak the finishing move should play to its end without you pressing anything.

NEW SLIDERS  Blade length, where the blade starts, blade colour (0 blue 1 green 2 red 3 purple 4 yellow 5 orange 6 white 7 cyan), blade glow.

tfuvr.lua holds the game logic. Saving it while the game runs reloads it.
Source code and tests: tfuvr\source.   No game code or game files are included or changed.

Menu lettering: Michroma, SIL Open Font License 1.1 (Michroma-OFL.txt).
