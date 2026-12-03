"""The code colours of the docs site (piece S-4, docs/docs-site-plan.md), from the editor's palette
(docs/editor-identity.html): keywords pink, types cyan, strings green, numbers coral (the 3D
family's), preprocessor lavender (audio's), constants yellow, comments muted. The light steps are
darkened until each reaches 4.5:1 on the code background (#f3f1f6); the dark ones are the
editor's own on #1b1a20. conf.py names the two classes as pygments_style / pygments_dark_style.
"""

from pygments.style import Style
from pygments.token import (Comment, Error, Generic, Keyword, Name, Number, Operator, Punctuation,
                            String, Text, Token)


def _styles(ink, muted, kw, type_, string, number, preproc, const):
    return {
        Token: ink,
        Text: ink,
        Error: ink,  # Pygments' red box around tokens it can't place: noise in short examples
        Comment: f"italic {muted}",
        Comment.Preproc: f"noitalic {preproc}",
        Comment.PreprocFile: f"noitalic {string}",
        Keyword: kw,
        Keyword.Type: type_,
        Keyword.Constant: const,
        Name: ink,
        Name.Class: type_,
        Name.Namespace: type_,
        Name.Builtin: type_,
        Name.Function: ink,
        Name.Constant: const,
        String: string,
        String.Escape: const,
        Number: number,
        Operator: ink,
        Operator.Word: kw,
        Punctuation: ink,
        Generic.Prompt: f"bold {muted}",
        Generic.Output: muted,
        Generic.Heading: f"bold {ink}",
        Generic.Subheading: f"bold {type_}",
        Generic.Inserted: string,
        Generic.Deleted: kw,
        Generic.Emph: "italic",
        Generic.Strong: "bold",
    }


class DualityLight(Style):
    name = "duality-light"
    background_color = "#f3f1f6"
    highlight_color = "#d42f7c22"
    line_number_color = "#9a95a6"
    styles = _styles(ink="#1d1b22", muted="#6a6575", kw="#b8286b", type_="#076f80", string="#267540",
                     number="#a8461a", preproc="#6e45b8", const="#8a5d00")


class DualityDark(Style):
    name = "duality-dark"
    background_color = "#1b1a20"
    highlight_color = "#ff74b024"
    line_number_color = "#6f6a7b"
    styles = _styles(ink="#ebe8f1", muted="#8c879a", kw="#ff74b0", type_="#57d4e5", string="#79d68c",
                     number="#ff8f5c", preproc="#b99cff", const="#f2c55c")
