# What duality can do

## Moving and colliding

A script says where a body wants to go, and duality moves it, stops it at walls, and tells the script what it touched.

- [CharacterBody2D](tutorial-scrolling/actor.md) and [CharacterBody3D](tutorial-3d/walking.md#a-body-that-walks) move and slide along walls, seen from the side or [from above](guides/top-down.md); [StaticBody2D](reference/staticbody2d.md) and [StaticBody3D](reference/staticbody3d.md) are the walls.
- [Lifts, doors, and presses](reference/staticbody2d.md): a `StaticBody2D` or a [StaticBody3D](reference/staticbody3d.md) moved by a tween or a path carries the characters standing on it, pushes those in its way, and tells a character when it is crushed.
- [Crates](reference/characterbody2d.md): a character with a `pushStrength` pushes those with a `weight`, up to four in a row, and they stack and ride lifts. Templates > Crates in the editor adds a crate, or a block that moves by whole cells (2D).
- [Area2D](tutorial/falling.md#catching) and [Area3D](tutorial-3d/lanterns.md#a-lantern-as-its-own-scene) report what enters them, for pickups and triggers.
- [RayCast2D](reference/raycast2d.md) and [RayCast3D](reference/raycast3d.md) find the first thing along a line, and [ShapeCast2D](reference/shapecast2d.md) does it for a shape as wide as you like.
- [Physics queries](reference/physicsserver.md) find every body or area in a circle, in a box, or at a point ([in a sphere](reference/physicsserver3d.md) in 3D), such as the enemies an explosion reaches.
- [Spikes, water, and ladders](reference/area2d.md) painted into a map in Tiled tell an `Area2D` when it touches them.
- [Navigation](guides/navigation.md) moves enemies around walls on a grid of cells, in 2D and 3D.
- [Input actions](tutorial/one-world.md#a-mouse-on-actions) name what a button does, so a game asks for `"jump"`, not the A button.

## Pictures in 2D

The DS draws 2D with sprites and up to four image layers a screen, and the engine places them in video memory for you.
[Pictures for your game](guides/art.md) says how to draw them and bring them in.

- [Sprite2D](reference/sprite2d.md) and [AnimatedSprite2D](reference/animatedsprite2d.md) draw a picture or a strip of frames.
- [Background2D](tutorial/one-world.md#the-two-backgrounds) shows a large image on an image layer.
- [TileMapLayer](reference/tilemaplayer.md) shows a map [made in Tiled](tutorial-scrolling/stage.md), of any size: a large one is read from the card as the camera nears its parts. With `changeableCells`, scripts change its tiles while the game runs or build a map from nothing, for digging, breakable blocks, and generated levels. The changes can go into the save file.
- [Camera2D](tutorial-scrolling/scrolling.md#the-camera) scrolls, and [Parallax2D](tutorial-scrolling/scrolling.md#a-backdrop-far-away) scrolls far layers slower than near ones.
- [VisibleOnScreenNotifier2D](reference/visibleonscreennotifier2d.md) tells a script when something comes into view or leaves it, to wake an enemy or free a bullet.
- [CanvasLayer](tutorial/score.md#labels-on-a-canvaslayer) keeps a HUD in place while the camera moves.
- [Particles2D](reference/particles2d.md) makes dust, sparks and explosions from up to 64 small pictures.
- [GradientEffect](reference/gradienteffect.md), [WaveEffect](reference/waveeffect.md) and [PerspectiveEffect](reference/perspectiveeffect.md) change the picture line by line, for skies, water and floors seen in perspective.
- [ScreenWindow](reference/screenwindow.md) limits layers and colour effects to a region of the screen.
- [ScreenEnvironment](reference/screenenvironment.md) fades, tints or pixelates a whole screen.

## Pictures in 3D

The DS has one 3D engine, which draws up to 2048 polygons a frame (the [3D chapter](onboarding/3d.md) explains the limits).

- [Models from glTF](tutorial-3d/walking.md#the-model-and-its-animations), with skeletons and animations played by [AnimationPlayer](reference/animationplayer.md); [BoneAttachment3D](reference/boneattachment3d.md) puts a sword in a hand.
- [Levels with baked light](guides/baked-3d-art.md), made by Blender scripts, so a level looks lit without the DS lighting it.
- [Materials](tutorial-3d/courtyard.md#the-materials) say how a surface is drawn, lit at run time or unlit with its light baked in.
- [Sky3D](tutorial-3d/courtyard.md#the-level-the-sky-and-the-light) puts a sky around the camera.
- [ShadowVolume3D](tutorial-3d/walking.md#a-shadow) darkens the ground under a character.
- [SpringArm3D](tutorial-3d/walking.md#the-camera-that-follows) keeps a following camera out of walls.
- [Particles3D](tutorial-3d/hud.md#the-flare) makes sparks, smoke and flames.
- [Sprite3D](reference/sprite3d.md) and [AnimatedSprite3D](reference/animatedsprite3d.md) draw flat pictures that face the camera.
- [SubViewport](reference/subviewport.md) draws a second camera's picture into a texture, and [RearPlane3D](reference/rearplane3d.md) puts a picture with depth behind the 3D scene.

## The two screens

Each screen has its own scene tree, and a game chooses how the two share the DS's video memory.

- [The screen plan and VRAM recipe](tutorial-3d/courtyard.md#the-projects-vram-recipe-and-screen-plan) decide what each screen can show.
- [A scene for each screen](tutorial-3d/hud.md#a-second-scene-for-the-bottom-screen), and [nodes that reach the other screen](tutorial-3d/hud.md#reaching-the-other-screen).
- [One world across both screens](tutorial/one-world.md), in 2D.
- [3D on both screens](internals/rendering-3d.md#pictures-on-both-screens), each drawn every other frame, through the "3DDual" recipe.

## Timing and animation

The game runs in frames, about 60 a second, and these count in frames or seconds for you. The guide [Timing and animation](guides/timing.md) helps you choose between them.

- [Tweens](tutorial/score.md#a-sound-and-a-squash) animate a property along an easing curve.
- [Timer](tutorial/falling.md#dropping-them) fires a signal after a delay, once or repeating.
- [Coroutines](guides/timing.md#steps-in-order-with-a-coroutine) let a function wait for a signal, for frames or for a condition, then carry on.
- [Keyframe animations](guides/timing.md#a-keyframe-animation) move any node's properties and call its methods, for doors and cutscenes.
- [State machines](guides/timing.md#one-state-at-a-time) keep a script's states as an enum, with each state's code in its own methods.
- [Paths](tutorial-3d/lanterns.md#the-wisp-on-a-path) move a node along a curve, with [Path2D](reference/path2d.md) and [Path3D](reference/path3d.md).
- [Pausing](reference/pausing.md) stops the world while a menu runs, holds it for a hit-stop, and slows it down.
- [ScenePool](tutorial/falling.md#dropping-them) creates instances of a scene while the game runs, without allocating.
- [WeakNodeRef](reference/weaknoderef.md) remembers a node that may be freed, such as a missile's target, and is empty once it's gone.
- [Maths functions](reference/maths-functions.md) such as `moveToward`, `lerp` and `remap`, and questions about lines and shapes in [2D](reference/geometry2d.md) and [3D](reference/geometry3d.md).

## Menus and touch

Controls work with the buttons and the stylus alike. The guide [Menus and touch](guides/menus-and-touch.md) builds a menu from them.

- [Button](reference/button.md), [TextureButton](reference/texturebutton.md), [HSlider](reference/hslider.md) and [TextureProgressBar](reference/textureprogressbar.md) for menus and HUDs.
- [BoxContainer](reference/boxcontainer.md) and [GridContainer](reference/gridcontainer.md) lay controls out; [ScrollContainer](guides/menus-and-touch.md#a-list-longer-than-the-screen) scrolls a list too long for its box.
- [Focus scopes](guides/menus-and-touch.md#a-window-over-a-window) keep the buttons in the menu on top, as a command window over a party window.
- [Menus to copy in](guides/menus.md): a title screen, a pause menu, options and save slots, yours to restyle.
- [Gestures](guides/menus-and-touch.md#taps-drags-and-flicks) report taps, long presses, drags and flicks with the stylus.
- [Keyboard](reference/keyboard.md) is text entry on the touch screen.

## Talking

Text is drawn from fonts the build converts, and conversations are written in ink.

- [Label](tutorial/score.md#labels-on-a-canvaslayer) and [RichTextLabel](reference/richtextlabel.md) show text that wraps at a width, with markup and one character at a time.
- [WorldLabel2D](reference/worldlabel2d.md) shows damage numbers, name tags and signs that scroll with the camera.
- [Conversations](guides/conversations.md) play an ink story through a dialogue box or speech bubbles you copy in and restyle.
- [ScreenAnchor2D](reference/screenanchor2d.md) keeps a bubble or name tag over a character as it moves.
- [MessageLog](reference/messagelog.md) shows lines posted one after another, as in a battle.
- [Languages](guides/conversations.md#saving-and-languages) come from `strings.csv`, one column each.

## Items and progress

A game's data lives in tables the build checks, and its progress in a save file.

- [Data tables](guides/game-data.md#a-first-table) in `data/` become typed structs, and [tables can point at other tables](guides/game-data.md#tables-that-point-at-tables).
- [Items](guides/game-data.md#items) and a bag that holds them.
- [Flags](guides/game-data.md#flags) record what the player has done.
- [Save data](guides/saving.md) is a plain struct kept on the SD card, and [it can all be saved together](guides/game-data.md#saving-it-all).

## Sound

The DS mixes 16 channels in hardware. The guide [Sound effects and music](guides/sound.md) starts with a file and ends with both.

- [Sound effects](tutorial/score.md#a-sound-and-a-squash) and music, played by [AudioStreamPlayer](reference/audiostreamplayer.md) nodes.
- [Sounds from a place in the world](guides/sound.md#sounds-that-come-from-somewhere), panned between the speakers and fading with distance, with [AudioStreamPlayer2D](reference/audiostreamplayer2d.md) and [AudioStreamPlayer3D](reference/audiostreamplayer3d.md).
- [Separate music and effects volumes](guides/sound.md#the-players-volumes) for an options menu (`audio::setMusicVolume` and `audio::setEffectsVolume`).
- [Streamed music](onboarding/sound.md) from recordings longer than ten seconds.
- [Chip sounds](onboarding/sound.md), tones and noise described by a few numbers and made by the DS's own channels.
- [The microphone](reference/input.md) is input, so blowing can be an action.

## The console

- [The clock, the battery, the backlight and the lid](reference/os.md), and starting another program.
- [Files on the SD card](reference/card-files.md) outside the save.
- [A game's own files in the ROM](reference/rom-files.md): whatever is in the project's `files/` folder, packed as it is.
- [The DSi's power button](internals/frame.md#the-dsis-power-button) gives the game a last chance to save before the console turns off.
- [Wireless play](reference/localsession.md) between consoles near each other, without the internet. It has been tried in melonDS and on the PC, not yet between real consoles; `examples/pond_hockey` is a game for two.
- [Idle frames](internals/frame.md#idle-frames) let a calm screen use less battery.

## Testing and shipping

- [The PC host](getting-started/index.md) runs the same game on your desktop, through a model of the DS hardware.
- [Sharing a game](guides/sharing.md): exporting the `.nds` file, and playing it from an SD card.
- [Replays](internals/pc-host.md#replays) play recorded input back without a window, for tests and for timing a scene on the DS.
- [Stepping](internals/pc-host.md#stepping) lets a program play a few frames at a time and read the nodes in between.
- [Notes for coding agents](guides/coding-agents.md) can go into a new game, and tell an agent how to write, build and check it.
- [Logs and checks](reference/debug.md) for development, and [crash reports](internals/releases.md#logs-and-crash-reports) from players.
- [The DS course](onboarding/index.md) explains what the hardware costs, chapter by chapter.
