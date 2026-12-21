// The talk scene's story (scenes/talk.scene.json, talk_box.scene.json, source/talk.h). Lines
// tagged `#speaker: Box` show in the bubble over the walking box; the others, and the choices, in
// the dialogue box below. A variable counts across the loop; the potion goes into the satchel
// scene's bag (give_item, F10b: source/talk.h names the bag) and the flag potions_asked counts the
// asking (F15: data/flags.json; source/talk.h saves and reads it); Goodbye ends it.
VAR asked = 0

-> start

=== start ===
This box down here is a [color=gold]DialogueBox[/color], one of duality's dialogue views. #speaker: Guide
And I'm a SpeechBubble! I show only lines tagged with my name. #speaker: Box
-> menu

=== menu ===
What would you like to know? #speaker: Guide
+ [About the bubble.]
    ~ asked = asked + 1
    I size myself to each line before it appears, so I never jump. #speaker: Box
    -> menu
+ [How often I asked.]
    You asked about the bubble {asked} {asked == 1: time|times}. #speaker: Guide
    -> menu
+ [A potion, please.]
    ~ temp given = give_item("potion", 1)
    ~ add_flag("potions_asked", 1)
    {given > 0: Here you are: your satchel holds {item_count("potion")} now.|Your satchel can't hold another potion.} #speaker: Guide
    -> menu
+ [Goodbye.]
    Goodbye! A starts the story again. #speaker: Narrator
    -> END
