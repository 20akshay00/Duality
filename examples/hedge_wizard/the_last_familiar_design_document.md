# The Last Familiar

*Working title --- rough game design document*

## 1. High concept

A short, atmospheric adventure for Nintendo DS about a young wizard and
an ancient forest spirit who have both mistaken what they are for all
they can ever be.

The player explores a small, changing forest, learns a handful of
reusable runes from the spirit, and gradually uncovers the story of the
spirit's former companion. The spirit initially mistakes the protagonist
for that long-lost wizard.

The game is designed as a **20--30 minute playable short story**, not a
miniature Zelda-style adventure. Its focus is exploration, environmental
puzzles, character interaction and a small number of carefully placed
revelations. There is no conventional combat.

**Central theme:** A role or identity can give your life shape without
having to define the limits of your life. Being obsolete is not itself a
tragedy; the tragedy is believing that obsolescence makes your existence
meaningless.

## 2. Premise and setting

Magic is an old profession. Wizards still exist, but their place in the
world has diminished. Their traditions survive, although much of what
they once did is no longer needed.

The protagonist is a young wizard who has spent years learning their
craft, practising its symbols and mastering its rituals. They have never
seriously questioned what comes after becoming a wizard. This is not
simply an expectation imposed by someone else: they have built their own
identity around the pursuit.

While exploring an old forest, the protagonist discovers an ancient
forest spirit. The spirit mistakes them for its former companion: a
wizard who lived with it long ago.

Delighted by what it believes is a return, the spirit begins teaching
the protagonist old magic and taking them through places it remembers.
It reminisces about events the protagonist does not remember.

The protagonist gradually discovers that the former wizard did not die.
They eventually left, having found a way to free the spirit from its
bond to the forest. The spirit never understood this and has spent
centuries waiting for someone who was never coming back.

The protagonist and spirit have something in common: both have built
their identities around something that no longer defines the limits of
their lives.

## 3. Characters and emotional relationship

### The wizard

A young apprentice who has devoted themselves to becoming a wizard. They
are capable and earnest, but have never considered what else they might
want from life. Their identity is not necessarily forced upon them; it
is a path they chose and then stopped questioning.

The arc is not about discovering that wizardry is worthless or
abandoning everything they have learned. It is about recognising that
being a wizard is something they are, not everything they can be.

### The forest spirit

An ancient being bound to the forest. Its former companion was a wizard
who eventually found a way to free it, then left. The spirit interpreted
the separation as abandonment and has waited ever since.

It is not a villain. It can be irritable, affectionate, eccentric,
forgetful or stubborn, but it should feel like a particular being rather
than a generic wise mentor. Its memories and attachment to the past are
genuine.

The spirit initially projects its former companion onto the protagonist.
Over the course of the game, it must come to recognise the protagonist
as a different person.

### Their parallel arcs

-   **The spirit** believes its existence is defined by the forest and
    its former relationship. It must accept that it can exist beyond the
    thing that gave it identity.
-   **The wizard** believes their life is defined by becoming a wizard.
    They must realise that this identity does not prescribe everything
    they can become.

Neither character needs to discover a grand replacement purpose. They
can move forward without knowing exactly what comes next.

## 4. Story structure and beats

The timings below are approximate and should be adjusted during
implementation.

### I. The encounter --- 0--4 minutes

The protagonist enters the forest and encounters the spirit. It mistakes
them for its old companion and speaks as though they have returned from
a long journey.

The spirit teaches the protagonist the first rune. The mistaken identity
establishes the central relationship and gives the player an immediate
reason to accompany the spirit.

### II. The familiar world --- 4--10 minutes

The spirit takes the protagonist through places it remembers. The player
learns additional runes and uses them to navigate the forest.

The spirit tells stories about its former wizard, sometimes forgetting
that the protagonist is not that person. The player begins noticing that
the forest has changed considerably since the spirit's memories of it.

### III. The revelation --- 10--17 minutes

The protagonist discovers traces of the former wizard's final days. The
wizard was not killed or taken away: they chose to leave.

More importantly, they had found a way to free the spirit from its bond
to the forest. The spirit has spent centuries waiting for someone who
was never coming back.

This revelation reframes the spirit's history and makes the possibility
of leaving real.

### IV. The choice --- 17--23 minutes

The protagonist and spirit reach the place where the original wizard
performed their final ritual.

The spirit can leave the forest, but doing so requires ending the
magical bond that has defined its existence. It initially resists. It
wants the protagonist to continue the old tradition and become the
wizard it remembers.

The protagonist recognises a parallel with their own life: they have
been pursuing wizardry without considering what else they might be.

The choice should not be framed as a heroic sacrifice or a test of
worth. Neither character is required to remain in their old role.

### V. Beyond --- 23--30 minutes

The protagonist performs the final ritual. The spirit is free, but
neither character knows what comes next.

The protagonist's magic and accumulated experience remain. They have not
destroyed the person they spent their life becoming; they have stopped
treating that identity as a boundary.

A short playable epilogue lets the player leave the forest without a new
objective. The spirit heads towards the mountains or the wider world.
Neither knows where they are going.

The ending should be quiet but consequential: both characters choose to
move beyond the lives they had assumed were the only ones available to
them.

## 5. Gameplay and general mechanics

### Overall structure

-   One compact forest environment.
-   Four or five distinct locations within it.
-   Exploration and environmental puzzles, with occasional character
    interaction.
