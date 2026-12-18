// The talk scene's story (scenes/talk.scene.json, source/talk.h): lines with a speaker tag, a
// choice that loops back, a variable counted across the loop, and an end.
VAR asked = 0

-> start

=== start ===
A box drawn from one 48-pixel image: its [color=gold]corners[/color] stay as drawn, its edges repeat. #speaker: Box
These lines come from an ink story, dialogue/talk.ink, played by a DialogueRunner. #speaker: Box
-> menu

=== menu ===
What would you like to know? #speaker: Box
+ [About the bubble.]
    ~ asked = asked + 1
    The bubble rides a ScreenAnchor2D, so it follows me in 3D. #speaker: Box
    -> menu
+ [How often I asked.]
    You asked about the bubble {asked} {asked == 1: time|times}. #speaker: Box
    -> menu
+ [Goodbye.]
    Goodbye! Y starts the story again. #speaker: Narrator
    -> END
