// The globals that are fields of their containers' layouts (a container in
// civ3/overrides.toml that gives its `type`): the recompiler writes a check of
// each one's offset and size against the field its name ties it to
// (tools/tester/crates/recomp/src/overrides.rs, ties), which compiling this
// runs. The tester's build of the hand-written code has no such file.
#if __has_include("civ3_layout_ties.h")
#include "civ3_layout_ties.h"
#endif
