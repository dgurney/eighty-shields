// A scenario's CTZN record, a kind of citizen: its fields as in the BIQ
// file, from the length on. Its constructor, reader and write are in
// civ3/game/biq/citizen.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct CitizenLayout {
	uint32_t unread;                   // 0x00, the record's length, then what is left of it
	int32_t is_default;                // 0x04, the scenario's default_citizen is the last with it set
	char name[32];                     // 0x08
	char civilopedia[32];              // 0x28
	char plural[32];                   // 0x48
	int32_t required_tech;             // 0x68, or -1
	int32_t luxury;                    // 0x6c, read with research and tax as one field
	int32_t research;                  // 0x70
	int32_t tax;                       // 0x74
	int32_t corruption;                // 0x78
	int32_t construction;              // 0x7c
};
// Original CitizenLayout.is_default = 0x04.
// Original CitizenLayout.name = 0x08.
// Original CitizenLayout.civilopedia = 0x28.
// Original CitizenLayout.plural = 0x48.
// Original CitizenLayout.required_tech = 0x68.
// Original CitizenLayout.luxury = 0x6c.
// Original CitizenLayout.research = 0x70.
// Original CitizenLayout.tax = 0x74.
// Original CitizenLayout.corruption = 0x78.
// Original CitizenLayout.construction = 0x7c.
// Original CitizenLayout size = 0x80.
struct Citizen : View<Citizen, CitizenLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("CTZN");
	CIV3_FIELDS(unread, is_default, name, civilopedia, plural, required_tech, luxury, research, tax, corruption,
	            construction)
};

namespace citizen {

Citizen construct(rc::Cpu& c, Citizen z);
int32_t read(rc::Cpu& c, Citizen z, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Citizen z, gaddr<CrtFile> file);

} // namespace citizen

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::citizen::write, biq_citizen_write);
CIV3_NATIVE(thiscall, civ3::biq::citizen::construct, biq_citizen_construct);
CIV3_NATIVE(thiscall, civ3::biq::citizen::read, biq_citizen_read);
