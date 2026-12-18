// The talk scene's story (scenes/talk.scene.json, talk_box.scene.json, source/talk.h). Lines
// tagged `#speaker: Box` show in the bubble over the walking box; the others, and the choices, in
// the dialogue box below. A variable counts across the loop; Goodbye ends it.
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
+ [Goodbye.]
    Goodbye! A starts the story again. #speaker: Narrator
    -> END
