// Texture: an image, uploaded to VRAM while nodes use it: a sprite image
// (Sprite2D), or a background image (Background2D, on an image layer).
//
// A texture is declared once (typically as a global) with a name, a size and
// a pixel source. Its pixels are produced and uploaded to a screen's sprite
// VRAM when the first sprite using it on that screen enters the scene tree,
// and freed when the last one leaves: reference counting per screen.
//
// Textures are made by named constructors, one per pixel source:
//
//   procedural   a generator function draws 8bpp palette indices (0 = transparent)
//                into the shared sprite palette (render::setPalette):
//                    void drawArrow(Canvas &c) { ... c.set(x, y, colourIndex) ... }
//                    Texture arrow = Texture::procedural("arrow", 32, 32, drawArrow);
//   fromData     imported art (docs/learning/art.html): the art converter turns the game's
//                art/ files into pixels, a palette of their own and frames, in a
//                generated art.cpp. Each texture is 4bpp or 8bpp, and takes a
//                palette slot (render/textures/sprite_palettes.h) on each screen it's shown on.
//   image        pixels and palette the game fills at run time (ImageTexture,
//                render/textures/image_texture.h): an icon read from a file, say.
//
// Sprite textures have legal hardware sprite sizes: 8x8, 16x16, 32x32, 64x64,
// 16x8, 32x8, 32x16, 64x32, 8x16, 8x32, 16x32, 32x64. Art larger than 64x64 becomes
// a background texture (step 6c): any size, 8bpp, its distinct 8x8 tiles once
// each plus a map saying which tile (and which flip) goes in each cell. Those
// tiles go into the screen's image tile pool, the palette into an extended
// background palette.

#pragma once

#include "duality/platform/display_state.h"
#include "duality/render/textures/nine_patch.h"
#include "duality/render/textures/texture_3d_data.h"
#include "duality/render/textures/textures_3d.h"

#include <cstdint>

// What a generator draws into: width x height palette indices, row by row.
struct Canvas
{
    int width, height;
    uint8_t *pixels;

    void set(int x, int y, uint8_t index) { pixels[y * width + x] = index; }
    uint8_t get(int x, int y) const { return pixels[y * width + x]; }
};

using TextureGenerator = void (*)(Canvas &canvas);

// The order an animation plays its frames in (Aseprite's tag directions).
enum class AnimationDirection : uint8_t
{
    Forward,
    Reverse,
    PingPong, // forward, then back, without repeating the end frames
};

// A named run of a texture's frames (docs/learning/art.html, section 6).
struct TextureAnimation
{
    const char *name;
    uint16_t first, count;
    AnimationDirection direction;
};

enum class TextureKind : uint8_t
{
    Sprite,
    Background, // for Background2D on an Image layer: distinct tiles and a map
    Bitmap,     // for Background2D on a Bitmap layer: a palette index per pixel, row by row
    Only3D,     // no 2D form: the image's import settings say "use": "3d" (texture3D holds it)
    NinePatch,  // for NinePatchRect: pieces of several sizes (render/textures/nine_patch.h); its frames are the pieces
};

// Palette animation (docs/learning/art.html, section 11; an image's import settings, "cycles"): a
// run of palette entries whose colours turn round, every `ticks` frames each entry showing
// the colour of the one after it in `entries` (the last the first's). Water flowing, lights
// running, without redrawing a pixel: only the palette changes.
struct PaletteCycle
{
    const uint8_t *entries; // palette entries (1-based), in the order the colours travel
    uint8_t count;
    uint8_t ticks;          // frames per step (60 per second)
};

