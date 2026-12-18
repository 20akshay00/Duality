#include "duality/asset_pipeline/fonts/font_converter.h"

#include "duality/asset_pipeline/project/text_file.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace {

constexpr int FIRST = FONT_FIRST_CHAR, COUNT = FONT_CHAR_COUNT;

// "fonts/ark12.font.json" -> "ark12"; the folder, for relative sources.
std::string fontName(const std::string &path)
{
    size_t slash = path.find_last_of("/\\");
    std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    const std::string suffix = ".font.json";
    if (file.size() > suffix.size() && file.compare(file.size() - suffix.size(), suffix.size(), suffix) == 0)
        return file.substr(0, file.size() - suffix.size());
    return "";
}

std::string folderOf(const std::string &path)
{
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? "" : path.substr(0, slash + 1);
}

bool isIdentifier(const std::string &s)
{
    if (s.empty() || !(std::isalpha(uint8_t(s[0])) || s[0] == '_'))
        return false;
    for (char c : s)
        if (!(std::isalnum(uint8_t(c)) || c == '_'))
            return false;
    return true;
}

} // namespace

bool parseBdf(const std::string &text, BdfFont &out, std::vector<std::string> &errors)
{
    std::istringstream in(text);
    std::string line;
    int lineNo = 0;
    bool sawStart = false;
    int code = -1;       // the current glyph's ENCODING
    BdfGlyph glyph;
    int bitmapRow = -1;  // >= 0 while reading BITMAP rows
    int asciiFound = 0;  // characters 32..126 read so far
    size_t before = errors.size();

    auto fail = [&](const std::string &message) {
        errors.push_back("line " + std::to_string(lineNo) + ": " + message);
    };

    while (std::getline(in, line))
    {
        lineNo++;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::istringstream words(line);
        std::string key;
        words >> key;
        if (key == "STARTFONT")
            sawStart = true;
        else if (key == "STARTCHAR")
        {
            code = -1;
            glyph = BdfGlyph{};
            bitmapRow = -1;
        }
        else if (key == "ENCODING")
            words >> code;
        else if (key == "DWIDTH")
            words >> glyph.advance;
        else if (key == "BBX")
        {
            if (!(words >> glyph.width >> glyph.height >> glyph.xOffset >> glyph.yOffset) || glyph.width < 0 ||
                glyph.height < 0 || glyph.width > 32 || glyph.height > 32)
                fail("bad BBX");
        }
        else if (key == "BITMAP")
        {
            bitmapRow = 0;
            glyph.rows.assign(size_t(glyph.height), std::vector<bool>(size_t(glyph.width), false));
        }
        else if (key == "ENDCHAR")
        {
            if (bitmapRow >= 0 && bitmapRow != glyph.height)
                fail("glyph " + std::to_string(code) + " has " + std::to_string(bitmapRow) + " bitmap rows, BBX says " +
                     std::to_string(glyph.height));
            if (code >= FIRST && code < FIRST + COUNT && !out.present[code - FIRST])
            {
                out.glyphs[code - FIRST] = glyph;
                out.present[code - FIRST] = true;
                if (code - FIRST < FONT_ASCII_COUNT)
                    asciiFound++;
            }
            // Big fonts (Ark Pixel has 26,000 glyphs) list their glyphs by code: stop reading
            // past Latin-1 once all of ASCII is here.
            if (code > 255 && asciiFound == FONT_ASCII_COUNT)
                break;
            bitmapRow = -1;
        }
        else if (bitmapRow >= 0 && bitmapRow < glyph.height)
        {
            // One row of hex digits; the first digit's top bit is the leftmost pixel.
            for (int x = 0; x < glyph.width; x++)
            {
                size_t digit = size_t(x / 4);
                if (digit >= key.size() || !std::isxdigit(uint8_t(key[digit])))
                {
                    fail("glyph " + std::to_string(code) + ": bad bitmap row '" + key + "'");
                    break;
                }
                int value = std::stoi(key.substr(digit, 1), nullptr, 16);
                glyph.rows[size_t(bitmapRow)][size_t(x)] = (value >> (3 - x % 4)) & 1;
            }
            bitmapRow++;
        }
    }
    if (!sawStart)
        errors.push_back("not a BDF file (no STARTFONT)");
    return errors.size() == before;
}

