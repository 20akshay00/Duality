// The options menu (scenes/options_menu.scene.json): music and effects volumes, text speed and language,
// copied into the game by the editor (Templates > Menus) and then the game's own to restyle. The title
// screen and the pause menu each hold one, hidden. What it changes is in source/game_options.h.
//
// It is a focus scope: showing it opens it. B or Back hides it, saves the options if they changed and
// emits `closed`. The sliders answer the d-pad's left and right and the stylus.
//
// The Language row shows only in a game whose strings.csv has two languages or more. It shows the text of
// the key LANGUAGE_NAME, for which each language's column gives its own name ("English", "Français"), or
// the column's code without that key.
//
// Its parts are found by name: Music, Effects and TextSpeed (each an HSlider with a Label "Value"),
// Language (a Button with a Label "Value") and Back. To hear the effects' volume while setting it, give
// the Effects slider a moveSound.

#pragma once

#include "game_options.h"

#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/h_slider.h"

#include <cstdio>
#include <cstring>

/// The options menu: volumes, text speed and language. Open it by showing it; B or Back closes it.
class OptionsMenu : public Control
{
    DL_NODE(OptionsMenu, Control)

public:
    /// The player left the menu; it is hidden already.
    Signal<> closed;

    void ready() override
    {
        loadGameOptions();
        saved_ = gameOptions;
        music_ = getNode<HSlider>("Music");
        effects_ = getNode<HSlider>("Effects");
        textSpeed_ = getNode<HSlider>("TextSpeed");
        language_ = getNode<Button>("Language");
        music_->setValue(gameOptions.musicVolume);
        effects_->setValue(gameOptions.effectsVolume);
        textSpeed_->setValue(gameOptions.textSpeed);
        language_->visible = translation::languageCount() > 1;
        showValues();

        music_->valueChanged.connect<&OptionsMenu::onSlider>(this);
        effects_->valueChanged.connect<&OptionsMenu::onSlider>(this);
        textSpeed_->valueChanged.connect<&OptionsMenu::onSlider>(this);
        language_->pressed.connect<&OptionsMenu::onLanguage>(this);
        getNode<Button>("Back")->pressed.connect<&OptionsMenu::close>(this);
        cancelled.connect<&OptionsMenu::close>(this);
    }

    /// Hides the menu and saves what changed.
    void close()
    {
        visible = false;
        if (differ(gameOptions, saved_))
        {
            // If the card can't be written, the options still hold until the console is turned off.
            save::store(gameOptions, GameOptions::SLOT);
            saved_ = gameOptions;
        }
        closed.emit();
    }

    void onLanguageChanged() override { showValues(); }

private:
    static bool differ(const GameOptions &a, const GameOptions &b)
    {
        return a.musicVolume != b.musicVolume || a.effectsVolume != b.effectsVolume || a.textSpeed != b.textSpeed ||
               std::strcmp(a.language, b.language) != 0;
    }

    void onSlider(fx12)
    {
        gameOptions.musicVolume = music_->value().toInt();
        gameOptions.effectsVolume = effects_->value().toInt();
        gameOptions.textSpeed = textSpeed_->value().toInt();
        gameOptions.applyVolumes();
        showValues();
    }

    // The next language of strings.csv. It takes over with the next frame, which calls onLanguageChanged().
    void onLanguage()
    {
        const int count = translation::languageCount();
        int next = 0;
        for (int i = 0; i < count; i++)
            if (std::strcmp(translation::languageAt(i), translation::language()) == 0)
                next = (i + 1) % count;
        std::snprintf(gameOptions.language, sizeof gameOptions.language, "%s", translation::languageAt(next));
        translation::setLanguage(gameOptions.language);
    }

    void showValues()
    {
        static constexpr const char *SPEEDS[] = {"Slow", "Normal", "Fast"}; // or keys of strings.csv
        music_->getNode<Label>("Value")->format("%d", gameOptions.musicVolume);
        effects_->getNode<Label>("Value")->format("%d", gameOptions.effectsVolume);
        textSpeed_->getNode<Label>("Value")->setText(SPEEDS[textSpeed_->value().toInt()]);
        const char *name = translation::find("LANGUAGE_NAME");
        language_->getNode<Label>("Value")->setText(name ? name : translation::language());
    }

    HSlider *music_ = nullptr;
    HSlider *effects_ = nullptr;
    HSlider *textSpeed_ = nullptr;
    Button *language_ = nullptr;
    GameOptions saved_; // as on the card
};
