// Tests for the script scanner (duality/asset_pipeline/source_code/script_scanner.h): what a one-header game class
// registers without a hand-written DL_TYPE.

#include "duality/asset_pipeline/source_code/script_scanner.h"
#include "tests/check.h"

namespace {

const char *PLAYER = R"(
// Player: the walker. "class Fake : public Node { DL_NODE(Fake, Node) };" in a comment
#pragma once
#include "duality/nodes/2d/physics/character_body2d.h"

/* class Hidden : public Node { DL_NODE(Hidden, Node) }; */
const char *TEXT = "class Quoted : public Node { DL_NODE(Quoted, Node) };";

class Walker;  // a forward declaration

/// The player.
class Player final : public CharacterBody2D
{
    DL_NODE(Player, CharacterBody2D)

    int secret = 1; // DL_NODE ends with private:

public:
    /// Running speed.
    fx12 runSpeed = 2;
    fx12 jumpSpeed{5}, gravity = fx12::fromRaw(1024);
    NodeRef<Sprite2D> sprite;
    std::map<int, std::pair<int, int>> table;
    Texture *texture = nullptr;
    const char *label = "a ; b { c";
    Signal<Player &, int> hurt;
    static constexpr int MAX = 3;
    int &alias = secret;
    int cells[4] = {};
    enum class Mood { Calm, Angry };
    struct Stats { int hp = 3; };

    Player() : runSpeed(3), jumpSpeed{4} { gravity = 1; }
    ~Player() override = default;

    void ready() override;
    void process() override
    {
        if (runSpeed > 0) { velocity.x = runSpeed; }
    }
    void collect(PhysicsBody2D &body);
    void heal() { lives_++; }
    int lives() const { return lives_; }
    void setLives(int n) { lives_ = n; }
    int score() const { return 0; }  // no setter: not listed
    void shout(int a);
    void shout(const char *s);       // overloaded: neither listed
    bool alive() { return true; }    // returns a value: not a method
    template <class T> void visit(T t) {}
    Player &operator=(const Player &) = delete;

protected:
    int level = 1;

private:
    int lives_ = 3;
};

namespace game {
class Inner : public Node
{
    DL_NODE(Inner, Node)
};
}

struct Plain
{
    int x = 0;
};

struct Marker : Node2D
{
    DL_NODE(Marker, Node2D)
    int count = 0; // still private after DL_NODE
};
)";

std::string kinds(const ScriptClass &c)
{
    std::string out;
    for (const ScriptMember &m : c.members)
    {
        const char *k = m.kind == ScriptMember::Kind::Field    ? "F"
                        : m.kind == ScriptMember::Kind::Signal ? "S"
                        : m.kind == ScriptMember::Kind::Method ? "M"
                                                               : "A";
        out += std::string(k) + ":" + m.name + (m.setter.empty() ? "" : "/" + m.setter) + " ";
    }
    return out;
}

} // namespace

TEST(script_scanner_lists_a_scripts_public_members)
{
    const ScriptScan scan = scanScripts(PLAYER);
    CHECK(scan.classes.size() == 2);
    const ScriptClass &p = scan.classes[0];
    CHECK(p.name == "Player" && p.base == "CharacterBody2D" && p.line == 12);
    CHECK(kinds(p) == "F:runSpeed F:jumpSpeed F:gravity F:sprite F:table F:texture F:label S:hurt "
                      "M:collect M:heal A:lives/setLives ");
    // A struct's members are public, but DL_NODE ends with private:.
    CHECK(scan.classes[1].name == "Marker" && scan.classes[1].base == "Node2D" && scan.classes[1].members.empty());
    // A script in a namespace can't be registered from outside it with DL_TYPE's name.
    CHECK(scan.warnings.size() == 1 && scan.warnings[0].find("Inner is inside a namespace") != std::string::npos);
}

TEST(script_scanner_writes_the_registration)
{
    const ScriptScan scan = scanScripts(PLAYER);
    const std::string reg = scriptRegistration(scan, "../../source/player.h", {"Marker"});
    CHECK(reg.find("#include \"../../source/player.h\"") != std::string::npos);
    CHECK(reg.find("DL_TYPE(Player,\n        DL_AUTO_FIELD(runSpeed),") != std::string::npos);
    CHECK(reg.find("DL_SIGNAL(hurt)") != std::string::npos && reg.find("DL_METHOD(collect)") != std::string::npos);
    CHECK(reg.find("DL_AUTO_ACCESSOR(lives, lives, setLives));") != std::string::npos);
    CHECK(reg.find("Marker") == std::string::npos);
    // Nothing left to register: no file.
    CHECK(scriptRegistration(scan, "x.h", {"Player", "Marker"}).empty());
}

