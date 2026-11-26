#pragma once

#ifdef CIV3_TESTER
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace civ3 {

// The differential tester's art-renderer state has a stubbed PCX reader
// and maps the original's fog indices (gen-ui/src/map_view.rs).
inline Bytes tester_fog_indices(const rc::Cpu& c) {
	return detail::Backing::place<Bytes>(c, globals::fog_pixels);
}

} // namespace civ3
#endif
