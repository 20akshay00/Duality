# Working with a coding agent

A coding agent is a program such as Claude Code, Codex or Gemini CLI that reads your files, writes code and runs
commands while you say what you want. A duality game suits one well, because its scenes and scripts are text files
and the whole game can be built and played from a terminal. duality doesn't come with an agent or prefer one. It
gives the agent notes to read and a way to check its own work.

![Windfall: fruit and logs float down a river towards a rowing boat](media/windfall.png){.ds-screens}

Claude made this game, Windfall, from one message that described it. The message asked for a boat that catches
things floating down a river, with a score, three lives, sounds and a game-over screen. The agent wrote the scripts
and scenes, drew the art with a Python script, and played the game to check it. That took 45 minutes.

## Starting a game

Tick **Add notes for coding agents** in the New game window. The game's folder then has two more
files:

- `AGENTS.md` tells an agent how a duality game is laid out, where to look things up, what the DS can't do, and how
  to build and check the game. Many agents read a file of this name by themselves. Tell the others to read it first.
- `CLAUDE.md` holds one line that sends Claude Code to `AGENTS.md`.

Start your agent in the game's folder and ask for what you want.

You can also begin with the agent. Ask it to make a game with duality and tell it where your duality folder is. It
finds the command there that makes a new game:

```text
duality-editor --new-game FOLDER "Game title" --agent-notes
```

For a game you already have, copy `tools/new_game/game_agents.md` from the duality folder into the game's folder and
name it `AGENTS.md`. If you use Claude Code, add a `CLAUDE.md` with the single line `@AGENTS.md`.

The notes are yours to change. Add what the agent should know about your game, such as its story, how you name things
or which art files it must leave alone.

## Asking for things

Ask for one thing you can see at a time, then look at it before asking for the next. "Add a bat that flies across the
top screen and costs a life when it touches the mouse" gives the agent something to finish and check.

Say what the player should feel as well as what should happen. An agent can't tell whether a jump feels heavy, and
without a hint from you it picks a number that works.

Keep your game in Git, or copy its folder now and then, so that you can go back when a change turns out badly.

If the editor has a scene open, save it before the agent changes that scene, and don't edit it until the agent is
done.

## How the agent checks its work

The notes describe two commands for playing the game without a window. They are useful to you too.

`run replay` plays a list of button presses from a text file and saves pictures at the frames you name. This plays
two seconds and saves the last frame:

```text
.\run replay --input replays/walk.txt --frames 121 --capture "120" build/shot
```

`run step` holds the game still while a program looks at it. The program reads where things are, chooses the next
buttons and lets the game run for a few frames. An agent can write a small player this way, to find out whether a
level can be finished or how long a beginner would last. The run can be saved as a replay.

Ask the agent to show you the pictures it took. [The PC host](../internals/pc-host.md) has the details of both
commands. They are Windows commands. On Linux and macOS, build with `make DUALITY=/path/to/duality pc` and start the
program in `build/pc/` with the same options, and `--step` for stepping.

## What only you can check

Play the game yourself, on a DS or in melonDS. The checks above run on your PC, which is much faster than a DS, so
they can't show a game that runs too slowly there. They also can't tell whether the sounds are pleasant, whether the
controls feel right, or whether the game is any fun.
