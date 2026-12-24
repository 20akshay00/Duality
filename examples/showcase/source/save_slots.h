// The save slots (scenes/save_slots.scene.json): three slots to choose, copy and erase, copied into the
// game by the editor (Templates > Menus) and then the game's own to restyle.
//
// The view knows which slots hold a save but not what is in one, so the game writes each slot's line and
// decides what choosing one does:
//
//     slots->slotShown.connect<&Title::onSlotShown>(this);
//     slots->slotChosen.connect<&Title::onSlotChosen>(this);
//
//     void onSlotShown(const char *slot, Label &line)  // for a slot with a save
//     {
//         Progress saved;
//         save::load(saved, slot);
//         line.format("World %d", saved.world);
//     }
//     void onSlotChosen(const char *slot)
//     {
//         progress = {};                    // an empty slot starts a new game
//         save::load(progress, slot);
//         currentSlot = slot;               // valid while this view lives: copy it to keep it
//     }
//
// It is a focus scope: showing it opens it and reads the slots. B or Back goes one step back, and from the
// first step hides it and emits `closed`. Copying and erasing ask first, with the focus on No.
//
// Its parts are found by name: Prompt (a Label), Slots/Slot0..N (Buttons, each with a Label "Line"), and
// the Buttons Copy, Erase, Back, Yes and No. For more slots, copy the last one.

#pragma once

#include "duality/core/assert.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/control.h"
#include "duality/save/save.h"

#include <cstdio>

/// Save slots to choose, copy and erase. Open them by showing the view; B or Back closes it.
class SaveSlots : public Control
{
    DL_NODE(SaveSlots, Control)

public:
    /// The slots' names without their number: "save" keeps the saves in save1, save2 and save3.
    const char *slotName = "save";

    /// A slot holding a save is about to show: write its line. Passes the slot's name for save::load, and
    /// the Label.
    Signal<const char *, Label &> slotShown;
    /// The player chose a slot, with a save or empty: its name, for save::load and save::store.
    Signal<const char *> slotChosen;
    /// The player backed out; the view is hidden already.
    Signal<> closed;

    static constexpr int MAX_SLOTS = 9;

    void ready() override
    {
        prompt_ = getNode<Label>("Prompt");
        for (Node &child : getNode<Node>("Slots")->children())
        {
            DL_ASSERT(count_ < MAX_SLOTS, "SaveSlots '%s': more than %d slots", name(), MAX_SLOTS);
            Slot &slot = slots_[count_++];
            slot.button = child.as<Button>();
            DL_ASSERT(slot.button, "SaveSlots '%s': Slots/%s is not a Button", name(), child.name());
            slot.line = slot.button->getNode<Label>("Line");
            std::snprintf(slot.name, sizeof slot.name, "%s%d", slotName, count_);
            slot.button->pressed.connect<&SaveSlots::onSlot>(this);
        }
        copy_ = getNode<Button>("Copy");
        erase_ = getNode<Button>("Erase");
        back_ = getNode<Button>("Back");
        yes_ = getNode<Button>("Yes");
        no_ = getNode<Button>("No");
        copy_->pressed.connect<&SaveSlots::onCopy>(this);
        erase_->pressed.connect<&SaveSlots::onErase>(this);
        back_->pressed.connect<&SaveSlots::goBack>(this);
        yes_->pressed.connect<&SaveSlots::onYes>(this);
        no_->pressed.connect<&SaveSlots::goBack>(this);
        cancelled.connect<&SaveSlots::goBack>(this);
        enter(Step::Choose);
    }

    void process() override
    {
        if (visible && !wasVisible_)
        {
            readSlots();
            enter(Step::Choose);
        }
        wasVisible_ = visible;
    }

private:
    enum class Step : uint8_t { Choose, CopyFrom, CopyTo, ConfirmCopy, EraseWhich, ConfirmErase };

    struct Slot
    {
        Button *button = nullptr;
        Label *line = nullptr;
        char name[33] = "";
        bool used = false;
    };

    void readSlots()
    {
        for (int i = 0; i < count_; i++)
        {
            Slot &slot = slots_[i];
            slot.used = save::exists(slot.name);
            slot.line->setText(slot.used ? "Saved game" : "Empty");
            if (slot.used)
                slotShown.emit(slot.name, *slot.line);
        }
    }