// Pixels and palette made at build time (the art converter writes these into art.cpp).
struct TextureData
{
    SpriteFormat format;
    uint16_t width, height; // sprite: the hardware sprite size; background: the image's size
    uint8_t colourCount;   // palette entries 1..colourCount
    uint16_t frameCount;
    const uint16_t *palette;    // colourCount rgb15 colours, entry 1 first
    const uint8_t *tiles;       // frameCount images, one after another, in tile order
    const uint16_t *frameTicks; // how long each frame is shown, in frames (60 per second)
    uint16_t animationCount;
    const TextureAnimation *animations;
    // Backgrounds only: `tiles` holds tileCount distinct 8bpp tiles, and `map` one
    // entry per 8x8 cell (ceil(width / 8) per row, row by row):
    //     bits 0-9 tile number, 1-based (0: an empty cell), bit 10 flip x, bit 11 flip y.
    // Bitmaps: `tiles` holds width * height palette indices (0: transparent), row by row.
    TextureKind kind = TextureKind::Sprite;
    uint16_t tileCount = 0;
    const uint16_t *map = nullptr;
    const PaletteCycle *cycles = nullptr; // palette animation, cycleCount runs
    uint8_t cycleCount = 0;
    // The 3D form (render/textures/texture_3d_data.h), frameCount frames; nullptr if the image has none.
    // With kind Only3D the 2D fields hold only the frames' timing and animations.
    const Texture3DData *texture3D = nullptr;
    // NinePatch only: the pieces (frameCount is NINE_PATCH_PIECES); `tiles` holds them one after another,
    // each from a 128-byte block of its own.
    const NinePatchData *ninePatch = nullptr;
};

// The memory that imported bitmaps' pixels are copied into as bitmap palette entries while they are shown
// (Texture::acquireBitmap). The generated art.cpp hands it over with one of these (a global), and only
// when the game has such art: without, it would take a tenth of a DS game's free RAM for nothing.
struct BitmapMemory
{
    static constexpr int BLOCK = 512;             // each bitmap takes whole blocks
    static constexpr int MOST_BYTES = 128 * 1024; // two 256x256 bitmaps in use at once
    BitmapMemory(uint8_t *memory, int bytes);     // `bytes`: whole blocks, at most MOST_BYTES
};

class Texture
{
public:
    // Pixels drawn by a generator function when the texture is first uploaded.
    static Texture procedural(const char *name, int width, int height, TextureGenerator generate)
    {
        return Texture(name, width, height, generate, nullptr);
    }

    // Imported art (art.cpp). `data` must outlive the texture (it's a constant).
    static Texture fromData(const char *name, const TextureData &data)
    {
        return Texture(name, data.width, data.height, nullptr, &data);
    }

    // A sprite image filled at run time (ImageTexture, render/textures/image_texture.h): like fromData, but
    // `data` is the caller's to change (then imageChanged()), and its palette takes a slot of its
    // own on each screen, never shared with a texture of the same colours.
    static Texture image(const char *name, const TextureData &data)
    {
        return Texture(name, data);
    }

    // A bitmap drawn at run time (CanvasTexture, render/textures/canvas_texture.h): `pixels` (width x
    // height, at most 256 x 256) are bitmap palette entries (render/textures/bitmap_palette.h), the
    // canvas's to change; it marks the rows it changed (markDrawn).
    static Texture canvas(const char *name, int width, int height, uint8_t *pixels)
    {
        return Texture(name, width, height, pixels);
    }

    // A picture with a 15-bit colour per pixel (bit 15 set: opaque) for a Camera layer, 256 pixels wide and
    // at most 192 high. It has nothing to show until showDirect().
    static Texture directColor(const char *name, int height);

    Texture(const Texture &) = delete; // reference counts must not be duplicated
    Texture &operator=(const Texture &) = delete;
    ~Texture(); // leaves the list of textures

    // Every texture in the program, by name: scene files name textures, and
    // the loader looks them up here. (registry::verify() checks for duplicates.)
    static Texture *find(uint32_t id); // core::hashName(name); nullptr if unknown
    static Texture *find(const char *name);
    static Texture *first();           // walk with next(); the order is unspecified
    Texture *next() const { return next_; }
    uint32_t id() const { return id_; }