TEST(script_scanner_names_enums_at_file_scope)
{
    const char *text = R"(
enum class EnemyState : uint8_t { Guard, Chase = 4, Return };  // a comment, Fake
enum Mood { Calm, Angry, };
enum class Later;
enum class Inline { A = (1 << 2), B };
DL_ENUM(Inline, DL_ENUM_VALUE(Inline, A), DL_ENUM_VALUE(Inline, B))
namespace game { enum class Hidden { X }; }
class Enemy : public Node
{
    DL_NODE(Enemy, Node)
public:
    enum class Nested { Y };
    StateMachine<Enemy, EnemyState> brain;
};
)";
    const ScriptScan scan = scanScripts(text);
    CHECK(scan.enums.size() == 3);
    CHECK(scan.enums[0].name == "EnemyState" && scan.enums[0].line == 2 &&
          scan.enums[0].values == (std::vector<std::string>{"Guard", "Chase", "Return"}));
    CHECK(scan.enums[1].name == "Mood" && scan.enums[1].values == (std::vector<std::string>{"Calm", "Angry"}));
    CHECK(scan.enums[2].name == "Inline" && scan.enums[2].values == (std::vector<std::string>{"A", "B"}));
    CHECK(scan.classes.size() == 1 && kinds(scan.classes[0]) == "F:brain ");
    // Inline has a hand-written DL_ENUM: left to it.
    const std::string reg = scriptRegistration(scan, "enemy.h", handRegisteredTypes(text));
    CHECK(reg.find("DL_ENUM(EnemyState,\n        DL_ENUM_VALUE(EnemyState, Guard),\n        "
                   "DL_ENUM_VALUE(EnemyState, Chase),\n        DL_ENUM_VALUE(EnemyState, Return))\n") !=
          std::string::npos);
    CHECK(reg.find("DL_ENUM(Mood,") != std::string::npos && reg.find("Inline") == std::string::npos);
    // The enums come before the scripts that use them.
    CHECK(reg.find("DL_ENUM(Mood") < reg.find("DL_TYPE(Enemy"));
}

namespace {

bool has(const std::vector<std::string> &lines, const std::string &a, const std::string &b = "")
{
    for (const std::string &l : lines)
        if (l.find(a) != std::string::npos && l.find(b) != std::string::npos)
            return true;
    return false;
}

} // namespace

TEST(script_scanner_writes_state_tables_from_method_names)
{
    const char *text = R"(
enum class EnemyState { Guard, Chase, ChaseHero };
enum class Pose { Stand, Crouch };

class Enemy : public Node
{
    DL_NODE(Enemy, Node)
public:
    StateMachine<Enemy, EnemyState> brain;
    StateMachine<Enemy, EnemyState, 2> spare;   // same enum: shares the table
    StateMachine<Enemy, Pose> pose;
    void process() override { brain.process(*this); }
    void chaseTarget(Vector2 to);                // a helper: not a state method
private:
    void guardProcess() {}
    void chaseEnter();
    void chaseExit() { }
    void chaseHeroProcess();
    void crouchEnter() {}
};
)";
    const ScriptScan scan = scanScripts(text);
    CHECK(scan.errors.empty() && scan.warnings.empty());
    const ScriptClass &c = scan.classes[0];
    CHECK(c.machines.size() == 3 && c.machines[0].member == "brain" && c.machines[1].member == "spare");
    const ScriptStateMachine &brain = c.machines[0];
    CHECK(brain.states.size() == 3);
    CHECK(brain.states[0].value == "Guard" && brain.states[0].enter.empty() && brain.states[0].process == "guardProcess");
    CHECK(brain.states[1].enter == "chaseEnter" && brain.states[1].process.empty() && brain.states[1].exit == "chaseExit");
    CHECK(brain.states[2].process == "chaseHeroProcess"); // not taken as Chase's
    // Public machines are properties as well.
    CHECK(kinds(c) == "F:brain F:spare F:pose M:chaseTarget ");

    const std::string reg = scriptRegistration(scan, "enemy.h", {});
    CHECK(reg.find("struct DlStateTables_Enemy\n{\n"
                   "    static constexpr StateEntry<Enemy, EnemyState> EnemyStateEntries[] = {\n"
                   "        {EnemyState::Guard, nullptr, &Enemy::guardProcess, nullptr},\n"
                   "        {EnemyState::Chase, &Enemy::chaseEnter, nullptr, &Enemy::chaseExit},\n"
                   "        {EnemyState::ChaseHero, nullptr, &Enemy::chaseHeroProcess, nullptr},\n"
                   "    };\n"
                   "    static constexpr StateTable<Enemy, EnemyState> EnemyStateTable{EnemyStateEntries, 3};\n") !=
          std::string::npos);
    CHECK(reg.find("{Pose::Crouch, &Enemy::crouchEnter, nullptr, nullptr}") != std::string::npos);
    CHECK(reg.find("StateTable<Enemy, EnemyState>::written = &DlStateTables_Enemy::EnemyStateTable") !=
          std::string::npos);
    // One table per enum, however many machines use it.
    CHECK(reg.find("EnemyStateEntries[]") == reg.rfind("EnemyStateEntries[]"));
    // Tables come before the DL_TYPE that registers the machines as properties.
    CHECK(reg.find("struct DlStateTables_Enemy") < reg.find("DL_TYPE(Enemy"));
}

