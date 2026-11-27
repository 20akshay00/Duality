// The script scanner: what a game class written in one header registers, without a
// DL_TYPE written by hand (PC-only, used by dlscript and by the editor).
//
// A script is a class at file scope with DL_NODE in its body:
//
//     class Player : public CharacterBody2D
//     {
//         DL_NODE(Player, CharacterBody2D)
//     public:
//         fx12 runSpeed = 2;            // a public field: a property
//         Signal<Player &> died;        // a public Signal: a signal
//         int lives() const;            // a getter with a setter: a property "lives"
//         void setLives(int n);
//         void hurt(int damage);        // a public void method: connectable to signals
//         void process() override;      // overrides are the engine's: not listed
//     private:
//         int timer_ = 0;               // private: not listed
//     };
//
// The scanner reads the text (no compiler): it removes comments, strings and preprocessor
// lines, then walks the class body's declarations. It lists every candidate; whether a
// field's type can be a property is decided by the compiler (DL_AUTO_FIELD). Classes that
// already have a DL_TYPE somewhere are left to it.

#pragma once

#include <set>
#include <string>
#include <vector>

struct ScriptMember
{
    enum class Kind
    {
        Field,
        Signal,
        Method,
        Accessor, // name: the getter; setter: its setter
    };
    Kind kind = Kind::Field;
    std::string name;
    std::string setter;
};

struct ScriptClass
{
    std::string name;
    std::string base; // as written after "public" ("CharacterBody2D", "ns::Thing")
    int line = 0;     // of "class NAME", 1-based
    std::vector<ScriptMember> members;
};

struct ScriptScan
{
    std::vector<ScriptClass> classes;
    std::vector<std::string> warnings; // "LINE: text", for classes it can't register
};

// The scripts declared in a header's text.
ScriptScan scanScripts(const std::string &text);

// The class names a text registers by hand: DL_TYPE(Name, ...).
std::set<std::string> handRegisteredTypes(const std::string &text);

// The generated file for one header: includes it (includePath, as written in #include) and
// registers its scripts, minus those in `skip`. Empty when there is nothing to register.
std::string scriptRegistration(const std::vector<ScriptClass> &classes, const std::string &includePath,
                               const std::set<std::string> &skip);