    const char *name() const { return name_; }
    int width() const { return width_; }
    int height() const { return height_; }
    SpriteFormat format() const { return data_ ? data_->format : SpriteFormat::Bpp8; }
    int frameCount() const { return data_ ? data_->frameCount : 1; }
    int frameTicks(int frame) const { return data_ ? data_->frameTicks[frame] : 1; }
    int animationCount() const { return data_ ? data_->animationCount : 0; }
    const TextureAnimation &animation(int i) const { return data_->animations[i]; }
    const TextureAnimation *findAnimation(const char *name) const; // nullptr if it has none of that name
    const TextureData *data() const { return data_; } // nullptr: procedural
    TextureGenerator generator() const { return generate_; } // procedural: what draws it (tools draw it too)
    bool isBackground() const { return data_ && data_->kind == TextureKind::Background; }
    // The 3D form (render/textures/texture_3d_data.h); nullptr if the texture has none.
    const Texture3DData *texture3D() const { return data_ ? data_->texture3D : nullptr; }
    // Whether it can be shown by 2D nodes (false: an image imported for 3D only).
    bool has2D() const { return !data_ || data_->kind != TextureKind::Only3D; }
    // A bitmap (a Bitmap layer's): imported (TextureKind::Bitmap) or a canvas.
    bool isBitmap() const { return canvas_ || (data_ && data_->kind == TextureKind::Bitmap); }
    // A Camera layer's (Texture::directColor).
    bool isDirectColor() const { return directColor_; }
    const uint16_t *directPixels() const { return directPixels_; }
    // A new picture to show, as a new bitmapVersion() with every row changed; nullptr: nothing. The pixels
    // must stay as they are until the next call, and the frame it is called in has been presented.
    void showDirect(const uint16_t *pixels);
    // Nine-patch art (NinePatchRect): its frames are pieces of their own sizes; no quad form.
    const NinePatchData *ninePatch() const { return data_ ? data_->ninePatch : nullptr; }
    // A frame's size: the texture's, or a nine-patch piece's.
    int frameWidth(int frame) const { return ninePatch() ? ninePatch()->pieces[frame].width : width_; }
    int frameHeight(int frame) const { return ninePatch() ? ninePatch()->pieces[frame].height : height_; }

    // Bitmaps: the pixels as bitmap palette entries (render/textures/bitmap_palette.h; an imported one's
    // remapped when first acquired), and which rows changed. Each change is a version; the
    // renderer copies the rows changed since the version a layer shows (all, if it's further
    // behind than one). commitDrawn() turns the rows drawn since the last call into a version
    // (the renderer calls it once per frame).
    const uint8_t *bitmapPixels() const { return bitmapPixels_; }
    uint32_t bitmapVersion() const { return bitmapVersion_; }
    int changedTop() const { return changedTop_; }
    int changedBottom() const { return changedBottom_; }
    void markDrawn(int top, int bottom);
    void commitDrawn();

    // Reference counting per screen (called by Sprite2D and Background2D as they
    // enter/leave the tree).
    void acquire(Engine engine); // first user on a screen: generate + upload
    void release(Engine engine); // last user gone: free the VRAM
    // After a screen plan change emptied the screen's tile pool (render/textures/screen_plan_change.h):
    // every background texture in use there uploads its tiles again.
    static void relayout(Engine engine);
    // After a VRAM recipe change emptied the screen's sprite memory: every sprite texture in use
    // there uploads its tiles again (its palette slot stays).
    static void reuploadSprites(Engine engine);
    // An image texture's pixels or colours changed (Texture::image): wherever it's in use, its tiles
    // are written again in place and its palette slot uploaded again (its quad form too).
    void imageChanged();

    // For a fromData texture whose `data` its owner changes (SpriteText, render/2d/sprite_text.h). Its tiles
    // changed: they are written again wherever it's in use, its palette left alone. Its size changed
    // (a hardware sprite size; `data` already has it): only while nothing uses it.
    void tilesChanged();
    void setSize(int width, int height);
    // Changes with the pixels, and is never the same for two textures: what a copy of the pixels was
    // made from (render/2d/bitmap_sprites.h), also when a texture takes a freed one's address.
    uint32_t pixelsVersion() const { return pixelsVersion_; }

    // The quad form (2D drawn through 3D, docs/learning/3d.html section 5g): the texture's frames in 3D
    // texture memory, for the main engine's sprites drawn as quads. A sprite texture acquired on the
    // main engine holds it too (made from its 2D tiles); acquireQuad alone is for images that have
    // only a 3D form or are larger than a sprite (hasOamForm false). Uploaded only while the VRAM
    // recipe gives 3D texture memory (a recipe change uploads again: reuploadSprites).
    void acquireQuad();
    void releaseQuad();
    bool quadReady() const { return quad_.current(); }
    // Tooling (the resource monitor): where the quad form is in 3D memory, and how many hold it.
    const UploadedTexture3D &quadUpload() const { return quad_; }
    int quadUsers() const { return quadUsers_; }
    uint32_t quadImage(int frame) const { return textures_3d::frameParameter(quad_, quadFrameBytes_, frame); }
    uint32_t quadPalette() const { return quad_.paletteParameter; }
    // Whether a sprite can show it through OAM (a sprite size with a 2D form); else only as a quad.
    bool hasOamForm() const
    {
        return has2D() && !isBackground() && !isBitmap() && !directColor_ && (ninePatch() || isLegalSize(width_, height_));
    }
    // Whether it can be shown as a quad at all (OAM form or a stored 3D form).
    bool hasQuadForm() const { return hasOamForm() || texture3D() != nullptr; }

