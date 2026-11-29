// The scenario's CULT records, the opinions a culture has of a stronger one,
// from "in awe of" to "disdainful of".
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct CultureLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	FixedString<64> name;              // 0x04
	int32_t propaganda_chance;         // 0x44
	int32_t ratio_percent;             // 0x48, ratio_numerator * 100 / ratio_denominator in the files seen
	int32_t ratio_denominator;         // 0x4c, 1 from the constructor
	int32_t ratio_numerator;           // 0x50, 1 from the constructor
	int32_t initial_resistance_chance; // 0x54
	int32_t continued_resistance_chance; // 0x58
};
struct Culture : View<Culture, CultureLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("CULT");
	CIV3_FIELDS(unread, name, propaganda_chance, ratio_percent, ratio_denominator, ratio_numerator,
	            initial_resistance_chance, continued_resistance_chance)
};

namespace culture {

int32_t read(Culture r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(Culture r, gaddr<CrtFile> file);

} // namespace culture

} // namespace civ3::biq

