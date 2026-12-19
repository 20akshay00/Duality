// The item functions (F10b), as a writer uses them: the build declares them, so this file
// doesn't. satchel.ink.json is inklecate's output for the build's copy (the declarations at its end).
VAR given = 0
Before: {item_count("potion")}.
~ given = give_item("potion", 3)
Given {given}, holding {item_count("potion")}.
{has_item("old_key"):The door opens.|The door is locked.}
* [Pay]
    Took {take_item("potion", 5)}, holding {item_count("potion")}.
    -> END
