// The editor's build name: `git describe --always --dirty` when it was built (a tag, commits
// since it and the commit, "-dirty" with uncommitted changes), "unknown" outside a git checkout.
// A crash report names it, so the report can be matched to the unstripped build that reads it
// (docs/crash-reports-plan.md). Written by editor.mk into build/editor/gen/editor_version.cpp.

#pragma once

extern const char EDITOR_VERSION[];