bool bakeFont(const BdfFont &bdf, FontStyle style, const std::string &name, BakedFont &out,
              std::vector<std::string> &errors)
{
    const int questionMark = '?' - FIRST;
    if (!bdf.present[questionMark])
    {
        errors.push_back("the font has no '?' (used for missing characters)");
        return false;
    }

    // The line: from the highest ASCII glyph top to the lowest ASCII glyph bottom (baseline at
    // `top`). Accents above capitals and cedillas reach past it, so the line's height (and every
    // layout made with it) stays what it was before Latin-1.
    int top = 0, bottom = 0;
    for (int i = 0; i < FONT_ASCII_COUNT; i++)
        if (bdf.present[i] && bdf.glyphs[i].height > 0)
        {
            top = std::max(top, bdf.glyphs[i].yOffset + bdf.glyphs[i].height);
            bottom = std::max(bottom, -bdf.glyphs[i].yOffset);
        }
    const int pad = style == FontStyle::Plain ? 0 : 1;

    out = BakedFont{};
    out.name = name;
    out.lineHeight = top + bottom + 2 * pad;
    for (int i = 0; i < COUNT; i++)
    {
        if (!bdf.present[i] && i > questionMark) // 127..159 and letters the font lacks: '?''s image, once
        {
            out.glyphs.push_back(out.glyphs[size_t(questionMark)]);
            continue;
        }
        const BdfGlyph &g = bdf.glyphs[bdf.present[i] ? i : questionMark];
        FontGlyph fg{};
        fg.advance = uint8_t(std::clamp(g.advance, 0, 255));
        if (g.width == 0 || g.height == 0)
        {
            out.glyphs.push_back(fg); // a space: no image
            continue;
        }
        const int w = g.width + 2 * pad, h = g.height + 2 * pad;
        // Image position: the bitmap's top-left is at x = xOffset from the pen, and
        // pad + top - (yOffset + height) below the line's top (the line includes the
        // padding); the image adds `pad` pixels around the bitmap.
        fg.x = int8_t(g.xOffset - pad);
        fg.y = int8_t(top - (g.yOffset + g.height));
        fg.width = uint8_t(w);
        fg.height = uint8_t(h);
        if (out.pixels.size() > 0xFFFF)
        {
            errors.push_back("too much glyph data (over 64 KB)");
            return false;
        }
        fg.offset = uint16_t(out.pixels.size());

        std::vector<int> image(size_t(w * h), 0);
        auto put = [&](int x, int y, int v) {
            if (x >= 0 && y >= 0 && x < w && y < h && (image[size_t(y * w + x)] == 0 || v == Font::INK))
                image[size_t(y * w + x)] = v;
        };
        for (int y = 0; y < g.height; y++)
            for (int x = 0; x < g.width; x++)
                if (g.rows[size_t(y)][size_t(x)])
                {
                    if (style == FontStyle::Outline)
                        for (int dy = -1; dy <= 1; dy++)
                            for (int dx = -1; dx <= 1; dx++)
                                put(pad + x + dx, pad + y + dy, Font::EDGE);
                    else if (style == FontStyle::Shadow)
                        put(pad + x + 1, pad + y + 1, Font::EDGE);
                    put(pad + x, pad + y, Font::INK);
                }
        // Pack: 2 bits per pixel, leftmost in the low bits, rows padded to bytes.
        const int stride = (w + 3) / 4;
        for (int y = 0; y < h; y++)
            for (int b = 0; b < stride; b++)
            {
                uint8_t byte = 0;
                for (int k = 0; k < 4 && b * 4 + k < w; k++)
                    byte = uint8_t(byte | (image[size_t(y * w + b * 4 + k)] << (2 * k)));
                out.pixels.push_back(byte);
            }
        out.glyphs.push_back(fg);
    }
    return true;
}

