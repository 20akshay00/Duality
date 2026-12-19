// Keyboard: text entry on the touch screen (docs/learning/keyboard.html). A Control drawn
// as one image on an image layer: the engine generates the picture when it enters the
// tree (render/text/keyboard_art.h), from its colours and font. It draws with its scene's
// engine: the sub engine (a Dual scene's bottom half) or a Single scene's own, so it
// follows its scene through swaps and moves. Its scene belongs on the bottom (touch)
// screen: on the top one it shows but can't be tapped.
//
//     { "name": "Keyboard", "type": "Keyboard", "parent": ".",
//       "props": { "position": [128, 400], "label": "Name", "maxLength": 12, "autofocus": true } }
//     "connections": [ { "from": "Keyboard", "signal": "submitted", "to": ".", "method": "onName" } ]
//
//   position     the image's centre, like every Control (the default image is 256 x 96)
//   layer        an Image layer's name in the screen plan (Front, Back); on it, it wins over a Background2D
//   font         the keys' font (default ark10); keyColor, textColor, backColor
//   text         what has been typed; maxLength at most MAX_LENGTH
//   label        an optional Label showing the text and a cursor ("_")
//   clickSound   an effect per key
//   signals      textChanged, submitted (OK or Start), cancelled (B with no text)
//
// Input: a tap types the key under the stylus when it lifts on the same key; the
// d-pad moves between keys (leaving the keyboard past its edge, to the nearest other
// control); A types the highlighted key; B deletes (cancels when empty); Start
// submits; L is Shift. Shift gives one capital, twice caps lock, thrice lower case.
// The highlighted (or pressed) key is drawn with a second, brighter palette: its
// cells change palette, not tiles.

#pragma once

#include "duality/core/color.h"
#include "duality/core/memory/engine_limits.h" // DL_LABEL_LENGTH
#include "duality/nodes/2d/canvas/background2d.h" // ImageLayer's names
#include "duality/nodes/gui/control.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"
#include "duality/render/text/keyboard_art.h"

#include <cstdint>

class Font;
class Label;
struct SoundEntry;

/// Text entry on the touch screen: a keyboard drawn on an image layer of the bottom screen, 256x96 by
/// default, centred on the node.
///
/// Tap a key, or move with the d-pad and press A; B deletes (cancels when empty), Start submits, L is
/// Shift.
///
/// Use it wherever the player types: a name for a save or a high score, a password. The DS has no
/// physical keyboard, so text is typed on the touch screen with the stylus, or key by key with the
/// d-pad for players who don't use the stylus. It has three pages: lower case, upper case and
/// symbols. Shift once gives one capital, twice caps lock, a third time lower case again.
///
/// The keyboard holds the text; `text()` reads it and `setText()` fills it in beforehand. Point
/// `label` at a Label to show the text with a cursor as it is typed (without one the player can't
/// see what they type). `maxLength` caps the text at up to 46 characters. Connect `submitted` (OK or
/// Start) and `cancelled` (B with no text); `textChanged` is emitted whenever the player changes the
/// text (`setText()` emits nothing):
///
///     keyboard->setText(progress.name);
///     keyboard->submitted.connect<&NameEntry::onSubmitted>(this);
///
/// It is drawn as one background image, not as sprites, on an Image layer of its screen (`layer`,
/// Front by default), where it is shown instead of a Background2D. Its scene belongs on the bottom
/// screen: on the top one it shows but can't be tapped. The look is generated when it enters the
/// tree from `font` and the colours `keyColor`, `textColor` and `backColor`: the default took 9 ms
/// in melonDS (a DS emulator), once, usually while a transition covers the screen. The default uses
/// 240 of the screen's 1023 image tiles (8x8-pixel pieces of background graphics), which other
/// images on that screen share.
class Keyboard : public Control
{
    DL_NODE(Keyboard, Control)

public:
    static constexpr int MAX_LENGTH = DL_LABEL_LENGTH - 1; // a Label shows the text and the cursor

