// The markup baker: a RichTextLabel's tags -> the codes the DS reads (render/text/markup_codes.h).
// Run on scene files' RichTextLabel text by the scene converter, and on ink stories' text by
// dlstory, so a tag error is a build error and the DS never parses a tag. PC only.
//
//     [color=#ffd040] or [color=gold] ... [/color]    [wait=0.5]    [speed=2] ... [/speed]
//     [event=door]    [lb] and [rb]: the characters '[' and ']'
//
// It needs nothing but the standard library and color_text, so dlstory links it on its own.
#pragma once

#include <string>

// Source text with tags -> baked text. False, with `error` saying which tag and why, if a tag is
// unknown or its value is out of range.
bool bakeMarkup(const std::string &source, std::string &baked, std::string &error);

// Baked text -> source text with tags (the editor shows a scene's text as it was written).
std::string unbakeMarkup(const std::string &baked);
