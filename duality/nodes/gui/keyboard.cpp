#include "duality/nodes/gui/keyboard.h"

#include "duality/render/textures/screen_plan_change.h"

#include "duality/audio/audio.h"
#include "duality/core/assert.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/platform.h"
#include "duality/render/text/font.h"
#include "duality/render/textures/sprite_palettes.h"

#include <cstring>

DL_TYPE(Keyboard,
        DL_FIELD(layer),
        DL_FIELD(font),
        DL_FIELD(keyColor),
        DL_FIELD(textColor),
        DL_FIELD(backColor),
        DL_ACCESSOR(text, text, setText),
        DL_FIELD(maxLength),
        DL_FIELD(label),
        DL_FIELD(clickSound),
        DL_SIGNAL(textChanged),
        DL_SIGNAL(submitted),
        DL_SIGNAL(cancelled));

using namespace keyboard_art;

Keyboard::Keyboard() : layout_(&defaultLayout())
{
    focusMode = FocusMode::All;
    size = {layout_->cols * 8, layout_->rows * 8};
}

void Keyboard::setText(const char *text)
{
    const int limit = maxLength < 0 ? 0 : maxLength > MAX_LENGTH ? MAX_LENGTH : maxLength;
    int n = 0;
    for (; text && text[n] && n < limit; n++)
        text_[n] = text[n];
    text_[n] = '\0';
    showText();
}

void Keyboard::showText()
{
    if (isInsideTree() && label)
        label->format("%s_", text_);
}

int Keyboard::keyAt(Vector2 world) const
{
    const Vector2 corner = globalPosition() - size / 2;
    const int x = (world.x - corner.x).floorToInt(), y = (world.y - corner.y).floorToInt();
    if (x < 0 || y < 0 || x >= layout_->cols * 8 || y >= layout_->rows * 8)
        return -1;
    return keyboard_art::keyAt(*layout_, x / 8, y / 8);
}

// --- Drawing ------------------------------------------------------------------------------

void Keyboard::engineEnterTree()
{
    Control::engineEnterTree();
    DL_ASSERT(layout_->cols <= MAX_COLS && layout_->rows <= MAX_ROWS, "'%s': the keyboard is larger than a screen",
              name());
    const Font *f = font ? font : Font::find("ark10");
    if (!f)
        f = Font::find(Font::DEFAULT_NAME);
    DL_ASSERT(f, "'%s': no font for the keys", name());

    // A Dual scene's keyboard is on its bottom half; a Single scene's, on the scene's engine.
    engine_ = tree() && tree()->singleScreen() ? tree()->engine() : Engine::Sub;
    plan(*layout_, *f, plan_);
    font_ = f;
    uploadTiles();
    for (int h = 0; h < 2; h++)
    {
        palette(backColor, keyColor, textColor, h == 1, palettes_[h]);
        slots_[h] = sprite_palettes::acquireBackground(engine_, palettes_[h], COLOURS);
    }
    if (focusKey_ >= layout_->count)
        focusKey_ = 0;
    rebuild();
    showText();
}

void Keyboard::engineExitTree()
{
    if (firstTile_ > 0)
        platform::freeImageTiles(engine_, firstTile_);
    firstTile_ = 0;
    for (int &slot : slots_)
        if (slot >= 0)
        {
            sprite_palettes::releaseBackground(engine_, slot);
            slot = -1;
        }
    pressedKey_ = -1;
    Control::engineExitTree();
}

// Each cell: its tile in the run, and the palette (the highlight's for the cells of
// the highlighted or pressed key).
void Keyboard::rebuild()
{
    if (!drawn())
        return;
    const int lit = pressedKey_ >= 0 ? pressedKey_ : hasFocus() ? focusKey_ : -1;
    for (int r = 0; r < layout_->rows; r++)
        for (int c = 0; c < layout_->cols; c++)
        {
            const int tile = firstTile_ - 1 + tileAt(*layout_, plan_, page_, c, r);
            const bool hi = lit >= 0 && layout_->keys[lit].contains(c, r);
            cells_[r][c] = uint16_t(tile | slots_[hi ? 1 : 0] << 12);
        }
    version_++;
}

// --- Typing -------------------------------------------------------------------------------

void Keyboard::changed()
{
    showText();
    textChanged.emit();
}

void Keyboard::type(char c)
{
    const int limit = maxLength > MAX_LENGTH ? MAX_LENGTH : maxLength;
    const int n = int(std::strlen(text_));
    if (n >= limit)
        return;
    text_[n] = c;
    text_[n + 1] = '\0';
    changed();
}

