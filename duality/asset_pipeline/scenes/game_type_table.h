// GameTypeTable: a game's node types as data, read from the registry.json that the
// game's dlscene writes (scene_converter.h, registryJson). PC only.
//
// The editor runs no game code (docs/editor-plan.md, section 1): it knows the
// engine's types because it links the engine, and the game's only from this
// table: each type's base and the names of its own properties, signals and methods.
// The converter's editor mode (convertSceneForEditor) shows a game type as its
// nearest engine base, and keeps its own properties as data.

#pragma once

#include <map>
#include <string>
#include <vector>

struct TypeInfo;

struct GameType
{
    std::string name, base; // base: "" for Node
    std::vector<std::string> properties, signals, methods; // its own, not inherited
};

class GameTypeTable
{
public:
    // registry.json's text. False, with a message in `error`, if it isn't one.
    bool read(const std::string &registryJson, std::string &error);
    void add(GameType type) { types_[type.name] = std::move(type); }

    const GameType *find(const std::string &name) const;

    // The type this program can construct for `name`: itself if registered here,
    // else its nearest ancestor that is. nullptr if neither (unknown or broken chain).
    const TypeInfo *constructibleBase(const std::string &name) const;

    // Does `typeName` or one of its ancestors in the table have this property /
    // signal / method of its own?
    bool hasProperty(const std::string &typeName, const std::string &property) const;
    bool hasSignal(const std::string &typeName, const std::string &signal) const;
    bool hasMethod(const std::string &typeName, const std::string &method) const;

private:
    bool hasMember(const std::string &typeName, const std::string &member,
                   std::vector<std::string> GameType::*list) const;
    std::map<std::string, GameType> types_;
};
