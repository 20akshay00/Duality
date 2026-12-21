// talk.ink in French: a DialogueRunner naming "talk" plays this one while the language is fr
// (strings.csv's column). The same knots, choices and variable; only the text differs.
VAR asked = 0

-> start

=== start ===
À partir d'une image de 48 pixels : les [color=gold]coins[/color] restent tels quels, les bords se répètent. #speaker: Boîte
Ces répliques viennent d'une histoire ink, dialogue/talk.fr.ink, jouée par un DialogueRunner. #speaker: Boîte
-> menu

=== menu ===
Que voulez-vous savoir ? #speaker: Boîte
+ [La bulle.]
    ~ asked = asked + 1
    La bulle suit un ScreenAnchor2D : elle me suit en 3D. #speaker: Boîte
    -> menu
+ [Combien de fois j'ai demandé.]
    Vous avez demandé la bulle {asked} fois. #speaker: Boîte
    -> menu
+ [Une potion, s'il vous plaît.]
    ~ temp given = give_item("potion", 1)
    ~ add_flag("potions_asked", 1)
    {given > 0: Voilà : votre sacoche en contient {item_count("potion")}.|Votre sacoche ne peut pas en contenir plus.} #speaker: Boîte
    -> menu
+ [Au revoir.]
    Au revoir ! Y recommence l'histoire. #speaker: Narrateur
    -> END
