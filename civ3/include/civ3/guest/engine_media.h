// ABI state still observed by the original media routines or their callers.
#pragma once

#include "civ3/guest/frame.h"
#include "civ3/guest/word.h"

namespace civ3::media_abi {

inline bool forward_strings(const rc::Cpu& c) { return !c.df; }

// flc_open pushes the words it patches at 0x006014f8 and 0x006014fc.
// Keep the upper halves from flc_load (kept.toml). The file destructor leaves
// its dispatch table in EDX on paths where the destructor preserves it.
inline void flc_load_data(rc::Cpu& c, Word data) { c.ecx = detail::Backing::addr(data); }
inline void flc_load_context(rc::Cpu& c, Word data, Word file) {
	c.ecx = detail::Backing::addr(data);
	c.edx = detail::Backing::addr(file);
}
inline void flc_load_dispatch(rc::Cpu& c, Vtable table) { c.edx = detail::Backing::addr(table); }

} // namespace civ3::media_abi
