# Contributing to duality

Bug reports, fixes, documentation and new features are all welcome. For anything larger than a small fix, open an
issue first, so that we can agree on the design before you spend time on it.

## Reporting a bug

[When something goes wrong](site/getting-started/troubleshooting.md#asking-for-help) lists what to put in an issue. Reports from
Linux, macOS, flashcarts and the original DS are especially useful, because those have been tested least.

## Setting up

1. Install a toolchain of your own, as [Install](site/getting-started/install.md#your-own-toolchain)
   describes. The slim and full zips are for making games. To change duality, clone the repository.
2. Build the editor and open an example:

   | Windows | Linux and macOS (`gmake` on macOS) |
   |---|---|
   | `tools\editor.cmd examples\showcase` | `make -f editor.mk && build/editor/duality-editor examples/showcase` |

3. Run the tests:

   | Windows | Linux and macOS |
   |---|---|
   | `tools\test.cmd` | `bash tools/test.sh` |

The first build of each takes several minutes. The tests also need Python 3, which on Windows is the UCRT64 package
`mingw-w64-ucrt-x86_64-python`.

If you make games against the same clone, change the engine in a second working copy
(`git worktree add ../duality-myfix -b myfix`), so that half-finished work doesn't break their builds.

## Finding your way

The [internals](site/internals/index.md) explain how each part is built and why, one page per subsystem. Read the page of the
part you want to change, and start with [Layers and include rules](site/internals/layers.md) if you're new to the
code. [AGENTS.md](AGENTS.md) has the commands and a map of the folders. It's written for people as much as for coding agents.

## Making a change

- Keep a pull request to one subject, and say in it how you checked the change.
- Run the tests before you send it. They also check the include layers and the notes.
- Add a test when the behaviour can be tested on a PC. The [testing page](site/internals/testing.md) shows how.
- Give a new node, property, signal or method a `///` comment. The class reference is made from them, and a test fails
  without one.
- Update the internals page when the design changes, and the guides when a game's author would notice.
- Game code on the DS uses `fx12` in place of `float`, and allocates nothing while a scene plays. The
  [hardware rules](site/internals/testing.md#the-hardware-rules) give the reasons.
- Say where you saw a visual change work: the PC host, melonDS or a console. "Not tried on a console" is a fine
  answer.
- Third-party code goes in `third_party/` with its licence, and gets a line in [CREDITS.md](CREDITS.md).

Most of duality was written with an AI coding agent, as the [README](README.md#ai-disclosure) says. You may use one too.
Read what it wrote before you send it, and be ready to explain it.

## Working on the documentation

The site is in `site/`, in Markdown, and follows [docs/writing-guide.md](docs/writing-guide.md). The class reference is
generated from what a game's build leaves behind, so build `examples/showcase` once. That needs the `clang` package
on Windows, or libclang elsewhere. Then:

```sh
py site/make.py setup    # once
py site/make.py serve    # a live preview at http://127.0.0.1:8000
```

On Linux and macOS, use `python3` in place of `py`. To correct the reference itself, change the `///` comment in the
class's header.

By contributing, you agree that your work is released under duality's [MIT License](LICENSE).
