// The declaration reader: C++ declarations and their `///` docs, read by libclang (Clang's
// C interface: the compiler's own parser, so access, namespaces, templates and signatures
// are what the compiler sees). PC only; dldoc links it, nothing in a ROM does.
// docs/learning/phase-log.md, step 3j.
//
// Headers are parsed together as one translation unit (one file that includes them all:
// each engine header is parsed once, ~1 s for the engine and a game). A .cpp is parsed on
// its own, and only if it has a `///` line (a game may declare a class in one); the
// declarations reported are those in the files given, not in what they include.

#pragma once

#include "duality/asset_pipeline/source_code/doc_extractor.h"

#include <string>
#include <vector>

// Every class and enum definition in `files` and every other declaration with a `///` doc
// (duality/asset_pipeline/source_code/doc_extractor.h), in file order. `includeDirs` are the -I folders (the
// engine's root, so "duality/..." resolves). What doesn't parse is reported in `errors`
// (the first few per file) and the rest is still read.
std::vector<DeclarationDoc> readDeclarations(const std::vector<std::string> &files,
                                             const std::vector<std::string> &includeDirs,
                                             std::vector<std::string> &errors);