    // Each step's question, and the buttons that answer it. To translate them, use keys of strings.csv:
    // setText() looks one up, and format() takes tr("KEY").
    void enter(Step step)
    {
        step_ = step;
        switch (step)
        {
        case Step::Choose: prompt_->setText("Choose a slot"); break;
        case Step::CopyFrom: prompt_->setText("Copy which slot?"); break;
        case Step::CopyTo: prompt_->format("Copy slot %d to which slot?", from_ + 1); break;
        case Step::ConfirmCopy:
            prompt_->format(slots_[to_].used ? "Replace slot %d with slot %d?" : "Copy to slot %d from slot %d?", to_ + 1,
                            from_ + 1);
            break;
        case Step::EraseWhich: prompt_->setText("Erase which slot?"); break;
        case Step::ConfirmErase: prompt_->format("Erase slot %d for good?", from_ + 1); break;
        }
        const bool confirming = step == Step::ConfirmCopy || step == Step::ConfirmErase;
        copy_->visible = erase_->visible = step == Step::Choose;
        back_->visible = !confirming;
        yes_->visible = no_->visible = confirming;
        for (int i = 0; i < count_; i++) // the slots stay in view under the question, but can't be reached
            slots_[i].button->focusMode = confirming ? FocusMode::None : FocusMode::All;
    }

    // The slot pressed has the focus: A presses the focused one, and a tap focuses it first.
    void onSlot()
    {
        int i = 0;
        while (i < count_ && !slots_[i].button->hasFocus())
            i++;
        if (i == count_)
            return; // a tap while a question is open
        switch (step_)
        {
        case Step::Choose: slotChosen.emit(slots_[i].name); break;
        case Step::CopyFrom:
            if (!has(i))
                break;
            from_ = i;
            enter(Step::CopyTo);
            break;
        case Step::CopyTo:
            if (i == from_)
            {
                prompt_->setText("Choose another slot");
                break;
            }
            to_ = i;
            ask(Step::ConfirmCopy);
            break;
        case Step::EraseWhich:
            if (!has(i))
                break;
            from_ = i;
            ask(Step::ConfirmErase);
            break;
        case Step::ConfirmCopy:
        case Step::ConfirmErase: break;
        }
    }

    bool has(int i)
    {
        if (!slots_[i].used)
            prompt_->format("Slot %d is empty", i + 1);
        return slots_[i].used;
    }

    void ask(Step step)
    {
        enter(step);
        no_->grabFocus();
    }

    void onCopy() { choose(Step::CopyFrom); }
    void onErase() { choose(Step::EraseWhich); }
    void choose(Step step)
    {
        enter(step);
        slots_[0].button->grabFocus();
    }

    void onYes()
    {
        const bool copying = step_ == Step::ConfirmCopy;
        const save::Result result = copying ? save::copy(slots_[from_].name, slots_[to_].name) : save::erase(slots_[from_].name);
        readSlots();
        enter(Step::Choose);
        if (result != save::Result::Stored && result != save::Result::Erased)
            prompt_->setText("The card can't be written");
        slots_[copying ? to_ : from_].button->grabFocus();
    }

    void goBack()
    {
        switch (step_)
        {
        case Step::Choose:
            visible = false;
            closed.emit();
            break;
        case Step::CopyFrom:
            enter(Step::Choose);
            copy_->grabFocus();
            break;
        case Step::EraseWhich:
            enter(Step::Choose);
            erase_->grabFocus();
            break;
        case Step::CopyTo:
            enter(Step::CopyFrom);
            slots_[from_].button->grabFocus();
            break;
        case Step::ConfirmCopy:
            enter(Step::CopyTo);
            slots_[to_].button->grabFocus();
            break;
        case Step::ConfirmErase:
            enter(Step::EraseWhich);
            slots_[from_].button->grabFocus();
            break;
        }
    }

    Slot slots_[MAX_SLOTS];
    int count_ = 0;
    Label *prompt_ = nullptr;
    Button *copy_ = nullptr;
    Button *erase_ = nullptr;
    Button *back_ = nullptr;
    Button *yes_ = nullptr;
    Button *no_ = nullptr;
    Step step_ = Step::Choose;
    int from_ = 0; // the slot copied or erased
    int to_ = 0;   // the slot copied over
    bool wasVisible_ = false;
};
