// The script scanner: what a game class written in one header registers, without a
// DL_TYPE written by hand, and the tables of its state machines (PC-only, used by dlscript).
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
//
// An enum at file scope gets its value names too (DL_ENUM), so a field of that type, or a
// StateMachine over it, is an enum property the scene file and the Inspector name by value.
//
// A StateMachine<Class, Enum> member gets its table from the class's methods named after the
// enum's values (`chaseEnter`, `chaseProcess`, `chaseExit` for Chase). Names that look meant as
// state methods but don't fit the rule are errors or warnings naming the expected method.
// The names are written into this header's registration only: a script in another header
// that uses the enum doesn't see them (its field is then not a property).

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

// A member function as declared, whatever its access (state methods may be private).
struct ScriptFunction
{
    std::string name;
    int line = 0;
    int params = 0;
    bool returnsVoid = false;
    bool isConst = false;
    bool isStatic = false;
    bool overrides = false;
};

// A StateMachine<Class, Enum[, Depth]> member, and the methods found for each of the enum's
// values (core/state_machine.h: `chaseEnter`, `chaseProcess`, `chaseExit` for Chase; "" if none).
struct ScriptStateMachine
{
    std::string member;
    std::string stateEnum;
    int line = 0;
    struct State
    {
        std::string value, enter, process, exit;
    };
    std::vector<State> states; // filled by scanScripts when the enum is in the header
};

struct ScriptClass
{
    std::string name;
    std::string base; // as written after "public" ("CharacterBody2D", "ns::Thing")
    int line = 0;     // of "class NAME", 1-based
    std::vector<ScriptMember> members;
    std::vector<ScriptFunction> functions;
    std::vector<ScriptStateMachine> machines;
};

struct ScriptEnum
{
    std::string name;
    int line = 0; // of "enum", 1-based
    std::vector<std::string> values;
};

struct ScriptScan
{
    std::vector<ScriptClass> classes;
    std::vector<ScriptEnum> enums; // at file scope
    // "LINE: warning: text" / "LINE: error: text". An error stops the build: the generated file
    // would not compile, or a state method would silently never run.
    std::vector<std::string> warnings;
    std::vector<std::string> errors;
};

// The scripts declared in a header's text.
ScriptScan scanScripts(const std::string &text);

// The class and enum names a text registers by hand: DL_TYPE(Name, ...), DL_ENUM(Name, ...).
std::set<std::string> handRegisteredTypes(const std::string &text);

// The generated file for one header: includes it (includePath, as written in #include) and
// registers its enums and scripts, minus those named in `skip`, and writes every state
// machine's table. Empty when there is nothing to register.
std::string scriptRegistration(const ScriptScan &scan, const std::string &includePath,
                               const std::set<std::string> &skip);
