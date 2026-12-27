# Sound effects and music

Put a sound file in your game's `sounds/` folder and it's part of the game. The build converts it for the DS, and you
play it by its name, which is its path without `sounds/` and without the ending. `sounds/ui/click.wav` is `"ui/click"`.

What the file is decides how duality treats it:

| File | Becomes | Good for |
|---|---|---|
| a recording of up to 10 seconds (`.wav`, `.ogg`, `.mp3`) | an effect, kept in memory | hits, voices, doors |
| a longer recording | music, read from the game's files as it plays | a finished song |
| a tracker module (`.xm`, `.it`, `.s3m`, `.mod`) | music, small in memory | songs written note by note |
| a chip sound (`.sfx.json`) | an effect that the DS makes from a few numbers | jumps, coins, lasers |

## Playing an effect

One line in a script plays an effect:

```{code-block} cpp
:caption: source/player.h

audio::play("hit");
```

It needs `#include "duality/audio/audio.h"`. Two more numbers set how loud it is and how high. A footstep or a hit that
comes again and again sounds less like a machine if its pitch changes a little each time:

```{code-block} cpp
:caption: source/player.h

// half as loud, the pitch a little off
audio::play("step", 0.5_fx, Random::game().fx(0.9_fx, 1.1_fx));
```

A {doc}`Button <../reference/button>` can play an effect without a script, through its `pressSound`.

## Making your own effects

You don't need recordings to begin with. The DS can make simple tones and noise by itself, and a chip sound describes
one by how high it starts, how it slides, and how it dies away. The editor makes them for you:

1. Right-click in the FileSystem panel, below the files, and choose New chip sound. Give it a name.
2. Select the new file. The Inspector shows buttons for kinds of sound, such as Pickup, Laser, Explosion and Jump.
3. Press one, and you hear a sound of that kind. Press it again for another.
4. When one is nearly right, press Mutate for a variation of it, or change the numbers below.

A chip sound takes 44 bytes. The course [shows what the numbers do](../onboarding/sound.md#chip-sounds).

## Music

Music goes in the scene:

1. Add an {doc}`AudioStreamPlayer <../reference/audiostreamplayer>` and choose the song as its `stream`.
2. Turn on `autoplay`, so it starts with the scene.
3. Set `fade` to 30, and it fades in over half a second, and out when it stops.

The song starts over at its end unless you turn `loop` off. If the next scene has a player with the same song, the
music plays on through the change without starting again. If it has another song, the first one fades out and the new
one in.

Many songs have an opening that should play only once. For a recording, make a file beside it that says where to go
back to, in seconds from the start:

```{code-block} json
:caption: examples/showcase/sounds/music/hub.import.json

{"loopStart": 5.0}
```

A short tune over the music, such as a fanfare for a new item, is a **jingle**. It has to be a module that uses at
most 4 channels. Give it an AudioStreamPlayer with `jingle` turned on, and call `play()`. The music gets quieter until
it's over.

## Sounds you can stop or change

`audio::play` starts a sound and forgets it. For a sound that you want to stop, fade or wait for, use an
AudioStreamPlayer for it too, and keep a reference to it in your script. Its `volume` and `pan` can change while it
plays, so a [tween](timing.md#moving-something-with-a-tween) can fade out an engine over a second:

```{code-block} cpp
:caption: source/car.h

createTween().tweenProperty(*engine, "volume", 0_fx, 60);
```

It sends the signal `finished` when the sound ends by itself. An effect doesn't repeat, so for a hum or a waterfall,
connect `finished` to a function that calls `play()` again.

## Sounds that come from somewhere

`pan` puts an effect between the two speakers, from -1 for the left to 1 for the right. For a sound with a place in
your world, there are nodes that work it out:

- {doc}`AudioStreamPlayer2D <../reference/audiostreamplayer2d>` gets quieter away from the middle of the screen, and
  moves to the left or right speaker with its place on the screen.
- {doc}`AudioStreamPlayer3D <../reference/audiostreamplayer3d>` does the same from where the camera is and the way it
  faces.

Put one under the thing that makes the sound, so that it moves with it. `maxDistance` is how far away it can still be
heard, and in 2D the editor draws it as a circle. In the `pond` scene of `examples/showcase`, a frog croaks far to
the left and a bell rings to the right:

![The pond seen from above, with the wanderer in the middle, the bell to the right, and a line that says how far the frog and the bell are](media/pond-sounds.png){.ds-screens}

The DS's speakers are close together, so left and right are much clearer with headphones.

## The player's volumes

An options menu usually has one slider for music and one for effects. Two functions set them, each with a number from
0 to 1:

```{code-block} cpp
:caption: source/options.h

audio::setMusicVolume(0.6_fx);
audio::setEffectsVolume(0.8_fx);
```

They multiply the volume of every sound of their kind. Both are 1 again when the game next starts, so
[save them](saving.md) and set them as it begins. The [ready-made options menu](menus.md#options) does all of this.

## When too much plays at once

The DS has 16 sound channels, and each can play one thing at a time. Music takes as many as the song uses, and effects
share the rest. When none is free, a new `audio::play` effect takes the place of an older one. An effect from a node is
never cut short like that, so give important sounds a node. The course has
[more on this](../onboarding/sound.md#when-the-channels-run-out).

Effects stay in memory for the whole game, and a second of recording takes up to 44 KB. Keep them short, or use chip
sounds.

How the sound gets from the file to the speaker is on the internals page
{doc}`Sound and streamed music <../internals/sound>`. The microphone is there too.

## Try it

In `examples/showcase`, put on headphones and run `run pc pond`. Left and Right walk between the frog and the bell, A
sends a gust of wind from one ear to the other, and Up and Down change the effects' volume.