-   No conventional combat.
-   A small number of reusable magical abilities.
-   Environmental storytelling carries much of the history: abandoned
    structures, familiar objects, old markings and places that have
    changed.

The forest should feel like a character and a record of the spirit's
past, rather than a sequence of unrelated puzzle rooms.

### The Nintendo DS screens

The top screen primarily presents the world and the protagonist's
exploration.

The bottom screen acts as the spellbook and rune-drawing surface.
Drawing is an intentional magical action, not a constant input required
for ordinary movement or moment-to-moment interaction.

The two screens should have complementary roles: the player explores the
visible world above and invokes or consults its magical language below.

## 6. Rune system

### Design goals

Magic should be a **small reusable vocabulary**, not a collection of
bespoke solutions. Each rune should have several applications across the
forest, and puzzles should occasionally combine runes.

Drawing should feel deliberate and satisfying, but not repetitive. The
player should not have to redraw a rune for every object or every minor
interaction.

Use forgiving recognition rather than demanding exact handwriting. Each
rune should have a short, distinctive gesture that can be drawn reliably
with a stylus.

A successful drawing invokes the rune. Where appropriate, its effect can
remain active while the player manipulates several objects; the player
only needs to draw again when changing the active spell or invoking it
anew.

### Initial rune concepts

These are provisional names and functions, to be refined through
prototyping.

  -----------------------------------------------------------------------
  Rune                    Core function           Possible applications
  ----------------------- ----------------------- -----------------------
  **Bind**                Connect two objects     Pull objects together,
                                                  create temporary
                                                  connections, activate
                                                  mechanisms

  **Drift**               Manipulate movement     Move floating objects,
                                                  redirect wind, shift
                                                  suspended platforms

  **Awaken**              Temporarily animate     Grow roots, activate
                          dormant things          old wooden mechanisms,
                                                  wake sleeping plants

  **Veil**                Reveal what is hidden   See invisible paths,
                                                  reveal traces of the
                                                  past, expose concealed
                                                  objects
  -----------------------------------------------------------------------

Each rune should have at least two or three applications. Avoid
designing a rune that only solves one specific puzzle.

### Combining runes

Puzzles should sometimes reward the player for thinking of runes as a
vocabulary rather than as isolated keys.

Possible combinations:

-   **Bind + Drift:** connect an object to a moving platform.
-   **Awaken + Bind:** grow roots that connect two structures.
-   **Veil + Awaken:** reveal dormant roots and bring them to life.

The game only needs a handful of well-designed puzzles. The aim is to
teach the player the logic of the magic without expanding the system
beyond the scope of the short experience.

### The final ritual and the rune mechanic

The final interaction should invert the player's learned behaviour.

Throughout the game, drawing runes means learning, mastering and
invoking magic. The final ritual involves drawing a familiar sequence
but **leaving its final stroke unfinished**. Completing it would renew
the bond; leaving it incomplete allows the spirit to leave.

This should be communicated through the interaction itself rather than
explained at length in dialogue. It gives the rune system a narrative
role without turning every spell into a one-off story device.

## 7. Tone and presentation

The tone should be quiet, strange and occasionally funny, with emotional
weight emerging from the relationship and the world rather than from
melodramatic speeches.

Avoid: - A conventional evil antagonist or world-ending threat. - A
large fantasy setting full of factions, lore and quests. - A moral that
everything has a predetermined purpose. - An ending where the
protagonist must destroy their identity or lose everything they have
learned. - Turning the spirit into a generic glowing fairy or an
all-knowing mentor.

The forest should feel old and lived-in. Its abandoned places should
suggest a history without requiring lengthy exposition. The spirit's
personality, physical design and mannerisms will be central to making
the story memorable.

## 8. Scope

  Element                                                       Target
  ----------------------- --------------------------------------------
  Total playtime                                        20--30 minutes
  Main environment                                          One forest
  Distinct locations                                              4--5
  Runes                                                              4
  Environmental puzzles                                           5--7
  Central characters                                                 2
  Other characters          Environmental traces / optional encounters
  Major story sequences                                              3
  Combat                                                          None

Scope discipline is important. Resist adding areas, characters or
spells. The emotional relationship needs room to develop, even in a
short game.

## 9. Open design questions

1.  **The spirit's identity and appearance:** What is its physical
    nature? It should be distinctive and memorable, not a generic fairy
    or humanoid druid.
2.  **The exact nature of the bond:** Why is the spirit bound to the
    forest, and what precisely did the former wizard discover?
3.  **The former wizard's history:** How much should the player learn,
    and through what environmental clues?
4.  **Rune recognition and invocation:** What are the exact gestures,
    how forgiving is recognition, and which effects persist after
    invocation?
5.  **The final ritual:** How should the unfinished final stroke be
    taught and foreshadowed so that it feels earned rather than
    arbitrary?
6.  **The epilogue:** What small amount of freedom can the player
    experience after the ritual, without making the ending feel like a
    new quest?

## 10. Core idea to preserve

The story is not about proving that the old ways were better, finding a
replacement purpose, or discovering that everything happens for a
reason.

The spirit's forest may really be gone. The wizard's profession may
really have lost its former place in the world. Neither fact has to
determine the value or limits of their existence.

**You do not have to destroy the person you've spent your life becoming.
You just have to stop believing that's all you can ever be.**
