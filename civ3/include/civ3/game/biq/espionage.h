// The scenario's ESPN records, the diplomats' and spies' missions.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct EspionageLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	char description[128];             // 0x04, the prompt: "Choose the civilization for your embassy"
	char name[64];                     // 0x84
	char civilopedia_entry[32];        // 0xc4
	int32_t performed_by;              // 0xe4, bits: 1 diplomats, 2 spies (an agent's kind, espionage_can_run)
	int32_t base_cost;                 // 0xe8
};
static_assert(offsetof(EspionageLayout, description) == 0x04);
static_assert(offsetof(EspionageLayout, name) == 0x84);
static_assert(offsetof(EspionageLayout, civilopedia_entry) == 0xc4);
static_assert(offsetof(EspionageLayout, performed_by) == 0xe4);
static_assert(offsetof(EspionageLayout, base_cost) == 0xe8);
static_assert(sizeof(EspionageLayout) == 0xec);

struct Espionage : View<Espionage, EspionageLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("ESPN");
	CIV3_FIELDS(unread, description, name, civilopedia_entry, performed_by, base_cost)

	// The count the loader expects, which it only reports an error for, and
	// the records whose base_cost it sets for a file before 2.10.
	static constexpr int32_t expected_count = 9;
};

namespace espionage {

int32_t read(rc::Cpu& c, Espionage r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Espionage r, gaddr<CrtFile> file);

} // namespace espionage

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::espionage::write, biq_espionage_write);
CIV3_NATIVE(thiscall, civ3::biq::espionage::read, biq_espionage_read);
