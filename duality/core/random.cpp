#include "duality/core/random.h"

Random &Random::game()
{
    // Function-local: a script's static initialiser may draw before this file's statics are made.
    static Random game;
    return game;
}
