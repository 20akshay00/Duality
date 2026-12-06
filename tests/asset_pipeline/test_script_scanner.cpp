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
    const std::string reg = scriptRegistration(scan.classes, "../../source/player.h", {"Marker"});
    CHECK(reg.find("#include \"../../source/player.h\"") != std::string::npos);
    CHECK(reg.find("DL_TYPE(Player,\n        DL_AUTO_FIELD(runSpeed),") != std::string::npos);
    CHECK(reg.find("DL_SIGNAL(hurt)") != std::string::npos && reg.find("DL_METHOD(collect)") != std::string::npos);
    CHECK(reg.find("DL_AUTO_ACCESSOR(lives, lives, setLives));") != std::string::npos);
    CHECK(reg.find("Marker") == std::string::npos);
    // Nothing left to register: no file.
    CHECK(scriptRegistration(scan.classes, "x.h", {"Player", "Marker"}).empty());
}

TEST(script_scanner_finds_hand_written_registrations)
{
    const std::set<std::string> names =
        handRegisteredTypes("// DL_TYPE(Commented)\n#define DL_TYPE(Class, ...) x\nDL_TYPE(Coin, DL_FIELD(value));\n"
                            "DL_TYPE( Walker );\n");
    CHECK(names == (std::set<std::string>{"Coin", "Walker"}));
}
