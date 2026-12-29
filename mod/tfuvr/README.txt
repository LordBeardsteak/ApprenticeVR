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
  In the game's menus: left stick chooses, A accepts, B goes back, left and right grip turn the pages
  A jump    Right trigger dash    B = X button (button prompts, combos)    Menu button, short = pause
  Left stick move     Right stick turn
  Menu button held half a second, or both sticks clicked      VR menu (B closes and saves). It opens where you look.
                                   left stick up/down: move, left/right: categories or settings
                                   right stick left/right: change    A: switch, or back to the default
  Button prompts (finishing moves, saber locks, force locks) are answered by the mod.
  They are shown in third person, and so are cutscenes (VR menu, View, "First person in cutscenes").
  To press them yourself: VR menu, Combat, "Quick-time events: automatic" off. Then
    A = A    left X = B    right B = X    left Y = Y    side to side = left stick
  Left stick held in = block. Right stick: short click = blade on or off, held in = lock on

TEST 37, ABOUT 6 MINUTES
  1. Hold the menu button for half a second. The VR menu should open in front of you.
  2. Press it shortly: the pause menu. Left and right grip should turn its pages.
  3. Prologue: hold Y at an enemy. No lightning from Darth Vader's hand.
  4. Prologue: cut the big Wookiees, also while they attack. One that gets no hurt then should fall a moment later.
  5. Prologue boss: the finishing move in third person. Take your hands off the buttons for 20 seconds. Does it go on by itself?

NEW SLIDERS  Blade length, where the blade starts, blade colour (0 blue 1 green 2 red 3 purple 4 yellow 5 orange 6 white 7 cyan), blade glow.

tfuvr.lua holds the game logic. Saving it while the game runs reloads it.
Source code and tests: tfuvr\source.   No game code or game files are included or changed.

Menu lettering: Michroma, SIL Open Font License 1.1 (Michroma-OFL.txt).
