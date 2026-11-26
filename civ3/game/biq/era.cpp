// The scenario's ERAS records: the
// clearing of their researchers' names, which the constructor calls (in the
// resize function, civ3/game/biq/resize.cpp), and their reader and write.

#include "civ3/game/biq/era.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"


// researcher_name(era), thiscall on the scenario: one of the era's
// researchers' names, by rand() over those used, or the first where none
// is. The count is a word, the rand() a draw of the game's.
civ3::gaddr<char> civ3::biq::researcher_name(rc::Cpu& c, Scenario s, uint32_t index) {
	const civ3::biq::Era era = s.eras()[index];
	const uint16_t count = static_cast<uint16_t>(era.researcher_name_count().get());
	uint32_t pick = 0;
	if (count) pick = static_cast<uint32_t>(static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % count) & 0xffff;
	return era.researcher_names()[pick].ptr().as<char>();
}

// clear_researchers(): none used, each name empty (its first byte cleared).
// Returns what the original leaves: the address past the last name.
civ3::gaddr<char> civ3::biq::era::clear_researchers(rc::Cpu&, Era r) {
	r.researcher_name_count() = 0;
	for (uint32_t k = 0; k < 5; ++k) r.researcher_names()[k].bytes()[0] = 0;
	return (civ3::bytes_of(r.researcher_names()) + elem_size<decltype(r.researcher_names())>).ptr<char>();
}

// The record reader (civ3/include/civ3/game/biq/reader.h): the names alone,
// then the counts as one group. Returns fseek's result.
int32_t civ3::biq::era::read(rc::Cpu& c, Era r, gaddr<CrtFile> file) {
	RecordReader in(c, file, r.unread().ptr());
	in.read_length();
	in.field(r.name());
	in.field(r.civilopedia_entry());
	in.field(r.researcher_names());
	in.fields(r.researcher_name_count(), r.unknown_108());
	return in.finish();
}

CIV3_ADAPTER(biq_era_clear_researchers, civ3::biq::era::clear_researchers);
CIV3_ADAPTER(biq_era_read, civ3::biq::era::read);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::era::write(rc::Cpu& c, Era r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.civilopedia_entry(), r.researcher_names(), r.researcher_name_count(), r.unknown_108());
	return w.finish();
}

CIV3_ADAPTER(biq_era_write, civ3::biq::era::write);

CIV3_ADAPTER(scenario_researcher_name, civ3::biq::researcher_name);
