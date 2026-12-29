# When something goes wrong

Two panels at the bottom of the editor say what happened. **Problems** lists the errors of the last build, each with its
file and line. **Output** has everything the build and the running game print. When Play seems to do nothing, look in
Output first.

## The game doesn't build

| What you see | What to do |
|---|---|
| "No DS toolchain found" | The window lists the places duality looked in and what was wrong with each. The easiest cure is the [full zip](install.md#the-full-zip), which has the compilers in it. If you installed your own, set its folders under Edit > Editor settings, Paths. |
| "duality's own toolchain is installed but doesn't work" | On Linux and macOS this happens after you move duality's folder. Choose Edit > Reinstall toolchain. |
| "is in a folder whose path has a space" | Move duality, or the game, to a path without spaces, such as `C:\duality`. A user name with a space in it counts too. |
| The build seems stuck the first time | It's compiling the whole engine, which can take ten minutes or more. The Play bar shows how far it is, as in `Engine 120/322`. It compiles the engine again after you install a new version, and for a kind of build you haven't used for two weeks. After you change a number under Project settings > Engine limits, it compiles only the part of the engine that uses that limit. |
| An error in one of your scripts | Start with the first error in Problems. The ones after it are often caused by it. |
| An error that names a scene, a picture or a map | The message says which file and what's wrong with it, such as a picture with too many colours. |
| Errors that make no sense after an update of duality | Delete the folder `build` in your game's folder, which holds only generated files, and press Play again. |

A file you drop into the editor can be refused as well, and Output says why. Maps have to be exported from Tiled as `.tmj`,
and pictures have to be `.png` or `.aseprite`.

## The game stops with a message

duality stops a game at a mistake it can't carry on from, and says what the mistake was. On the PC the message
appears in a window and in Output. On a DS the top screen turns red and the bottom one shows the message, under the word
PANIC.

Often something ran out, and then the message names it and says how much there is. If it names a setting, raise that one under
Project settings > Engine limits. If it says that sprite memory or image tiles are full, the scene has
more pictures than the screen has room for, and the course explains
[where that memory goes](../onboarding/vram.md).

## Something doesn't show up or doesn't work

- **A sprite is missing on the bottom screen.** Check its `screens` property in the Inspector. A new sprite is set to
  the top screen, and then it isn't drawn on the bottom one, even when its position is there.
- **A button does nothing.** Scripts ask for actions, such as `"jump"`, and `input.json` says which buttons they
  are. Check that the names match.
- **An area doesn't notice what touches it.** Look at the `layer` and `mask` of both nodes. An area notices only
  what is on a layer in its mask.
- **Saving fails in melonDS.** It has no SD card until you [give it one](../guides/saving.md).
- **Play says there is no emulator.** Set its path under Edit > Editor settings, Paths, or pick the PC in the list
  beside the Play button.

To see what a script is doing, print from it. The line appears in Output:

```{code-block} cpp
:caption: source/player.h

debug::log("speed %d, on the floor: %d", velocity.x.toInt(), isOnFloor());
```

F4 in the game's window shows how much memory and time the game uses, and F2 draws the collision shapes.

## The editor crashed

The next time it starts, the editor offers you a report of the crash. The report stays on your computer unless you send
it. It's in `build/crash-reports` in duality's folder, and the logs are under Help > Open logs folder.

## Asking for help

Open an issue on [GitHub](https://github.com/20akshay00/Duality/issues) with:

- what you did, what you expected, and what happened instead;
- duality's version, from the bottom of the Help menu, and your system;
- the text from Problems or Output, copied as text;
- the crash report, if there is one. It has file paths in it, which can include your user name.

A small game that shows the problem helps most of all.
