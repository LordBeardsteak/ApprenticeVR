# ApprenticeVR

A free VR mod for the PC version of *Star Wars: The Force Unleashed – Ultimate Sith Edition* (Steam): real stereo 3D, head tracking, and motion controls for the lightsaber and the Force.

**Version 0.1.0, an early release.** It is playable, but it has had little testing so far. Expect rough edges.

## What it does

- First person in true stereo, with full head tracking
- Two animated arms that follow your controllers, with fingers that close round the hilt and open for the Force
- Darth Vader's gloves, red blade and extra height in the prologue
- A lightsaber in your right hand: swing it to cut, put your left hand on the hilt for a two-handed grip, switch the blade on and off
- The game's own lightsaber sounds for ignition, hum, swings and hits
- Force grip by pointing: lift, turn, pull, push away and throw objects, droids and people
- Force push with a button or a real push of the hand, charged by drawing the hand back to your left shoulder, and lightning from your left hand
- Blocking by holding the blade across your body
- Extra in-between pictures for smooth movement, while the game itself keeps running at its own 30 steps a second
- Quick-time events (finishing moves, saber and Force locks) answered automatically, or by hand if you prefer
- A VR menu with live settings in categories: camera, saber weight and position, blade colour and length, grip strength, sounds and more

## What you need

- *Star Wars: The Force Unleashed – Ultimate Sith Edition* from Steam, on Windows
- A PC VR headset with a working OpenXR runtime that supports 32-bit programs

Tested only with a Quest 3 through Virtual Desktop. Other headsets may work, but nobody has tried them yet.

## Install

1. Download `ApprenticeVR-0.1.0.zip` from the Releases page.
2. In Steam, right-click the game, then *Manage* > *Browse local files*.
3. Extract the zip there, so that `d3d9.dll` lies next to `SWTFU.exe`.
4. Connect your headset, then start the game from Steam.

To remove the mod, delete `d3d9.dll` and the `tfuvr` folder. No game file is changed.

## Controls

| Input | What it does |
|---|---|
| Right hand | Lightsaber: swing to cut |
| Blade held across your body | Block (standing still) |
| Left grip on the hilt | Second hand on the saber. Always blocks while you stand still, however you hold the blade |
| Right stick, short click | Blade on or off |
| Right stick, held in | Lock on |
| Left grip | Force grip: point and hold. Turn your hand to turn the object, let go in motion to throw |
| Left trigger while gripping | Bring it closer |
| Left stick forward while gripping | Move it away |
| Left X, or a fast push with the left hand | Force push. Hold X to charge |
| Left hand held beside the left shoulder | Charges the push. Push out to let it go |
| Left Y, held | Force lightning |
| Right trigger | Dash |
| A | Jump |
| B | The X button, for on-screen prompts |
| Left stick, held in | Block |
| Left and right grip in the game's menus | Previous and next page |
| Menu button, short press | Pause |
| Menu button held, or both sticks clicked | VR menu (left stick moves, right stick changes) |

## Known limits

- The target marker can also appear on fixed things that the game does not let you lift.
- Blaster bolts are blocked by the game itself. The angle of your blade does not steer them.
- People you hold turn with your hand in the picture only. Their shadow stays upright.
- Sparks, smoke and blaster bolts still move at 30 steps a second.
- Shadows, trees and distant scenery can flicker in places, mostly in the prologue. Things can pop in and out at the far right edge of the view.
- Before your character has learned the charged Force push, drawing your hand back to the shoulder sets off a normal push. You can turn this gesture off in the VR menu: Force, "Charge at the shoulder".
- The elbows are guessed from your head and hands. Sliders in the VR menu move them.

## Problems?

Open an issue and attach the newest file from `tfuvr\logs`. The mod also saves a few pictures of the game in `tfuvr\pictures`. Nothing is sent anywhere.

## Build it yourself

On Linux or WSL:

```sh
sudo apt install g++-mingw-w64-i686-posix libopenxr-dev
sh build.sh
```

This makes `d3d9.dll`. The game logic is in `mod/tfuvr/tfuvr.lua`. Saving that file while the game runs reloads it.

GitHub builds every push. Pushing a tag such as `v0.1.0` makes a release with the finished zip.

## Legal

This is an unofficial fan project. It is not made, supported or approved by Lucasfilm, Disney, LucasArts, Aspyr or Valve. *Star Wars* and *The Force Unleashed* are trademarks of their owners.

The repository contains no game code, no models or sounds from the game and no other game files, and the mod does not touch the game's copy protection. You need your own copy of the game.

The mod's own code is under the [MIT License](LICENSE).

The menu is lettered in [Michroma](https://github.com/googlefonts/Michroma-font), under the SIL Open Font License 1.1 (`mod/tfuvr/Michroma-OFL.txt`).

The arms in `mod/tfuvr/hands` are not covered by that licence. They are edited characters from Adobe Mixamo, converted for this mod. Please do not take them out to use or share on their own; get the original from [Mixamo](https://www.mixamo.com) instead.
