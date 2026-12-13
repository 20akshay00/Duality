VAR trust = 0
VAR has_lantern = false
VAR visits = 0

-> tower

=== tower ===
~ visits = visits + 1
{visits > 1: The wizard looks up again. #speaker:wizard #portrait:tired}
{visits == 1: The tower is cold. A candle gutters on the desk. #speaker:narrator}
Ah. You're the new familiar. #speaker:wizard #portrait:neutral
* [Bow politely.]
    ~ trust = trust + 2
    Manners! How rare. #speaker:wizard #portrait:pleased
* [Hiss at him.]
    ~ trust = trust - 1
    Charming. Truly. #speaker:wizard #portrait:annoyed
* {has_lantern} [Offer the lantern.]
    ~ trust = trust + 5
    Oh, you found it! #speaker:wizard #portrait:pleased
- -> errand

=== errand ===
I need three things from the cellar: salt, a toad, and silence. #speaker:wizard
{trust >= 2: Take your time. #speaker:wizard|Don't dawdle. #speaker:wizard}
+ [Ask about the toad.]
    The toad is a friend. Be polite to it. #speaker:wizard
    -> errand
+ [Ask how to carry silence.]
    {~Carefully.|In a jar.|You'll know.} #speaker:wizard #shake
    -> errand
+ {not has_lantern} [Look for a lantern first.]
    ~ has_lantern = true
    You find a brass lantern under the stairs. #speaker:narrator
    -> tower
+ [Go to the cellar.]
    -> cellar

=== cellar ===
The cellar smells of damp stone and old spells. #speaker:narrator #music:cellar
Trust: {trust}. Visits: {visits}. #debug
-> END
