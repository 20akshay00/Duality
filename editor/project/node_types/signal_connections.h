// SignalConnections: a scene file's "connections", as the Signals panel reads them
// (docs/editor-plan.md, section 5.7):
//
//     "connections": [
//       { "from": ".", "signal": "areaEntered", "to": ".", "method": "onTouch" }
//     ]
//
// "from" and "to" are node paths from the scene's root ("." for the root itself). A signal
// connects to a method whose arguments are exactly the signal's ("(Player&)"), as the
// converter checks. The edits are ConnectSignalCommand and DisconnectSignalCommand.
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "editor/project/node_types/type_catalog.h"

#include <string>
#include <vector>

// A node path as a connection writes it: "" (the root) -> ".".
std::string connectionNodePath(const std::string &nodePath);

// The indices of the connections from node `nodePath` (and `signal`, unless "").
std::vector<int> connectionsFrom(const SceneFile &file, const std::string &nodePath, const std::string &signal = "");
// The indices of the connections to node `nodePath` (incoming).
std::vector<int> connectionsTo(const SceneFile &file, const std::string &nodePath);

// A type's signals or methods, its bases' included (Node's last), each once by name.
std::vector<CatalogMember> allSignals(const TypeCatalog &catalog, const std::string &type);
std::vector<CatalogMember> allMethods(const TypeCatalog &catalog, const std::string &type);
// The methods of `type` a signal with these arguments ("(Player&)") can call.
std::vector<CatalogMember> methodsFitting(const TypeCatalog &catalog, const std::string &type, const std::string &args);

// The stub for a method a signal needs but the target class doesn't have yet, to paste
// into its header: the declaration with an empty body. (The build registers it: public
// void methods are connectable, dlscript.) Arguments named from their types.
std::string methodStub(const std::string &method, const std::string &args);
