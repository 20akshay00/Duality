# Writing guide

These rules cover every page a person reads: the internals pages, the reference, guides, the README,
and commit messages. The onboarding course follows them too, and adds its own tone rules (see
docs/docs-site-plan.md, *Writing rules*). They are adapted from Godot's documentation guidelines.

## Sentences

- Use the active voice. Write "The renderer sorts sprites by `zIndex`" and avoid "Sprites are sorted".
- Use a precise verb instead of a general verb with an adverb. "Copies" beats "moves over quickly".
- Cut filler words such as *just*, *simply*, *easy*, *obvious*, *basically*, *actually*, *clearly*,
  *very* and *really*. If a step is easy, the reader will notice.
- Name the thing. A sentence that starts with "This" or "It" should make clear which thing it means, and
  when it doesn't, repeat the noun.
- Give each paragraph one idea in two to five sentences. Vary sentence length. A sentence under five
  words is fine once a page, not as a habit.
- Spell out acronyms the first time they appear on a page.
- Use the Oxford comma, and write "the node's parent" instead of "the parent of the node".

## Patterns to avoid

These are habits of machine-written prose. Readers spot them quickly and stop trusting the page.

- Contrast framing, as in "not X, but Y", "it isn't X, it's Y" or "less about X, more about Y". State
  what the thing is. Mention the alternative only when a reader would really expect it.
- A colon used as a reveal, as in "The fix is simple: flush the cache." Write "Flushing the cache fixes
  it." Use a colon only to introduce a list, a table, a code block or a quoted item.
- Em dashes. Use a comma, parentheses or a new sentence instead.
- Triplets added for rhythm ("fast, small, and reliable") when the page only supports one of the claims.
- A bold phrase at the start of a paragraph or list item. Bold marks a term at its definition, or a rule
  that must not be missed.
- Openers and closers that say nothing, such as "This page covers", "It's worth noting that",
  "In short" or "Let's dive in". Start with the first fact and stop after the last one.
- Promotional adjectives such as *powerful*, *robust*, *seamless*, *elegant* and *blazing fast*. Give a
  number or a concrete limit instead.

## Internals pages

- Open each section with what the part is and what it does, in the present tense. "SceneTree owns the
  nodes of the running scene and calls their `process()` once a frame."
- Describe the design as it is now. Leave out how it got here ("in Phase 7 we added"). History lives in
  git and in the decisions log.
- Write in the third person ("the engine", "a game"), and use "you" only for steps the reader performs.
- State a decision in one paragraph: what was chosen, why, and which alternative was rejected along with
  what it would have cost. Keep the trade-off concrete. "Loading a scene stalls the game until it is in
  memory" is better than "has some performance implications".
- End a subsystem's page with the folders that hold its code.
- Use bullets for enumerations and criteria, numbered lists for ordered steps, and tables for
  comparisons. Reasoning belongs in prose.