    /// Which layer shows it: an Image layer's name in the screen plan (the standard plan's: Front or
    /// Back). On that layer it wins over a background.
    /// @screenLayer
    const char *layer = "Front";
    /// The keys' font, by name (ark10 if not set).
    const Font *font = nullptr; // nullptr: ark10
    /// The keys' colour.
    /// @group Colours
    Color keyColor = Color::rgb(7, 11, 17);
    /// The colour of the keys' letters.
    /// @group Colours
    Color textColor = Color::rgb(31, 31, 31);
    /// The colour behind the keys.
    /// @group Colours
    Color backColor = Color::rgb(3, 4, 7);
    /// The most characters the text may have (at most 46).
    /// @range 1 46
    int maxLength = 16;
    /// A Label that shows the text as it is typed, with a cursor (optional).
    NodeRef<Label> label;
    /// An effect played for each key, by name (sounds/).
    const SoundEntry *clickSound = nullptr;
    /// The text changed (textChanged), or OK or Start was pressed (submitted). B with no text emits
    /// `cancelled` (from Control).
    Signal<> textChanged, submitted;

    Keyboard();

    /// What has been typed (setting it cuts it to maxLength and emits nothing).
    const char *text() const { return text_; }
    void setText(const char *text); // cut to maxLength; emits nothing

    keyboard_art::Page page() const { return keyboard_art::Page(page_); }
    int highlightedKey() const { return focusKey_; }
    // Do what a key does, as a tap would (typing, Shift, Del, OK ...).
    void pressKey(int key);

    // For the renderer: the image's cells as hardware map entries (tile and palette),
    // cellCols() x cellRows(), and a number that changes whenever they do.
    const uint16_t *cells() const { return cells_[0]; }
    int cellCols() const { return layout_->cols; }
    int cellRows() const { return layout_->rows; }
    uint32_t version() const { return version_; }
    bool drawn() const { return firstTile_ > 0; }
    // The 2D engine it draws with (set on entering the tree; see the header comment).
    Engine engine() const { return engine_; }
    // Its run in its engine's image tile pool (0: not drawn), and its two
    // extended background palette slots (normal, highlight; -1: none).
    int firstImageTile() const { return firstTile_; }
    int imageTileCount() const { return plan_.tileCount; }
    int paletteSlot(int which) const { return slots_[which]; }
    const keyboard_art::Layout &layout() const { return *layout_; }

    // The key under a world point, or -1.
    int keyAt(Vector2 world) const;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineProcess() override;
    void engineFocusChanged(bool focused, bool byNavigation) override;
    void engineTouchPressed(Vector2 at) override;
    void engineTouchReleased(Vector2 at, bool inside) override;
    void engineAccept() override;
    bool engineNavigate(Vector2 direction) override;
    bool engineUsesCancel() const override { return true; } // B deletes; a scope around it waits

private:
    static constexpr int MAX_COLS = 32, MAX_ROWS = 24;

    void type(char c);
    void backspace();
    void changed(); // the text changed: label, signal
    void rebuild(); // the cells, for the page and highlight
    void uploadTiles(); // its picture into the tile pool
    void showText();

    const keyboard_art::Layout *layout_;
    keyboard_art::LabelTilePlan plan_;
    char text_[MAX_LENGTH + 1] = "";
    uint8_t page_ = 0;
    bool capsLock_ = false;
    int focusKey_ = 0;
    int pressedKey_ = -1;
    int firstTile_ = 0;          // the run in engine_'s image tile pool; 0: not drawn
    uint32_t generation_ = 0;    // the screen plan's generation it was uploaded in
    const Font *font_ = nullptr; // the keys' font
    Engine engine_ = Engine::Sub; // the engine it draws with
    int slots_[2] = {-1, -1};    // extended palettes: normal, highlight
    uint16_t palettes_[2][keyboard_art::COLOURS];
    uint16_t cells_[MAX_ROWS][MAX_COLS] = {};
    uint32_t version_ = 0;
};
