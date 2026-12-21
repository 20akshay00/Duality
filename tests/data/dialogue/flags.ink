// The flag functions (F15), as a writer uses them: the build declares them, so this file doesn't.
// flags.ink.json is inklecate's output for the build's copy (the declarations at its end).
{get_flag("boss_beaten"):The boss is gone.|The boss waits.}
~ set_flag("boss_beaten", true)
Visits: {add_flag("smith_visits", 2)}.
{get_flag("boss_beaten"):Now it is gone.|Still there.}
-> END
