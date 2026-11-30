// The Civilopedia's entries: what every class's page uses, and the classes
// of the concepts and civilizations and of the invalid entry.
#pragma once

#include "civ3/engine/files.h"
#include "civ3/guest/native.h"
#include "civ3/ui/civilopedia.h"

namespace civ3::ui {

// The paragraphs of the section `key` of the text file `path`, or of
// Text\Civilopedia.txt where that file has it not (0x004cd740), read
// through `reader`: its lines up to an empty one or one of '#', but the
// first where `skip_first` (a concept's name). A line of '^' starts a
// paragraph, without the '^'; the lines after it are joined to it, a space
// between. `lines` gets an array of the heap's strings and `count` their
// number; neither is set where the section is missing or empty (`lines` is
// 0 then).
void civilopedia_entry_read_text(const char* path, const char* key, TextReader* reader, uint32_t* lines, int32_t* count, uint8_t skip_first);

void civilopedia_concept_destruct(CivilopediaEntry* self);

void civilopedia_invalid_destruct(CivilopediaEntry* self);

// The letter a name is listed under: its first in upper case, past a
// leading "THE " (in any case).
int8_t civilopedia_first_letter(char* name);

} // namespace civ3::ui

