#include "editor/panels/story/ink_language.h"

#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/panels/story/ink_tokens.h"

#include <string>

namespace {

using Index = TextEditor::PaletteIndex;

// Each ink token kind as one of the widget's palette entries (their names are a C++ editor's).
Index paletteIndex(InkTokenKind kind)
{
    switch (kind)
    {
    case InkTokenKind::Header: return Index::Keyword;
    case InkTokenKind::Choice: return Index::Punctuation;
    case InkTokenKind::Divert: return Index::KnownIdentifier;
    case InkTokenKind::Logic: return Index::Number;
    case InkTokenKind::Tag: return Index::String;
    case InkTokenKind::Markup: return Index::CharLiteral;
    case InkTokenKind::Comment: return Index::Comment;
    default: return Index::Default;
    }
}

// The widget asks for one token at a time, from `from` to the line's end; the line is cut whole
// (lines are short) and the token that holds `from` is given from there.
bool inkToken(const char *lineBegin, const char *from, const char *lineEnd, const char *&tokenBegin,
              const char *&tokenEnd, Index &index)
{
    const std::string line(lineBegin, lineEnd);
    const size_t at = size_t(from - lineBegin);
    bool inBlockComment = false; // the widget colours block comments itself
    for (const InkToken &t : inkTokens(line, inBlockComment))
        if (t.begin <= at && at < t.end)
        {
            tokenBegin = from;
            tokenEnd = lineBegin + t.end;
            index = paletteIndex(t.kind);
            return true;
        }
    return false;
}

} // namespace

TextEditor::LanguageDefinition inkLanguage()
{
    TextEditor::LanguageDefinition ink;
    ink.mName = "ink";
    ink.mTokenize = inkToken;
    ink.mCommentStart = "/*";
    ink.mCommentEnd = "*/";
    ink.mSingleLineComment = "//";
    ink.mPreprocChar = '\x01'; // ink has no preprocessor; '#' starts a tag
    ink.mAutoIndentation = true;
    ink.mCaseSensitive = true;
    return ink;
}

TextEditor::Palette inkPalette()
{
    using namespace monitor_style;
    TextEditor::Palette p = TextEditor::GetDarkPalette();
    auto set = [&p](Index i, ImU32 c) { p[size_t(i)] = c; };
    set(Index::Default, INK);
    set(Index::Identifier, INK);
    set(Index::Keyword, BOTTOM);
    set(Index::Punctuation, TOP);
    set(Index::KnownIdentifier, rgb(0xb99cff)); // lavender, as the Source view's literals
    set(Index::Number, WARN);
    set(Index::String, OK);
    set(Index::CharLiteral, FAINT);
    set(Index::Comment, MUTED);
    set(Index::MultiLineComment, MUTED);
    set(Index::Background, SUNK);
    set(Index::Cursor, INK);
    set(Index::Selection, (BOTTOM & 0x00FFFFFFu) | 0x50000000u);
    set(Index::LineNumber, FAINT);
    set(Index::CurrentLineFill, (RAISED & 0x00FFFFFFu) | 0x60000000u);
    set(Index::CurrentLineFillInactive, (RAISED & 0x00FFFFFFu) | 0x30000000u);
    set(Index::CurrentLineEdge, (LINE & 0x00FFFFFFu) | 0x80000000u);
    set(Index::ErrorMarker, (ERR & 0x00FFFFFFu) | 0x50000000u);
    return p;
}