    int users(Engine engine) const { return users_[int(engine)]; }
    // Where frame `frame` is in this engine's sprite VRAM (invalid if not uploaded there).
    // For a background: its first tile in the engine's image tile pool.
    TileHandle tiles(Engine engine, int frame = 0) const
    {
        const TileHandle t = tiles_[int(engine)];
        if (!t.valid())
            return t;
        return TileHandle{t.value + (ninePatch() ? ninePatch()->pieces[frame].block
                                                 : frame * spriteBlocks(width_, height_, format()))};
    }
    // The palette slot it uses on that engine (render/textures/sprite_palettes.h): for a
    // procedural texture always 0, the shared palette. For a background: its
    // extended background palette.
    int paletteSlot(Engine engine) const { return paletteSlot_[int(engine)]; }

    static constexpr bool isLegalSize(int width, int height)
    {
        switch ((width << 8) | height)
        {
        case (8 << 8) | 8:   case (16 << 8) | 16: case (32 << 8) | 32: case (64 << 8) | 64:
        case (16 << 8) | 8:  case (32 << 8) | 8:  case (32 << 8) | 16: case (64 << 8) | 32:
        case (8 << 8) | 16:  case (8 << 8) | 32:  case (16 << 8) | 32: case (32 << 8) | 64:
            return true;
        }
        return false;
    }

    // Rearrange row-by-row pixels into the hardware's tile order: 8x8 tiles,
    // left to right and top to bottom, each tile's 64 pixels row by row.
    static void toTiles(const uint8_t *rows, uint8_t *tiles, int width, int height);

private:
    // Private: callers say which pixel source they mean via a named constructor.
    // Joins the list of textures (texture.cpp).
    Texture(const char *name, int width, int height, TextureGenerator generate, const TextureData *data);
    Texture(const char *name, int width, int height, uint8_t *canvasPixels) // a canvas
        : Texture(name, width, height, nullptr, nullptr)
    {
        bitmapPixels_ = canvasPixels;
        canvas_ = true;
    }
    struct DirectColor {};
    Texture(const char *name, int height, DirectColor) : Texture(name, 256, height, nullptr, nullptr)
    {
        directColor_ = true;
    }
    Texture(const char *name, const TextureData &imageData) // an image texture
        : Texture(name, imageData.width, imageData.height, nullptr, &imageData)
    {
        ownPalette_ = true;
    }

    const char *name_;
    uint32_t id_;
    Texture *next_ = nullptr;
    int width_, height_;
    TextureGenerator generate_;
    const TextureData *data_;
    uint16_t users_[ENGINE_COUNT] = {0, 0};
    uint8_t paletteSlot_[ENGINE_COUNT] = {0, 0};
    TileHandle tiles_[ENGINE_COUNT];
    // Bitmaps.
    uint8_t *bitmapPixels_ = nullptr; // a canvas's, or an imported one's remapped copy
    bool canvas_ = false;
    bool directColor_ = false;
    const uint16_t *directPixels_ = nullptr;
    bool ownPalette_ = false; // an image texture's: an exclusive palette slot (Texture::image)
    uint32_t bitmapVersion_ = 1;
    int16_t changedTop_ = 0, changedBottom_ = 0;  // the rows of the current version's change
    int16_t drawnTop_ = 0, drawnBottom_ = 0;      // drawn since commitDrawn
    uint8_t entries_[256] = {};                   // an imported bitmap: palette index -> bitmap palette entry
    int copyBlock_ = -1;                          // its copy's first block in the BitmapMemory
    void acquireBitmap();
    void releaseBitmap();
    void uploadSprite(Engine engine);
    // Quad form.
    UploadedTexture3D quad_;
    int32_t quadFrameBytes_ = 0;
    uint16_t quadUsers_ = 0;
    uint32_t pixelsVersion_ = 0;
    void uploadQuad();
};
