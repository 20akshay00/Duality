// Letters (scenes/letters.scene.json, the bottom screen; not in the hub: `run pc letters`, `build
// START_SCENE=letters START_SCENE_OTHER=`): the game's own files in the ROM (rom::). It lists files/letters/
// and shows one letter at a time, so a text file added to the folder appears here without a line of code.

#pragma once

#include "look.h"

#include "duality/core/debug.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/platform/rom.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

/// Reads the letters in files/letters/ and shows them one by one.
class Letters : public Node2D
{
    DL_NODE(Letters, Node2D)

public:
    /// The line naming the letter's file.
    NodeRef<Label> heading;
    /// The letter's text.
    NodeRef<RichTextLabel> body;
    /// The line with the file's size and checksum.
    NodeRef<Label> report;

    /// How many letters the folder holds.
    int count = 0;
    /// The size of the letter shown, in bytes.
    int bytes = 0;
    /// A checksum of the letter shown (Adler-32), to compare consoles.
    int checksum = 0;

    void ready() override
    {
        setLook(rgb15(5, 4, 3));
        rom::listFolder("letters", [&](const char *name, bool isFolder) {
            if (!isFolder && count < MAX_LETTERS && std::strlen(name) < sizeof names_[0])
                std::strcpy(names_[count++], name);
        });
        // The folder's order differs between the PC and the DS.
        std::sort(order_, order_ + count, [&](uint8_t a, uint8_t b) { return std::strcmp(names_[a], names_[b]) < 0; });
        show(0);
    }

    void process() override
    {
        if (input::pressed("back"))
            backToHub();
        else if (input::pressed("ui_right"))
            show(shown_ + 1);
        else if (input::pressed("ui_left"))
            show(shown_ - 1);
    }

private:
    static constexpr int MAX_LETTERS = 8;

    void show(int letter)
    {
        if (letter < 0 || letter >= count)
            return;
        shown_ = letter;
        const char *name = names_[order_[letter]];
        char path[48];
        std::snprintf(path, sizeof path, "letters/%s", name);

        // In pieces, as a file larger than its buffer would be read.
        char text[RichTextLabel::MAX_BYTES + 1];
        uint8_t piece[256];
        uint32_t a = 1, b = 0;
        int length = 0;
        bytes = 0;
        for (int n; (n = rom::read(path, uint32_t(bytes), piece, sizeof piece)) > 0; bytes += n)
            for (int i = 0; i < n; i++)
            {
                a = (a + piece[i]) % 65521;
                b = (b + a) % 65521;
                if (length < RichTextLabel::MAX_BYTES)
                    text[length++] = char(piece[i]);
            }
        text[length] = '\0';
        checksum = int(b << 16 | a);

        heading->format("%s  %d/%d", name, letter + 1, count);
        body->setText(text);
        report->format("%d of %d bytes, checksum %08x", bytes, rom::size(path), unsigned(checksum));
        debug::log("letters: %s, %d of %d bytes, checksum %08x", path, bytes, rom::size(path), unsigned(checksum));
    }

    char names_[MAX_LETTERS][32] = {};
    uint8_t order_[MAX_LETTERS] = {0, 1, 2, 3, 4, 5, 6, 7};
    int shown_ = 0;
};
