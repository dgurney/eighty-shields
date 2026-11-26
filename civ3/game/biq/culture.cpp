// The scenario's CULT records: their
// reader and write, and the scenario's search for the lowest of their
// ratios, which the loader makes after reading them.

#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

// find_lowest_culture_ratio(): the first record of the lowest ratio_percent
// (signed), and its index, unless the loader's -1 is an index already and
// none is lower. Returns nothing.
void civ3::biq::find_lowest_culture_ratio(rc::Cpu&, Scenario s) {
	const int32_t n = s.culture_count();
	for (int32_t i = 0; i < n; ++i) {
		const civ3::biq::Culture r = s.cultures()[static_cast<uint32_t>(i)];
		const int32_t ratio = r.ratio_percent();
		if (s.lowest_culture_ratio_index() == -1 || ratio < s.lowest_culture_ratio()) {
			s.lowest_culture_ratio_index() = i;
			s.lowest_culture_ratio() = ratio;
		}
	}
}

CIV3_ADAPTER(scenario_find_lowest_culture_ratio, civ3::biq::find_lowest_culture_ratio);

// The record reader (civ3/include/civ3/game/biq/reader.h): the name, then
// the rest as one group. Returns fseek's result.
int32_t civ3::biq::culture::read(rc::Cpu& c, Culture r, gaddr<CrtFile> file) {
	RecordReader in(c, file, r.unread().ptr());
	in.read_length();
	in.field(r.name());
	in.fields(r.propaganda_chance(), r.ratio_percent(), r.ratio_denominator(), r.ratio_numerator(),
	          r.initial_resistance_chance(), r.continued_resistance_chance());
	return in.finish();
}

CIV3_ADAPTER(biq_culture_read, civ3::biq::culture::read);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::culture::write(rc::Cpu& c, Culture r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.propaganda_chance(), r.ratio_percent(), r.ratio_denominator(), r.ratio_numerator(),
	         r.initial_resistance_chance(), r.continued_resistance_chance());
	return w.finish();
}

CIV3_ADAPTER(biq_culture_write, civ3::biq::culture::write);
