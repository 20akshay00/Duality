// Input and saves (course chapter 11, site/onboarding/input.md): an input action and its binding,
// the stylus, the lid, a name typed on the Keyboard, and all of it kept in save data.
//
// The game loads its save once, in ready(). Start (or OK) on the Keyboard keeps the typed name and
// stores; the "save" action (R, from input.json) stores too, and Select moves "save" between R and Y
// with input::bind. The binding is saved with the name, so it comes back on the next start. Closing
// the lid stores in onLidClosed(), which runs before the console sleeps. Each store is timed with
// platform::ticks() and the time shown on the top screen.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/keyboard.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/platform/platform.h" // ticks, ticksToMicros
#include "duality/save/save.h"

#include <cstdint>

/// What the example keeps between sessions.
struct CourseSave
{
    char name[13] = "PLAYER"; // at most 12 characters, the Keyboard's maxLength
    int stores = 0;           // times this save was stored
    int lidCloses = 0;        // times the lid was closed
    uint32_t saveButtons = 0; // input::buttons("save"); 0: input.json's binding
};
DL_SAVE(CourseSave, name, stores, lidCloses, saveButtons)

inline CourseSave courseSave;

/// Loads the save, shows the input, and stores when asked, when a name is typed and when the lid closes.
class InputSave : public Node2D
{
    DL_NODE(InputSave, Node2D)

public:
    /// The on-screen keyboard on the bottom screen.
    NodeRef<Keyboard> keyboard;
    /// The saved name and how many times the save was stored.
    NodeRef<Label> saved;
    /// What the last load or store returned.
    NodeRef<Label> status;
    /// Which button the "save" action is bound to.
    NodeRef<Label> binding;
    /// The stylus.
    NodeRef<Label> touchInfo;
    /// The lid.
    NodeRef<Label> lidInfo;

    void ready() override
    {
        const save::Result r = save::load(courseSave);
        if (courseSave.saveButtons != 0)
            input::bind("save", courseSave.saveButtons);
        keyboard->setText(courseSave.name);
        if (save::available())
            status->format("Load: %s", save::resultName(r));
        else
            status->setText("No SD card: nothing is saved");
        show();
    }

    /// Start or OK on the Keyboard: keep the typed name.
    void onSubmitted()
    {
        const char *typed = keyboard->text();
        size_t n = 0;
        for (; typed[n] && n < sizeof courseSave.name - 1; n++)
            courseSave.name[n] = typed[n];
        courseSave.name[n] = '\0';
        store();
    }

    void process() override
    {
        if (input::pressed("save"))
            store();
        if (input::pressed("rebind"))
        {
            const bool onR = input::buttons("save") == uint32_t(input::Button::R);
            input::bind("save", {onR ? input::Button::Y : input::Button::R});
            show();
        }
        if (input::lidJustOpened())
            show();

        const input::Touch &t = input::touch();
        if (t.held)
            touchInfo->format("Stylus at %d, %d (moved %d, %d)", t.x, t.y, t.dragX(), t.dragY());
        else if (t.released)
            touchInfo->format("Stylus lifted at %d, %d", t.x, t.y);
    }

    // The lid is closing: store now, before the console sleeps.
    void onLidClosed() override
    {
        courseSave.lidCloses++;
        store();
    }

private:
    void store()
    {
        courseSave.stores++;
        courseSave.saveButtons = input::buttons("save");
        const uint32_t t0 = platform::ticks();
        const save::Result r = save::store(courseSave);
        const uint32_t micros = platform::ticksToMicros(platform::ticks() - t0);
        status->format("Store: %s in %lu.%lu ms", save::resultName(r), (unsigned long)(micros / 1000),
                       (unsigned long)(micros / 100 % 10));
        show();
    }

    void show()
    {
        saved->format("%s, stored %d times", courseSave.name, courseSave.stores);
        binding->format("R: %s  Y: %s", input::buttons("save") == uint32_t(input::Button::R) ? "save" : "-",
                        input::buttons("save") == uint32_t(input::Button::Y) ? "save" : "-");
        lidInfo->format("Lid closed %d times", courseSave.lidCloses);
    }
};
