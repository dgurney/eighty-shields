// The scenario's CULT records (docs/re/bic.md, "The other sections"): their
// reader, and the scenario's search for the lowest of their ratios, which
// the loader makes after reading them.

#include "civ3/game/biq/reader.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

// find_lowest_culture_ratio(): the first record of the lowest ratio_percent
// (signed), and its index, unless the loader's -1 is an index already and
// none is lower. Returns what the original leaves in eax, which differs by
// release: Steam's last ratio read, GOG's the address after the last one;
// eax as it came without records. edx is the count of records.
CIV3_THISCALL(scenario_find_lowest_culture_ratio, 0) {
	const civ3::Scenario s(c, c.ecx);
	const int32_t n = s.culture_count();
	uint32_t eax = c.eax;
	int32_t i = 0;
	for (; i < n; ++i) {
		const civ3::biq::Culture r = s.cultures()[static_cast<uint32_t>(i)];
		const int32_t ratio = r.ratio_percent();
		if (s.lowest_culture_ratio_index() == -1 || ratio < s.lowest_culture_ratio()) {
			s.lowest_culture_ratio_index() = i;
			s.lowest_culture_ratio() = ratio;
		}
		eax = civ3::release_is_gog ? r.ratio_percent().addr + civ3::elem_size<civ3::biq::Culture>
		                           : static_cast<uint32_t>(ratio);
	}
	c.edx = static_cast<uint32_t>(i);
	return eax;
}

// The record reader (civ3/include/civ3/game/biq/reader.h), the same code in
// both releases: the name, then the rest as one group. Returns fseek's
// result.
CIV3_THISCALL(biq_culture_read, 1) {
	const civ3::biq::Culture r(c, c.ecx);
	const uint32_t f = A(0);
	const civ3::Holding esi(c, &rc::Cpu::esi, r.addr), edi(c, &rc::Cpu::edi, f);
	civ3::biq::RecordReader in(c, 8, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.field(r.name().addr, 0x40);
	in.group({{r.propaganda_chance().addr, 4}, {r.ratio_percent().addr, 4}, {r.ratio_denominator().addr, 4},
	          {r.ratio_numerator().addr, 4}, {r.initial_resistance_chance().addr, 4},
	          {r.continued_resistance_chance().addr, 4}});
	return in.finish();
}
