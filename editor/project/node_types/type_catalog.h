// TypeCatalog: every node type the open game has, engine and game, as the editor
// shows them (docs/editor-plan.md, sections 5.3 and 5.5): bases, properties with their
// types and defaults, signals, methods, enums, and their docs.
//
// Read from the game's build/registry.json (dlscene writes it) and build/docs.json (dldoc),
// which also holds the scripting reference: types' code members and reference pages.
// A game that hasn't been built yet has neither: the catalog then holds the engine's
// types (this program's own registry) with the docs read from the engine's sources, so
// the editor still works, without the game's own types.

#pragma once

#include "third_party/nlohmann/json.hpp"

#include <map>
#include <string>
#include <vector>

struct CatalogMember
{
    std::string name;
    std::string type;          // properties: "int", "fx12", "Vector2", an enum's name ...; signals / methods: "(args)"
    nlohmann::ordered_json defaultValue; // properties: as a scene file says it
    std::string enumName;      // type "enum": which one
    std::string summary, details;
    // The doc's hints (doc_extractor.h): a slider's range, bits named as layers, a heading.
    bool hasRange = false;
    double rangeMin = 0, rangeMax = 0, rangeStep = 0; // step 0: none given
    bool layerFlags = false, meshLayerFlags = false, multiline = false, screenLayer = false, animation = false, bone = false, story = false;
    std::string group;
    // Shown only while property `showIf` has one of `showIfValues` (@showIf); "" always.
    std::string showIf;
    std::vector<std::string> showIfValues;
    std::string signature; // its C++ declaration ("Texture *texture() const"); "" if not known
    std::string setter;    // what game code sets it with ("setTexture"); "" for a plain field
};

// A documented declaration game code uses directly, beyond what scene files name: a
// type's code member (`Node::getNode`) or a reference page's entry (`input::pressed`).
// docs.json's "code" and "pages" (docs/learning/phase-log.md, step 3j).
struct CatalogCode
{
    std::string name;      // "getNode"
    std::string qualified; // "Node::getNode"
    std::string kind;      // "function", "variable", "class", "enum", "alias"
    std::string signature; // as declared: "virtual void process(fx12 delta)"
    std::string summary, details;
    bool isVirtual = false, isStatic = false;
    std::vector<std::pair<std::string, std::string>> values; // an enum's: name, summary
};

// A reference page: a header's API that isn't a node type (Input, SceneTree, fx12).
struct CatalogPage
{
    std::string name; // from `@page Name`
    std::string summary, details;
    std::string file; // the header, as the build gave its path
    std::vector<CatalogCode> entries; // in declaration order
};

struct CatalogType
{
    std::string name, base;     // base: "" for Node
    bool constructible = false; // false: an abstract base (CollisionObject2D), shown as a heading
    bool game = false;          // declared by the game (not the engine)
    std::string summary, details;
    std::vector<CatalogMember> properties, signals, methods; // its own, not inherited
    // Where the class is declared (docs.json): a path as the build gave it (a game's is
    // relative to its folder: "source/walker.h"), and the line. "" if not known.
    std::string file;
    int line = 0;
    std::vector<CatalogCode> code; // its documented public members that aren't registered
};

struct CatalogEnum
{
    std::string name;
    std::vector<std::string> values;
    std::string summary;
    std::vector<std::string> valueSummaries;
};

class TypeCatalog
{
public:
    // registry.json and docs.json texts ("" for none). False, with a message, if the
    // registry isn't one; docs that aren't readable are skipped quietly.
    bool load(const std::string &registryJson, const std::string &docsJson, std::string &error);

    // A type not in the registry yet: a class just written, until the registry build has
    // compiled it (attach script). Replaces one of the same name.
    void add(CatalogType type);

    const CatalogType *find(const std::string &name) const;
    const CatalogEnum *findEnum(const std::string &name) const;
    const std::vector<CatalogType> &types() const { return types_; } // sorted by name
    const std::vector<CatalogPage> &pages() const { return pages_; } // sorted by name
    const CatalogPage *findPage(const std::string &name) const;
    bool isA(const std::string &type, const std::string &base) const; // itself or a descendant
    // Whether `property` of `type` (its own or inherited) is a NodeRef: a path to another node.
    bool isNodeRef(const std::string &type, const std::string &property) const;
    // The chain from Node down to `type` (base first), for grouping properties as Godot does.
    std::vector<const CatalogType *> chain(const std::string &type) const;
    std::vector<const CatalogType *> childrenOf(const std::string &base) const; // direct, sorted
    // Marks the types `isEngine` doesn't claim as the game's.
    template <class Predicate> void markGameTypes(Predicate isEngine)
    {
        for (CatalogType &t : types_)
            t.game = !isEngine(t.name);
    }

private:
    std::vector<CatalogType> types_;
    std::vector<CatalogEnum> enums_;
    std::vector<CatalogPage> pages_;
};
