// The scenario's WSIZ records (docs/re/bic.md, "The other sections"): their
// reader (civ3/include/civ3/game/biq/reader.h), the same code in both
// releases.

#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/override.h"

// The cities and the tech rate as one group, the unknown bytes and the name
// alone, then the map's numbers as one group. Returns fseek's result.
CIV3_THISCALL(biq_world_size_read, 1) {
	const civ3::biq::WorldSize r(c, c.ecx);
	const uint32_t f = A(0);
	const civ3::Holding esi(c, &rc::Cpu::esi, r.addr), edi(c, &rc::Cpu::edi, f);
	civ3::biq::RecordReader in(c, 8, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.group({{r.optimal_cities().addr, 4}, {r.tech_rate().addr, 4}});
	in.field(r.unknown_0c().addr, 0x18);
	in.field(r.name().addr, 0x20);
	in.group({{r.height().addr, 4}, {r.civ_distance().addr, 4}, {r.civ_count().addr, 4}, {r.width().addr, 4}});
	return in.finish();
}