TEST(script_scanner_reports_misnamed_state_methods)
{
    const char *text = R"(
enum class EnemyState { Guard, Chase, Return };
class Enemy : public Node
{
    DL_NODE(Enemy, Node)
public:
    StateMachine<Enemy, EnemyState> brain;
private:
    void ChaseEnter();             // 9: wrong case
    void guard_process();          // 10: underscore
    void returnExit(int why);      // 11: takes an argument
    static void guardEnter();      // 12: static
    void chaseProcess() const;     // 13: const
    void chaseUpdate();            // 14: another engine's word
    void attackEnter();            // 15: no state Attack
    void returnTarget();           // a helper that starts with a state's name: fine
};
)";
    const ScriptScan scan = scanScripts(text);
    CHECK(has(scan.errors, "9: error: Enemy::ChaseEnter looks meant as the Enter method of the state EnemyState::Chase",
              "must be exactly chaseEnter"));
    CHECK(has(scan.errors, "10: error: Enemy::guard_process", "must be exactly guardProcess"));
    CHECK(has(scan.errors, "11: error: Enemy::returnExit is the Exit method of the state EnemyState::Return",
              "must be `void returnExit()`"));
    CHECK(has(scan.errors, "12: error: Enemy::guardEnter", "neither static nor const"));
    CHECK(has(scan.errors, "13: error: Enemy::chaseProcess", "neither static nor const"));
    CHECK(scan.errors.size() == 5);
    CHECK(has(scan.warnings, "14: warning: Enemy::chaseUpdate looks like a method of the state EnemyState::Chase",
              "chaseEnter, chaseProcess and chaseExit"));
    CHECK(has(scan.warnings, "15: warning: Enemy::attackEnter is named like the Enter method of a state Attack",
              "its states: Guard, Chase and Return"));
    CHECK(scan.warnings.size() == 2);
}

TEST(script_scanner_reports_state_machines_it_cant_build)
{
    const char *text = R"(
enum class Pose { Stand };
class Enemy : public Node
{
    DL_NODE(Enemy, Node)
    StateMachine<Enemy, Mood> mood;                // 6: no such enum in the header
    StateMachine<Hero, Pose> pose;                 // 7: not the class itself
    StateMachine<Enemy, Enemy::Inner> inner;       // 8: a nested enum
    StateMachine<Enemy, Pose> table{TABLE};        // 9: an initializer
    StateMachine<Enemy> bare;                      // 10: no enum
    StateMachine<Enemy, Pose> idle;                // 11: no state methods
};
)";
    const ScriptScan scan = scanScripts(text);
    CHECK(has(scan.errors, "6: error: Enemy::mood: dlscript can't find the enum Mood in this header",
              "enum class Mood { ... };"));
    CHECK(has(scan.errors, "7: error: Enemy::pose: the first argument must be the class itself",
              "StateMachine<Enemy, Pose>, not Hero"));
    CHECK(has(scan.errors, "8: error: Enemy::inner: the state enum must be a plain name"));
    CHECK(has(scan.errors, "9: error: Enemy::table: a StateMachine takes no initializer"));
    CHECK(has(scan.errors, "10: error: Enemy::bare: write StateMachine<Enemy, YourStateEnum>"));
    CHECK(scan.errors.size() == 5);
    CHECK(has(scan.warnings, "11: warning: Enemy::idle has no state methods", "standEnter, standProcess and standExit"));
}

TEST(script_scanner_finds_hand_written_registrations)
{
    const std::set<std::string> names =
        handRegisteredTypes("// DL_TYPE(Commented)\n#define DL_TYPE(Class, ...) x\nDL_TYPE(Coin, DL_FIELD(value));\n"
                            "DL_TYPE( Walker );\nDL_ENUM(Mood, DL_ENUM_VALUE(Mood, Calm))\n");
    CHECK(names == (std::set<std::string>{"Coin", "Walker", "Mood"}));
}
