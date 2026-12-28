# Sharing your game

A finished DS game is one file, whose name ends in `.nds`. Whoever has it can play it in an emulator, or copy it to
an SD card and play it on a console.

## Name it

The DS shows a game's title and icon before it starts, so set yours first. Choose Project > Project settings and fill
in:

| Setting | What it's for |
|---|---|
| Name | the name of the `.nds` file and of the folder the saves go in |
| Title | the first line the console's menu shows |
| Subtitle, Author | the lines under it, both optional |
| Icon | a BMP in your game's folder, 32 x 32 pixels with at most 16 colours |
| Console | DS for a game that runs on every model, DSi for one that needs the DSi's extra memory |

A game set to DSi stops with a message when it's started on a DS or DS Lite.

Keep the name the same once people are playing. After a change, the game no longer finds their old saves.

## Export it

Choose Project > Export ROM and pick a folder. duality builds the game and copies the `.nds` file there, and the
Output panel says where it went and how big it is.

The exported game always begins in its start scene. It has no Wi-Fi link to the editor, which only the builds made by
Play on a DSi carry.

## Try it as a player would

Play the exported file from beginning to end, in [melonDS](https://melonds.kuribo64.net) at least. The PC
window that Play opens doesn't show a game running slowly the way a DS would, so a scene that looks smooth there can
still drop frames.

- Start without a save, as every new player does.
- Save, quit and load again. melonDS needs an SD card image for this, which
  [Saving the game](saving.md) explains.
- Leave it running for a while in its busiest scene.

If you have a DSi, [test on it](dsi.md) too. Some mistakes show only on a real console.

## Playing it on a console

These are the steps to pass on to your players:

1. Copy the `.nds` file to the console's SD card, in any folder.
2. Start [TWiLight Menu++](https://github.com/DS-Homebrew/TWiLightMenu) and choose the game in its list.

The console has to be able to run homebrew already. The [DS-Homebrew wiki](https://wiki.ds-homebrew.com) has
instructions for the DSi and the 3DS. On an older DS or DS Lite, the game goes on a flashcart's memory card.

duality is tested on a DSi. Flashcarts haven't been tried much, and some of their menus don't tell a game where its own
file is. Streamed music, very large maps, conversations and anything in the `files/` folder are read from that
file, so those are the first things to go missing. Starting the game through TWiLight Menu++ on the flashcart is
worth trying then.

Saves go in the folder `data` on the card, in a folder with your game's name. A player who wants to
keep their progress can copy that folder.

## What to send with it

Put the `.nds` file in a zip with a short text file that has the controls, the version and a way to reach you.

Your game contains duality and a few libraries. Their licences let you share and sell it, and ask that their
notices come along, so add duality's `LICENSE` to the zip and mention its `CREDITS.md`, whose first table lists what ends
up in a game. If your game uses sounds, music, fonts or pictures by other people, check that you may share them and
credit them as they ask.
