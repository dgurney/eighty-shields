// The Civilopedia's entries: what every class's page uses, and the classes
// of the concepts and civilizations, of the invalid entry and their base.
#pragma once

#include "civ3/engine/files.h"
#include "civ3/native.h"
#include "civ3/ui/civilopedia.h"

namespace civ3::ui {

// An entry's name and its small picture's path (0x004cd720, 0x004cd730).
gaddr<char> civilopedia_entry_name(rc::Cpu& c, CivilopediaEntry self);
gaddr<char> civilopedia_entry_small_icon(rc::Cpu& c, CivilopediaEntry self);

// The paragraphs of the section `key` of the text file `path`, or of
// Text\Civilopedia.txt where that file has it not (0x004cd740), read
// through `reader`: its lines up to an empty one or one of '#', but the
// first where `skip_first` (a concept's name). A line of '^' starts a
// paragraph, without the '^'; the lines after it are joined to it, a space
// between. `lines` gets an array of the heap's strings and `count` their
// number; neither is set where the section is missing or empty (`lines` is
// 0 then).
void civilopedia_read_paragraphs(rc::Cpu& c, gaddr<const char> path, gaddr<const char> key, TextReader reader,
                                 gaddr<uint32_t> lines, gaddr<int32_t> count, uint8_t skip_first);

// An entry's links put in the order its page shows them, by the linked
// entries' kinds (0x004cda00): the techs, governments, small wonders, great
// wonders, improvements, units, resources and worker jobs, each kind's
// last first; those of other kinds are dropped.
void civilopedia_entry_sort_links(rc::Cpu& c, CivilopediaEntry self);

// An entry as another's page shows it (0x004cdc00): its small picture at
// (x, y) of the form, and its name in the form's small font by `style`: to
// the picture's right (1, 2), right-aligned under it (3), left-aligned (4),
// wrapped in 0x5a pixels (5), centred in them (6), or centred under it;
// styles 3, 4 and 6 cut a name too wide and end it with "...".
void civilopedia_entry_draw_link(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, int32_t style);

// A concept's or a civilization's entry (vtable civilopedia_concept_vtable).
// Its deleting destructor and destructor (0x004ce040, 0x004ce060): its
// texts and links freed.
CivilopediaEntry civilopedia_concept_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags);
void civilopedia_concept_destruct(rc::Cpu& c, CivilopediaEntry self);
// Its page (0x004ce140): its kind's bar, its large picture and its name;
// its texts read where they are not yet; then its text's paragraphs, or its
// description's where its second page is shown and it has one.
void civilopedia_concept_draw(rc::Cpu& c, CivilopediaEntry self);
// Its pictures (0x004ce420, 0x004ce570): its own, or the Civilopedia's
// icon where it has none, read and drawn at (x, y) of the Civilopedia, and
// the small one in a red square of `form`.
void civilopedia_concept_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_concept_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t form);

// The entry of what has no text (vtable civilopedia_invalid_vtable): as a
// concept's (0x004d6d50, 0x004d6d70), but its page (0x004d6e50) shows its
// text and then its description, and its pictures (0x004d7110, 0x004d7150)
// are a black square of the Civilopedia and a red one of `form`.
CivilopediaEntry civilopedia_invalid_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags);
void civilopedia_invalid_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_invalid_draw(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_invalid_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_invalid_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t form);

// The base class's deleting destructor (0x004d71a0, vtable
// civilopedia_entry_vtable, whose other slots are pure).
CivilopediaEntry civilopedia_entry_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags);

namespace civilopedia {

// What the classes' pages share. Their calls go `depth` bytes below c.esp,
// below the caller's frame.

// An entry's texts and links freed, as every class's destructor does.
void free_texts(rc::Cpu& c, CivilopediaEntry self);

// A page's head: its kind's bar, its large picture where `icon`, and its
// name at (0x33, name_y) in green; then the text's styles and fonts.
void draw_head(rc::Cpu& c, uint32_t depth, CivilopediaEntry self, bool icon, int32_t name_y);

// An entry's texts read where either is not yet: its text (without its
// first line where `skip_first`) and its description, #DESC_<key>. `reader`
// (a TextReader's 0x21c bytes) and `key` (0x45 bytes) are the caller's
// frame's.
void read_texts(rc::Cpu& c, uint32_t depth, CivilopediaEntry self, uint32_t reader, uint32_t key, bool skip_first);

// Paragraphs drawn down from `y` in the page's text column: one of '^'
// without it and wrapped, the others as they are. Where the next goes.
int32_t draw_paragraphs(rc::Cpu& c, uint32_t depth, Field<uint32_t> lines, Field<int32_t> count, int32_t y);

// A picture of `side` pixels square read from `path` (resolved by the
// scenario; none read for 0) through a surface and a sprite of the caller's
// frame (0x2b8 and 0x2c bytes), and drawn at (x, y) of the surface `to`.
// `sprite_first` is the order the two are released in.
void draw_picture(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t sprite, uint32_t path, int32_t side,
                  uint32_t to, int32_t x, int32_t y, bool sprite_first);

// A small picture's red square at (x, y) of `form`.
void draw_small_square(rc::Cpu& c, uint32_t depth, uint32_t form, int32_t x, int32_t y);

// The letter a name is listed under: its first in upper case, past a
// leading "THE " (in any case).
int8_t first_letter(const rc::Cpu& c, uint32_t name);

} // namespace civilopedia

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::civilopedia_entry_name, civilopedia_entry_name);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_entry_small_icon, civilopedia_entry_small_icon);
CIV3_NATIVE(stdcall, civ3::ui::civilopedia_read_paragraphs, civilopedia_read_paragraphs);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_entry_sort_links, civilopedia_entry_sort_links);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_entry_draw_link, civilopedia_entry_draw_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_concept_delete, civilopedia_concept_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_concept_destruct, civilopedia_concept_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_concept_draw, civilopedia_concept_draw);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_concept_draw_large_icon, civilopedia_concept_draw_large_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_concept_draw_small_icon, civilopedia_concept_draw_small_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_invalid_delete, civilopedia_invalid_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_invalid_destruct, civilopedia_invalid_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_invalid_draw, civilopedia_invalid_draw);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_invalid_draw_large_icon, civilopedia_invalid_draw_large_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_invalid_draw_small_icon, civilopedia_invalid_draw_small_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_entry_delete, civilopedia_entry_delete);