void Keyboard::backspace()
{
    const int n = int(std::strlen(text_));
    if (n == 0)
    {
        cancelled.emit();
        return;
    }
    text_[n - 1] = '\0';
    changed();
}

void Keyboard::pressKey(int key)
{
    if (key < 0 || key >= layout_->count)
        return;
    if (clickSound)
        audio::startEffect(*clickSound);
    const KeyFace &f = layout_->keys[key].face[page_];
    switch (f.action)
    {
    case KeyAction::Char:
        type(f.ch);
        if (Page(page_) == Page::Upper && !capsLock_)
            page_ = uint8_t(Page::Lower); // one capital
        break;
    case KeyAction::Space: type(' '); break;
    case KeyAction::Backspace: backspace(); break;
    case KeyAction::Enter: submitted.emit(); break;
    case KeyAction::Shift:
        if (Page(page_) == Page::Lower)
            page_ = uint8_t(Page::Upper);
        else if (!capsLock_)
            capsLock_ = true;
        else
        {
            capsLock_ = false;
            page_ = uint8_t(Page::Lower);
        }
        break;
    case KeyAction::Symbols:
        page_ = uint8_t(Page(page_) == Page::Symbols ? Page::Lower : Page::Symbols);
        capsLock_ = false;
        break;
    }
    rebuild();
}

// --- Input --------------------------------------------------------------------------------

void Keyboard::engineFocusChanged(bool, bool) { rebuild(); }

void Keyboard::engineTouchPressed(Vector2 at)
{
    pressedKey_ = keyAt(at);
    if (pressedKey_ >= 0)
        focusKey_ = pressedKey_;
    rebuild();
}

void Keyboard::engineTouchReleased(Vector2 at, bool)
{
    const int key = keyAt(at), was = pressedKey_;
    pressedKey_ = -1;
    if (key >= 0 && key == was)
        pressKey(key);
    else
        rebuild();
}

void Keyboard::engineAccept()
{
    if (input::pressed(input::Button::Start)) // ui_accept is A or Start; Start submits
        submitted.emit();
    else
        pressKey(focusKey_);
}

// The nearest key in the direction, by the GUI's rule (gui_input.h) on key centres.
bool Keyboard::engineNavigate(Vector2 direction)
{
    const Key &from = layout_->keys[focusKey_];
    const int fx = from.col * 2 + from.cols, fy = from.row * 2 + from.rows; // centres, in half cells
    const int dx = direction.x.roundToInt(), dy = direction.y.roundToInt();
    int best = -1, bestScore = 0;
    for (int i = 0; i < layout_->count; i++)
    {
        const Key &k = layout_->keys[i];
        const int ddx = k.col * 2 + k.cols - fx, ddy = k.row * 2 + k.rows - fy;
        const int ahead = dx ? ddx * dx : ddy * dy, sideways = dx ? ddy : ddx;
        if (i == focusKey_ || ahead <= 0)
            continue;
        const int score = ahead + 2 * (sideways < 0 ? -sideways : sideways);
        if (best < 0 || score < bestScore)
        {
            best = i;
            bestScore = score;
        }
    }
    if (best < 0)
        return false; // past the edge: the GUI moves on
    focusKey_ = best;
    rebuild();
    return true;
}

// Its picture's tiles into a run of the screen's tile pool (again after a screen plan change
// emptied it: render/textures/screen_plan_change.h).
void Keyboard::uploadTiles()
{
    generation_ = screen_plan::generation(engine_);
    firstTile_ = platform::uploadImageTiles(engine_, nullptr, plan_.tileCount);
    draw(*layout_, *font_, plan_,
         [](void *self, int first, const uint8_t *tiles, int count) {
             Keyboard *k = static_cast<Keyboard *>(self);
             platform::writeImageTiles(k->engine_, k->firstTile_ + first - 1, tiles, count);
         },
         this);
}

void Keyboard::engineProcess()
{
    if (firstTile_ > 0 && generation_ != screen_plan::generation(engine_))
    {
        uploadTiles(); // the old run went with the old layout
        rebuild();
    }
    if (!hasFocus())
        return;
    if (input::pressed("ui_cancel"))
        backspace();
    if (input::pressed(input::Button::L))
        for (int i = 0; i < layout_->count; i++)
            if (layout_->keys[i].face[page_].action == KeyAction::Shift)
            {
                pressKey(i);
                break;
            }
}
