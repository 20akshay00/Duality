// Preprocessor helpers.
//
// DL_FOR_EACH(macro, a, b, c) expands to macro(a) macro(b) macro(c): a macro applied
// to each argument of a list (up to 256). DL_SAVE uses it to turn a list of member
// names into field records.
//
// How it works. A macro can't call itself: while `X` is being expanded, the name X
// inside its result is left alone ("painted blue"). The trick defers the recursive
// call: DL_FOR_EACH_STEP expands to `DL_FOR_EACH_AGAIN DL_PARENS (macro, rest)`,
// in which DL_FOR_EACH_AGAIN isn't followed by `(` yet, so it isn't expanded in
// this pass. Each further pass over the text (forced by DL_EXPAND, which rescans
// its argument 4 x 4 x 4 x 4 = 256 times) expands it into one more step.
// __VA_OPT__ (C++20) stops the chain when no arguments are left.

#pragma once

#define DL_PARENS ()

#define DL_EXPAND(...) DL_EXPAND4(DL_EXPAND4(DL_EXPAND4(DL_EXPAND4(__VA_ARGS__))))
#define DL_EXPAND4(...) DL_EXPAND3(DL_EXPAND3(DL_EXPAND3(DL_EXPAND3(__VA_ARGS__))))
#define DL_EXPAND3(...) DL_EXPAND2(DL_EXPAND2(DL_EXPAND2(DL_EXPAND2(__VA_ARGS__))))
#define DL_EXPAND2(...) DL_EXPAND1(DL_EXPAND1(DL_EXPAND1(DL_EXPAND1(__VA_ARGS__))))
#define DL_EXPAND1(...) __VA_ARGS__

#define DL_FOR_EACH(macro, ...) __VA_OPT__(DL_EXPAND(DL_FOR_EACH_STEP(macro, __VA_ARGS__)))
#define DL_FOR_EACH_STEP(macro, first, ...) macro(first) __VA_OPT__(DL_FOR_EACH_AGAIN DL_PARENS(macro, __VA_ARGS__))
#define DL_FOR_EACH_AGAIN() DL_FOR_EACH_STEP
