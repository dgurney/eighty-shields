// The Civilopedia's sections' heads: the entries that list a section's
// entries, the three kinds of resources' and the main one, which lists the
// sections. A head's page is a list box of the entries' names and small
// pictures, scrolled to the letter chosen on the form's alphabet.
#pragma once

#include "civ3/native.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/list_box.h"

namespace civ3 {

// A list box that keeps a value of each row (constructor
// tagged_list_box_construct), 0x6e8 bytes: the list box's own fields
// (ListBox, whose vbtable places its form at 0x74 and its list's part at
// 0x5ec here), then its own.
struct TaggedListBoxLayout {
	uint8_t list_box[0x60];            // 0x000
	uint32_t values;                   // 0x060, each row's value, of the heap, `capacity` of them
	int32_t count;                     // 0x064, the rows added
	int32_t capacity;                  // 0x068
	uint32_t parent;                   // 0x06c, the form it is shown in
	uint8_t bases[0x6e8 - 0x70];       // 0x070
};
static_assert(offsetof(TaggedListBoxLayout, values) == 0x60);
static_assert(offsetof(TaggedListBoxLayout, parent) == 0x6c);
static_assert(sizeof(TaggedListBoxLayout) == 0x6e8);

struct TaggedListBox : View<TaggedListBox, TaggedListBoxLayout> {
	using View::View;
	CIV3_FIELDS(values, count, capacity, parent)

	ListBox box() const { return {mem, addr}; }
};

// A section's head (constructor civilopedia_section_construct, vtable
// civilopedia_section_vtable), 0x820 bytes.
struct CivilopediaSectionLayout {
	embed<CivilopediaEntry> entry;     // 0x000, its `record` the section's number (Civilopedia::Section)
	uint32_t kinds;                    // 0x12c, a bit for each kind of entry it lists
	int8_t page;                       // 0x130, the letter its list is at, where `paged`
	uint8_t paged;                     // 0x131
	uint8_t listed;                    // 0x132, whether its list is made
	uint8_t pad0;
	int32_t chosen;                    // 0x134, the entry chosen in its list, which choosing again opens; -1 once it is left
	embed<TaggedListBox> list;         // 0x138
};
static_assert(offsetof(CivilopediaSectionLayout, kinds) == 0x12c);
static_assert(offsetof(CivilopediaSectionLayout, page) == 0x130);
static_assert(offsetof(CivilopediaSectionLayout, listed) == 0x132);
static_assert(offsetof(CivilopediaSectionLayout, chosen) == 0x134);
static_assert(offsetof(CivilopediaSectionLayout, list) == 0x138);
static_assert(sizeof(CivilopediaSectionLayout) == 0x820);

struct CivilopediaSection : View<CivilopediaSection, CivilopediaSectionLayout> {
	using View::View;
	CIV3_FIELDS(entry, kinds, page, paged, listed, chosen, list)
};

namespace ui {

// The list box set up for `capacity` rows in `parent` (0x00423660): its
// values' array made where it has none, the box emptied and placed at
// `rect`.
void tagged_list_box_set_up(rc::Cpu& c, TaggedListBox self, gaddr<void> rect, int32_t capacity, gaddr<void> parent);

// A row of `text` and `id` added, of one line (0x00423750), where there is
// room: `value` kept for it, and `tag` given to its item.
void tagged_list_box_add(rc::Cpu& c, TaggedListBox self, gaddr<const char> text, int32_t id, uint32_t value, uint32_t tag);

// A section's head made (0x004d5c30): section `number`, which lists the
// entries of `kinds`, under `name`, an entry of `kind`; its key the
// section's (civilopedia_section_keys).
CivilopediaSection civilopedia_section_construct(rc::Cpu& c, CivilopediaSection self, int32_t number, uint32_t kinds,
                                                 gaddr<const char> name, int32_t kind);

// Its deleting destructor and destructor (0x004d5d10, 0x004d5d30).
CivilopediaSection civilopedia_section_delete(rc::Cpu& c, CivilopediaSection self, uint32_t flags);
void civilopedia_section_destruct(rc::Cpu& c, CivilopediaSection self);

// Its list's callbacks. A row's picture (0x004d5ea0, ListBox::row_draw):
// the row's entry's small one. A row chosen (0x004d5ed0, ListBox::
// on_select), for the head shown: chosen again, the list closed and the
// entry opened; else the head's letter becomes the entry's name's first
// (without a leading "THE "), which the history's step keeps, and the
// alphabet is redrawn.
void civilopedia_section_draw_row(rc::Cpu& c, uint32_t form, int32_t id, int32_t row, int32_t left, int32_t top);
void civilopedia_section_choose(rc::Cpu& c, int32_t id);

// Its page (0x004d5fc0): the head as an entry's; the history's step's
// letter taken; the first time its list made (the main one's of the
// sections, the others' of the entries of their kinds, in the entries'
// order); the list scrolled to the first row at or past the letter (the
// last where none is), that row's entry chosen, and the list shown.
void civilopedia_section_draw(rc::Cpu& c, CivilopediaSection self);

// Its pictures (0x004d68b0, 0x004d6ac0): its section's, of
// art\Civilopedia\Icons.
void civilopedia_section_draw_large_icon(rc::Cpu& c, CivilopediaSection self, int32_t x, int32_t y);
void civilopedia_section_draw_small_icon(rc::Cpu& c, CivilopediaSection self, int32_t x, int32_t y, uint32_t form);

// Its page left (0x004d6d20): nothing chosen, its list's window closed.
void civilopedia_section_leave(rc::Cpu& c, CivilopediaSection self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_set_up, tagged_list_box_set_up);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_add, tagged_list_box_add);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_section_construct, civilopedia_section_construct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_section_delete, civilopedia_section_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_section_destruct, civilopedia_section_destruct);
CIV3_NATIVE(cdecl, civ3::ui::civilopedia_section_draw_row, civilopedia_section_draw_row);
CIV3_NATIVE(cdecl, civ3::ui::civilopedia_section_choose, civilopedia_section_choose);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_section_draw, civilopedia_section_draw);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_section_draw_large_icon, civilopedia_section_draw_large_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_section_draw_small_icon, civilopedia_section_draw_small_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_section_leave, civilopedia_section_leave);