bool convertFontFile(const std::string &path, BakedFont &out, std::vector<std::string> &errors)
{
    size_t before = errors.size();
    auto fail = [&](const std::string &message) { errors.push_back(path + ": error: " + message); };

    std::string name = fontName(path);
    if (!isIdentifier(name))
    {
        fail("font files are named NAME.font.json, NAME being letters, digits and _");
        return false;
    }
    std::string text;
    if (!readTextFile(path, text))
    {
        fail("can't read the file");
        return false;
    }
    nlohmann::json j = nlohmann::json::parse(text, nullptr, false, true); // allow // comments
    if (j.is_discarded() || !j.is_object())
    {
        fail("not a JSON object");
        return false;
    }
    for (auto it = j.begin(); it != j.end(); ++it)
        if (it.key() != "source" && it.key() != "style")
            fail("unknown key \"" + it.key() + "\" (a font has \"source\" and \"style\")");

    FontStyle style = FontStyle::Plain;
    std::string styleName = j.contains("style") && j["style"].is_string() ? j["style"].get<std::string>() : "plain";
    if (styleName == "shadow")
        style = FontStyle::Shadow;
    else if (styleName == "outline")
        style = FontStyle::Outline;
    else if (styleName != "plain")
        fail("\"style\" is \"plain\", \"shadow\" or \"outline\", not \"" + styleName + "\"");

    if (!j.contains("source") || !j["source"].is_string())
    {
        fail("needs \"source\": the path of a .bdf file, relative to this file");
        return false;
    }
    std::string source = folderOf(path) + j["source"].get<std::string>();
    std::string bdfText;
    if (!readTextFile(source, bdfText))
    {
        fail("can't read the source " + source);
        return false;
    }
    BdfFont bdf;
    std::vector<std::string> bdfErrors;
    parseBdf(bdfText, bdf, bdfErrors);
    for (const std::string &e : bdfErrors)
        fail(source + ": " + e);
    if (errors.size() != before)
        return false;
    std::vector<std::string> bakeErrors;
    if (!bakeFont(bdf, style, name, out, bakeErrors))
        for (const std::string &e : bakeErrors)
            fail(e);
    return errors.size() == before;
}

std::string fontToCpp(const BakedFont &font)
{
    const std::string &n = font.name;
    std::string cpp = "\n// font '" + n + "': line " + std::to_string(font.lineHeight) + " px, " +
                      std::to_string(font.pixels.size()) + " bytes of glyph images\n";
    cpp += "static const uint8_t font_" + n + "_pixels[] = {";
    for (size_t i = 0; i < font.pixels.size(); i++)
    {
        char hex[8];
        std::snprintf(hex, sizeof hex, "0x%02x,", font.pixels[i]);
        cpp += (i % 16 == 0 ? "\n    " : " ") + std::string(hex);
    }
    if (font.pixels.empty())
        cpp += "0";
    cpp += "\n};\nstatic const FontGlyph font_" + n + "_glyphs[] = {\n";
    for (size_t i = 0; i < font.glyphs.size(); i++)
    {
        const FontGlyph &g = font.glyphs[i];
        char row[96];
        const int c = int(i) + FIRST;
        const std::string shown = c == '\\' ? "'\\\\'" : c < 127 ? "'" + std::string(1, char(c)) + "'" : std::to_string(c);
        std::snprintf(row, sizeof row, "    {%d, %d, %d, %d, %d, %d}, // %s\n", g.x, g.y, g.width, g.height, g.advance,
                      g.offset, shown.c_str());
        cpp += row;
    }
    cpp += "};\nFont font_" + n + "(\"" + n + "\", " + std::to_string(font.lineHeight) + ", " +
           std::to_string(FIRST) + ", " + std::to_string(font.glyphs.size()) + ", font_" + n + "_glyphs, font_" + n +
           "_pixels);\n";
    return cpp;
}

GeneratedCpp makeFontsCpp(const std::vector<std::string> &fontJsonPaths, std::vector<std::string> &names)
{
    GeneratedCpp out;
    out.cpp = "// Generated by dlscene from the .font.json files. Do not edit.\n\n"
              "#include \"duality/render/text/font.h\"\n\n#include <cstdint>\n";
    for (const std::string &path : fontJsonPaths)
    {
        BakedFont font;
        if (!convertFontFile(path, font, out.errors))
            continue;
        if (std::find(names.begin(), names.end(), font.name) != names.end())
        {
            out.errors.push_back(path + ": error: a font named '" + font.name +
                                 "' exists already (the engine's fonts are in fonts/)");
            continue;
        }
        names.push_back(font.name);
        out.cpp += fontToCpp(font);
    }
    return out;
}
