// The Civilopedia (civ3/include/civ3/ui/civilopedia.h).

#include "civ3/ui/civilopedia.h"

#include <cstring>
#include <algorithm>
#include <iterator>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(civilopedia_show);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(surface_set_style1);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(qsort);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(terrain_name);
CIV3_HAND_WRITTEN(civilopedia_clear);
CIV3_HAND_WRITTEN(civilopedia_building_construct);
CIV3_HAND_WRITTEN(civilopedia_good_construct);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

namespace {

// The bytes of two texts compared as strcmp does them, unsigned: -1, 0 or 1.
int32_t compare_text(rc::Cpu& c, uint32_t a, uint32_t b) {
	for (;; ++a, ++b) {
		const uint8_t x = rc::rd8(c.mem, a), y = rc::rd8(c.mem, b);
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

// An entry's name for its order: copied with the German letters spelt out
// (ß, ä, ö, ü as ss, ae, oe, ue), raised, and without a leading "THE ".
void sorting_name(rc::Cpu& c, uint32_t to, uint32_t from) {
	uint32_t at = to;
	for (uint8_t ch; (ch = rc::rd8(c.mem, from)) != 0; ++from) {
		const char* spelt = ch == 0xdf ? "ss" : ch == 0xe4 ? "ae" : ch == 0xf6 ? "oe" : ch == 0xfc ? "ue" : nullptr;
		if (spelt) {
			rc::wr8(c.mem, at++, static_cast<uint8_t>(spelt[0]));
			rc::wr8(c.mem, at++, static_cast<uint8_t>(spelt[1]));
		} else {
			rc::wr8(c.mem, at++, ch);
		}
	}
	rc::wr8(c.mem, at, 0);
}

void drop_article(rc::Cpu& c, uint32_t name) {
	crt::upper_case(c, name);
	const uint32_t n = static_cast<uint32_t>(std::strlen(ptr(c, globals::str_the)));
	if (std::strncmp(ptr(c, globals::str_the), ptr(c, name), n) == 0)
		civ3::guest_copy(c, name, name + n, std::strlen(ptr(c, name + n)) + 1);
}

} // namespace

// Its entries and the kinds' tables of links freed: the tables of the first
// sixteen kinds alone, at the entries' indexes.
void civilopedia_clear(rc::Cpu& c, Civilopedia self) {
	if (self.entries()) {
		for (int32_t k = 0; k < self.count(); ++k) {
			if (k < 0x10 && self.links()[u32(k)]) {
				direct<crt::operator_delete>(c, gaddr<void>(self.links()[u32(k)]));
				self.links()[u32(k)] = 0;
			}
			if (const uint32_t entry = rc::rd32(c.mem, self.entries() + 4 * u32(k))) {
				call_virtual(c, entry, 0, {1});
				rc::wr32(c.mem, self.entries() + 4 * u32(k), 0);
			}
		}
		direct<crt::operator_delete>(c, gaddr<void>(self.entries()));
		self.entries() = 0;
	}
	self.count() = 0;
}

// The qsort order of the entries (civilopedia_read's): by their names as
// sorting_name makes them, then by their keys raised. The two texts are
// made where the original's frame has them, 0x48 bytes each.
int32_t civilopedia_compare(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b) {
	const uint32_t first = c.esp - 0x48, second = c.esp - 0x90;
	const uint32_t x = rc::rd32(c.mem, a.addr), y = rc::rd32(c.mem, b.addr);
	sorting_name(c, first, x + offsetof(CivilopediaEntryLayout, name));
	sorting_name(c, second, y + offsetof(CivilopediaEntryLayout, name));
	drop_article(c, first);
	drop_article(c, second);
	if (const int32_t by_name = compare_text(c, first, second)) return by_name;
	copy_str(c, first, x + offsetof(CivilopediaEntryLayout, key));
	copy_str(c, second, y + offsetof(CivilopediaEntryLayout, key));
	crt::upper_case(c, second);
	crt::upper_case(c, first);
	return compare_text(c, first, second);
}

// The index of the entry of `key`, or -1.
int32_t civilopedia_find_key(rc::Cpu& c, Civilopedia self, uint32_t key) {
	for (int32_t k = 0; k < self.count(); ++k)
		if (compare_text(c, key, rc::rd32(c.mem, self.entries() + 4 * u32(k)) + offsetof(CivilopediaEntryLayout, key)) == 0) return k;
	return -1;
}

int32_t civilopedia_link(rc::Cpu& c, Civilopedia self, int32_t index, int32_t kind) {
	return static_cast<int32_t>(rc::rd32(c.mem, self.links()[u32(kind)] + u32(index) * 4));
}

int32_t civilopedia_link_record(rc::Cpu&, Civilopedia self, int32_t link) {
	if (link < 0 || link > self.count()) return -1;
	return self.entry(link).record();
}

int32_t civilopedia_link_kind(rc::Cpu&, Civilopedia self, int32_t link) {
	if (link < 0 || link > self.count()) return -1;
	return self.entry(link).kind();
}

int32_t civilopedia_find(rc::Cpu& c, Civilopedia self, uint32_t name, int32_t kind) {
	for (int32_t i = 0; i < self.count(); ++i) {
		const CivilopediaEntry e = self.entry(i);
		if (e.kind() == kind && !std::strcmp(ptr(c, name), ptr(c, e.name().addr))) return i;
	}
	return -1;
}

void civilopedia_open(rc::Cpu& c, Civilopedia self, uint32_t key, uint8_t remember) {
	constexpr uint32_t depth = 0x18;
	int32_t found = -1;
	for (int32_t i = 0; i < self.count(); ++i)
		if (!std::strcmp(ptr(c, key), ptr(c, self.entry(i).key().addr))) {
			found = i;
			break;
		}
	direct_at<civilopedia_show_entry>(c, depth, self, found, remember);
}

void civilopedia_show_entry(rc::Cpu& c, Civilopedia self, int32_t index, uint8_t remember) {
	constexpr uint32_t depth = 0x10;
	const auto shown = [&] { return method_at(c, depth, civ3_window_shown, self.addr) != 0; };
	if (shown() && self.current() != -1) virtual_at(c, depth, self.entry(self.current()).addr, CivilopediaEntry::leave_slot);
	bool paged = false;
	int32_t page = 0;
	if (index >= 0 && index <= self.count()) {
		self.current() = index;
		self.entry(index).shown_more() = 0;
		const CivilopediaEntry e = self.entry(self.current());
		if (const CivilopediaSection head(c, e.addr); e.is_section() && head.paged()) {
			paged = true;
			page = head.page();
		}
	} else {
		self.current() = -1;
	}
	if (!shown()) {
		const CivilopediaStep step(c, direct_at<crt::operator_new>(c, depth, 0x10u).addr);
		self.step().set(step.addr);
		step.next() = 0;
		step.previous() = 0;
		step.entry() = self.current();
		step.page() = paged ? page : 0;
		direct_at<civilopedia_show>(c, depth, self);
		return;
	}
	if (remember) {
		for (CivilopediaStep at = *self.step(); const uint32_t next = at.next();) {
			at.next() = CivilopediaStep(c, next).next();
			direct_at<crt::operator_delete>(c, depth, gaddr<void>(next));
			at = *self.step();
		}
		if (self.current() != self.step()->entry()) {
			const uint32_t added = direct_at<crt::operator_new>(c, depth, 0x10u).addr;
			self.step()->next() = added;
			CivilopediaStep(c, added).previous() = self.step().get();
			self.step().set(added);
			self.step()->next() = 0;
			self.step()->entry() = self.current();
		}
		self.step()->page() = paged ? page : 0;
	}
	if (self.page_sound()) {
		call_at(c, depth, civ3_play_sound_effect, {0x1a});
	} else {
		self.page_sound() = 1;
	}
	virtual_at(c, depth, self.addr, Civilopedia::refresh_slot);
}

void civilopedia_show(rc::Cpu& c, Civilopedia self) {
	// The pictures' surface, where the original's frame has it; the calls
	// go below it.
	constexpr uint32_t depth = 0x2d4;
	const uint32_t surface = c.esp - 0x2c4;
	const uint32_t f = self.addr;
	method_at(c, depth, civ3_surface_construct, surface);
	self.hover_letter() = -1;
	self.hover() = -1;
	self.page_sound() = 1;
	// Its fonts: of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's styles 1, 2
	// and 4.
	constexpr uint32_t fonts[][2] = {{0x18, 0}, {0x12, 0}, {0xe, 0}, {0xc, 0}, {0xc, 1}, {0xc, 2}, {0xc, 4}};
	for (uint32_t k = 0; k < std::size(fonts); ++k)
		rc::wr32(c.mem, f + 0x2d2c + 4 * k, call_at(c, depth, civ3_font_get, {fonts[k][0], fonts[k][1], 0}));
	// Blue, the same in both of jgl's formats, which the original asks
	// IsRGB565 (slot 0xb4) about first.
	method_at(c, depth, civ3_surface_set_style1, f + 0x274, {0x8000001f, ~0u, 2, 2});
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 1});
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, u32(x), u32(y), u32(w), u32(h), 1, 1});
	};
	// The whole picture, its height asked first (none without its jgl
	// surface).
	const auto whole = [&](uint32_t sprite) {
		const auto jgl = [&] { return Surface(c, surface).jgl_surface().get(); };
		const int32_t h = jgl() ? static_cast<int32_t>(virtual_at(c, depth, jgl(), jgl_surface::height)) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(virtual_at(c, depth, jgl(), jgl_surface::width)) : 0;
		cut(sprite, 0, 0, w, h);
	};
	// The pages' cover-ups, the game's own, and the backgrounds of its
	// eight looks [guess: A to G by the kind shown].
	for (uint32_t k = 0; k < 8; ++k) {
		read(rc::rd32(c.mem, globals::civilopedia_cover_pictures + 4 * k));
		whole(globals::civilopedia_covers + Sprite::size * k);
	}
	for (uint32_t k = 0; k < 8; ++k) {
		read(rc::rd32(c.mem, globals::civilopedia_backgrounds + 4 * k));
		cut(f + 0x2d48 + Sprite::size * k, 0xac, 0xb, 0x2a5, 0x2de);
	}
	method_at(c, depth, civ3_window_create, f,
	          {u32((Field<int32_t>(c.mem, globals::screen_width) - 0x400) / 2 + 0xac),
	           u32((Field<int32_t>(c.mem, globals::screen_height) - 0x300) / 2 + 0xb), 0x2a5, 0x2de, 0, 0, 0, 0, 0});
	// The bars of the 17 sections, each its colour's picture.
	for (uint32_t k = 0; k < 17; ++k) {
		read(globals::civilopedia_bars + 0x40 * k);
		whole(f + 0x3008 + Sprite::size * k);
	}
	// The arrows forward and back, three each (normal, lit and pressed
	// [guess]).
	read(globals::str_civilopedia_fwdback_arrows);
	for (int32_t x = 0x35, k = 0; x < 0x95; x += 0x20, ++k) {
		const uint32_t sprite = f + 0x32f4 + Sprite::size * u32(k);
		cut(sprite + 0x84, x - 0x10, 1, 0x10, 0x18);
		cut(sprite, x, 1, 0x10, 0x18);
	}
	read(globals::str_civilopedia_description_box);
	for (int32_t x = 1, k = 0; x < 0x136; x += 0x67, ++k) cut(f + 0x33fc + Sprite::size * u32(k), x, 1, 0x66, 0x11);
	// The advances' eight boxes, two in a row.
	read(globals::str_civilopedia_advances);
	for (int32_t k = 0; k < 8; ++k) cut(f + 0x2ea8 + Sprite::size * u32(k), k & 1 ? 0x87 : 1, k / 2 * 0xcb + 1, 0x85, 0xca);
	// The up, next and back arrows.
	read(globals::str_civilopedia_arrows);
	for (int32_t x = 0x11, up = 1, k = 0; x < 0x71; x += 0x20, up += 0x19, ++k) {
		const uint32_t sprite = f + 0x3504 + Sprite::size * u32(k);
		cut(sprite - 0x84, x - 0x10, 1, 0x10, 0x18);
		cut(sprite, x, 1, 0x10, 0x18);
		cut(sprite + 0x84, up, 0x1a, 0x18, 0x10);
	}
	method_at(c, depth, civ3_surface_release, surface);
	// Its buttons: the close button (0), the up (3), back (2) and next (1)
	// arrows, each its pictures.
	const auto button = [&](uint32_t at, int32_t id, int32_t x, int32_t y, Sprite pictures) {
		direct_at<button_create>(c, depth, Button(c, f + at), gaddr<const char>(0), id, x, y, pictures.width(),
		                         pictures.height(), gaddr<void>(f), 0u);
		for (uint32_t k = 0; k < 3; ++k) Button(c, f + at).images()[k] = pictures.addr + Sprite::size * k;
	};
	const Sprite close(c, globals::close_button_sprites), up(c, f + 0x3588), back(c, f + 0x3480), next(c, f + 0x3504);
	button(0x365c, 0, 0x24c - close.width() / 2, 0x2b6, close);
	button(0x3d30, 3, 0x24c - up.width() / 2, 0x14b, up);
	button(0x4ad8, 2, 0x243 - back.width() / 2 - back.width(), 0x15b, back);
	button(0x4404, 1, next.width() / 2 + 0xa + 0x24c, 0x15b, next);
	// The scroll bars of a tech's page: of the rows and of the columns of
	// what it allows.
	const uint32_t row_bar = globals::civilopedia_row_scroll, column_bar = globals::civilopedia_column_scroll;
	method_at(c, depth, civ3_scroll_bar_create, row_bar, {0x1b, 0x228, 0x14, 0x96, f, 0, 0});
	virtual_at(c, depth, row_bar, 8);
	method_at(c, depth, civ3_scroll_bar_create, column_bar, {0x94, 0x208, 0x12c, 0x14, f, 1, 0});
	rc::wr32(c.mem, column_bar + 0x5dc, globals::slider_track_sprite);
	virtual_at(c, depth, column_bar, 8);
	method_at(c, depth, civ3_window_open, f, {0});
	call_at(c, depth, civ3_play_sound_effect, {0x15});
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, f, 0x110, {0, 0, 0});
	method_at(c, depth, civ3_surface_destruct, surface);
}

void civilopedia_read(rc::Cpu& c, Civilopedia self, uint32_t texts, uint32_t icons, uint8_t keep) {
	// The text reader and the two files' paths, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x458;
	const uint32_t reader = c.esp - 0x430, icons_path = c.esp - 0x214, texts_path = c.esp - 0x110;
	const uint32_t f = self.addr;
	const uint32_t texts_at = f + 0x9074, icons_at = f + 0x574;
	const auto set = [&](uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); };
	const auto count_of = [&](uint32_t global) { return static_cast<int32_t>(rc::rd32(c.mem, global)); };
	const auto alloc = [&](uint32_t size) { return direct_at<crt::operator_new>(c, depth, size).addr; };
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto open = [&](uint32_t path, uint32_t section) {
		return method_at(c, depth, civ3_text_reader_open, reader, {path, section});
	};
	const auto read_line = [&] { return method_at(c, depth, civ3_text_reader_read_line, reader); };
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true)
		    .addr;
	};
	method_at(c, depth, civ3_text_reader_construct, reader);
	self.current() = -1;
	self.step().set(0);
	copy_str(c, icons_path, resolve(icons));
	copy_str(c, texts_path, resolve(texts));
	// The same files read before are kept, where `keep`.
	if (keep && crt::same_ignoring_case(c, texts_at, texts_path) && crt::same_ignoring_case(c, icons_at, icons_path)) {
		Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
		return;
	}
	copy_str(c, texts_at, texts_path);
	copy_str(c, icons_at, icons_path);
	method_at(c, depth, civ3_civilopedia_clear, f);
	method_at(c, depth, civ3_text_reader_init, reader, {0x400});
	// The game concepts' keys (GAME_CONCEPTS_KEYS), up to an empty line or
	// one of '#', a list of 0x10-byte nodes (the next at 4, the key's copy
	// on the heap at 0xc).
	uint32_t head = 0, last = 0;
	int32_t keys = 0;
	if (!open(texts_at, globals::str_game_concepts_keys)) {
		for (;;) {
			const uint32_t line = read_line();
			if (!rc::rd8(c.mem, line) || rc::rd8(c.mem, line) == '#') break;
			const uint32_t node = alloc(0x10);
			if (!head) head = node;
			else set(last + 4, node);
			set(node + 4, 0);
			last = node;
			const uint32_t key = alloc(u32(static_cast<int32_t>(std::strlen(ptr(c, line)))) + 1);
			set(node + 0xc, key);
			copy_str(c, key, line);
			++keys;
		}
	}
	// Each kind's table of its records' entries, -1 for none: the goods'
	// three, the governments', the buildings' three, the techs', the worker
	// jobs' (one more), the terrains' (three more), the unit types', the 17
	// sections' and the civilizations'.
	set(f + 0x3618, 0);
	const auto table = [&](uint32_t at, int32_t n, bool always) {
		if (n || always) set(f + at, alloc(u32(n) * 4));
		for (int32_t k = 0; k < n; ++k) set(rc::rd32(c.mem, f + at) + 4 * u32(k), ~0u);
	};
	const int32_t goods = count_of(globals::scenario_good_count), governments = count_of(globals::scenario_government_count);
	const int32_t buildings = count_of(globals::scenario_building_count), techs = count_of(globals::scenario_tech_count);
	const int32_t jobs = count_of(globals::scenario_worker_job_count), terrains = count_of(globals::scenario_terrain_count);
	const int32_t unit_types = count_of(globals::scenario_unit_type_count);
	const int32_t civs = count_of(globals::scenario_civilization_count);
	if (goods) {
		for (const uint32_t at : {0x361cu, 0x3620u, 0x3624u}) set(f + at, alloc(u32(goods) * 4));
	}
	for (int32_t k = 0; k < goods; ++k)
		for (const uint32_t at : {0x361cu, 0x3620u, 0x3624u}) set(rc::rd32(c.mem, f + at) + 4 * u32(k), ~0u);
	table(0x3628, governments, false);
	if (buildings) {
		for (const uint32_t at : {0x362cu, 0x3640u, 0x3644u}) set(f + at, alloc(u32(buildings) * 4));
	}
	for (int32_t k = 0; k < buildings; ++k)
		for (const uint32_t at : {0x362cu, 0x3640u, 0x3644u}) set(rc::rd32(c.mem, f + at) + 4 * u32(k), ~0u);
	table(0x3630, techs, false);
	table(0x3634, jobs + 1, true);
	table(0x3638, terrains + 3, true);
	table(0x363c, unit_types, false);
	table(0x364c, 17, true);
	table(0x3648, civs, false);
	// The entries: the sections, the concepts, and the records', but the
	// unit types that are another's (0xa0, not -1) and the barbarians.
	const uint32_t types = rc::rd32(c.mem, globals::scenario_unit_types);
	int32_t duplicates = 0;
	for (int32_t k = 0; k < unit_types; ++k)
		if (static_cast<int32_t>(rc::rd32(c.mem, types + 0x138 * u32(k) + 0xa0)) != -1) ++duplicates;
	self.count() = civs - duplicates + governments + terrains + jobs + unit_types + goods + buildings + techs + keys + 0x14;
	self.entries() = alloc(u32(self.count()) * 4);
	int32_t n = 0;
	const auto add = [&](uint32_t e) { set(self.entries() + 4 * u32(n++), e); };
	// A section's head: its name's label, its number (Civilopedia::Section),
	// the kinds of entries it lists and its own kind.
	struct Section {
		uint32_t label;
		int32_t number;
		uint32_t kinds;
		int32_t kind;
	};
	static constexpr Section sections[17] = {
	    {labels::civilopedia_main, 0, 0x2000, 0xf},          {labels::game_concepts, 0xb, 1, 0xd},
	    {labels::governments, 6, 0x10, 0xd},                 {labels::city_improvements, 5, 0x20, 0xd},
	    {labels::civilization_advances, 2, 0x40, 0xd},       {labels::resources, 0xa, 0x4000, 0xd},
	    {labels::worker_actions, 8, 0x80, 0xd},              {labels::terrain, 9, 0x100, 0xd},
	    {labels::units_section, 7, 0x200, 0xd},              {labels::great_wonders, 3, 0x400, 0xd},
	    {labels::small_wonders, 4, 0x800, 0xd},              {labels::tribes, 1, 0x1000, 0xd},
	    {labels::civilopedia_index, 0xc, 0x1fff, 0xd},       {labels::bonus_resources, 0xd, 2, 0xe},
	    {labels::luxury_resources, 0xe, 4, 0xe},             {labels::strategic_resources, 0xf, 8, 0xe},
	    {labels::resource_index, 0x10, 0xe, 0xe}};
	for (const Section& sec : sections) {
		const uint32_t e = alloc(0x820);
		add(e ? direct_at<civilopedia_section_construct>(c, depth, CivilopediaSection(c, e), sec.number, sec.kinds,
		                                                 gaddr<const char>(label(sec.label)), sec.kind)
		            .addr
		      : 0);
	}
	// An entry's fields as the inlined constructors set them, its name and
	// key copied whole, cut to 0x40 bytes each.
	const auto fill = [&](uint32_t e, uint32_t vtable, int32_t kind, uint32_t name, uint32_t key) {
		set(e, vtable);
		for (const uint32_t at : {0x124u, 0x128u, 0x11cu, 0x114u}) set(e + at, 0);
		set(e + 0x10c, u32(kind));
		for (const uint32_t at : {0x118u, 0x120u}) set(e + at, ~0u);
		copy_str(c, e + 4, name);
		rc::wr8(c.mem, e + 0x43, 0);
		copy_str(c, e + 0x44, key);
		rc::wr8(c.mem, e + 0x83, 0);
	};
	// The entry of what has no text: "INVALID", under `key`.
	const auto invalid = [&](uint32_t e, uint32_t key) {
		set(e, globals::civilopedia_invalid_vtable);
		for (const uint32_t at : {0x124u, 0x128u, 0x11cu, 0x114u}) set(e + at, 0);
		set(e + 0x10c, 0x10);
		for (const uint32_t at : {0x118u, 0x120u}) set(e + at, ~0u);
		copy_str(c, e + 4, label(labels::invalid));
		rc::wr8(c.mem, e + 0x43, 0);
		copy_str(c, e + 0x44, key);
		rc::wr8(c.mem, e + 0x83, 0);
	};
	// The concepts, each its first line from Text\Civilopedia.txt where the
	// scenario's file has not its section; the keys freed.
	for (uint32_t node = head; node;) {
		const uint32_t key = rc::rd32(c.mem, node + 0xc);
		uint32_t failed = open(texts_at, key);
		if (failed && !crt::same_ignoring_case(c, texts_at, globals::str_civilopedia_file))
			failed = open(globals::str_civilopedia_file, key);
		uint32_t line = 0;
		if (!failed) line = read_line();
		if (!failed && rc::rd8(c.mem, line) != '#') {
			const uint32_t e = alloc(0x12c);
			if (e) {
				fill(e, globals::civilopedia_concept_vtable, 0, line, key);
				set(e + 0x110, ~0u);
			}
			add(e);
		} else {
			const uint32_t e = alloc(0x12c);
			if (e) invalid(e, key);
			add(e);
		}
		const uint32_t next = rc::rd32(c.mem, node + 4);
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(rc::rd32(c.mem, node + 0xc)));
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(node));
		node = next;
	}
	// A record's entry, the invalid one where its key is empty (its name
	// as the key).
	const auto records = [&](int32_t count, uint32_t base, uint32_t size, uint32_t key_at, auto name, auto make) {
		for (int32_t i = 0; i < count; ++i) {
			const uint32_t rec = rc::rd32(c.mem, base) + size * u32(i);
			if (!rc::rd8(c.mem, rec + key_at)) {
				const uint32_t e = alloc(0x12c);
				if (e) invalid(e, name(rec));
				add(e);
			} else {
				add(make(i, rec));
			}
		}
	};
	const auto at = [](uint32_t offset) { return [offset](uint32_t rec) { return rec + offset; }; };
	// The inlined constructors' entries of 0x130 bytes, the record at 0x12c.
	const auto inline_entry = [&](uint32_t vtable, int32_t kind, uint32_t name_at, uint32_t key_at) {
		return [&, vtable, kind, name_at, key_at](int32_t i, uint32_t rec) {
			const uint32_t e = alloc(0x130);
			if (!e) return 0u;
			fill(e, vtable, kind, rec + name_at, rec + key_at);
			set(e + 0x110, u32(i));
			set(e + 0x12c, rec);
			return e;
		};
	};
	const auto constructed = [&](uint32_t size, auto construct) {
		return [&, size, construct](int32_t i, uint32_t) {
			const uint32_t e = alloc(size);
			return e ? method_at(c, depth, construct, e, {u32(i)}) : 0u;
		};
	};
	records(techs, globals::scenario_techs, 0x74, 0x24, at(4), inline_entry(globals::civilopedia_tech_vtable, 6, 4, 0x24));
	records(buildings, globals::scenario_buildings, 0x110, 0x64, at(0x44),
	        constructed(0x130, civ3_civilopedia_building_construct));
	records(goods, globals::scenario_goods, 0x5c, 0x1c, at(4), constructed(0x130, civ3_civilopedia_good_construct));
	for (int32_t i = 0; i < unit_types; ++i) {
		const uint32_t rec = types + 0x138 * u32(i);
		if (static_cast<int32_t>(rc::rd32(c.mem, rec + 0xa0)) != -1) continue;
		if (!rc::rd8(c.mem, rec + 0x28)) {
			const uint32_t e = alloc(0x12c);
			if (e) invalid(e, rec + 8);
			add(e);
		} else {
			add(inline_entry(globals::civilopedia_unit_vtable, 9, 8, 0x28)(i, rec));
		}
	}
	const auto job = [&](int32_t i, uint8_t made) {
		const uint32_t e = alloc(0x134);
		return e ? direct_at<civilopedia_worker_job_construct>(c, depth, CivilopediaMadeEntry(c, e), i, made).addr : 0;
	};
	records(jobs, globals::scenario_worker_jobs, 0x74, 0x24, at(4), [&](int32_t i, uint32_t) { return job(i, 0); });
	// And one more worker job's, the game's own: the colony's.
	add(job(std::max(jobs, 0), 1));
	// The terrains, their names asked of the records, and those up to 17
	// that the scenario has not, the game's own.
	const auto terrain = [&](int32_t i, uint8_t made) {
		const uint32_t e = alloc(0x134);
		return e ? direct_at<civilopedia_terrain_construct>(c, depth, CivilopediaMadeEntry(c, e), i, made).addr : 0;
	};
	for (int32_t i = 0; i < terrains; ++i) {
		const uint32_t rec = rc::rd32(c.mem, globals::scenario_terrains) + 0xf0 * u32(i);
		if (!rc::rd8(c.mem, rec + 0x2c)) {
			const uint32_t e = alloc(0x12c);
			if (e) invalid(e, method_at(c, depth, civ3_terrain_name, rec));
			add(e);
		} else {
			add(terrain(i, 0));
		}
	}
	for (int32_t i = std::max(terrains, 0); i < 0x11; ++i) add(terrain(i, 1));
	records(governments, globals::scenario_governments, 0x1e8, 0x6c, at(0x2c),
	        inline_entry(globals::civilopedia_government_vtable, 4, 0x2c, 0x6c));
	// The civilizations but the barbarians, their names asked of the
	// records (Civilization::get_name_slot, slot 0xc) once each is made.
	for (int32_t i = 1; i < civs; ++i) {
		const uint32_t rec = rc::rd32(c.mem, globals::scenario_civilizations) + 0x974 * u32(i);
		const bool missing = !rc::rd8(c.mem, rec + 0x54);
		const uint32_t e = alloc(0x12c);
		if (e) {
			const uint32_t name = virtual_at(c, depth, rec, 0xc);
			if (missing) {
				invalid(e, name);
			} else {
				set(e + 0x110, u32(i));
				fill(e, globals::civilopedia_concept_vtable, 0xc, name, rec + 0x54);
			}
		}
		add(e);
	}
	// In order (civilopedia_compare), each its place, and the kinds' tables
	// of them (all past 0xd in 0xd's, none of the concepts' or invalid's).
	call_at(c, depth, civ3_qsort, {self.entries(), u32(self.count()), 4, entries::civilopedia_compare});
	for (int32_t i = 0; i < self.count(); ++i) {
		const uint32_t e = self.entry(i).addr;
		set(e + 0x108, u32(i));
		const int32_t kind = static_cast<int32_t>(rc::rd32(c.mem, e + 0x10c));
		if (kind != 0 && kind != 0x10)
			set(rc::rd32(c.mem, f + 0x3618 + 4 * u32(std::min(kind, 0xd))) + 4 * rc::rd32(c.mem, e + 0x110), u32(i));
		// Its icons' two lines (#ICON_<key> of the icons' file), none for
		// the kinds 5, 0xa and 0xb or a line of '#'.
		const auto icon = [&](uint32_t to, uint32_t from) {
			if (from && rc::rd8(c.mem, from) != '#') copy_str(c, e + to, from);
			else rc::wr8(c.mem, e + to, 0);
			rc::wr8(c.mem, e + to + 0x3f, 0);
		};
		if (kind == 0xa || kind == 5 || kind == 0xb) {
			icon(0xc4, 0);
			icon(0x84, 0);
			continue;
		}
		rc::wr8(c.mem, globals::temp_str, 0);
		civ3::guest_copy(c, globals::temp_str, "ICON_", 6);
		copy_str(c, globals::temp_str + 5, e + 0x44);
		if (open(icons_at, globals::temp_str)) {
			icon(0xc4, 0);
			icon(0x84, 0);
		} else {
			icon(0xc4, read_line());
			icon(0x84, read_line());
		}
	}
	// A unit type that is another's shares its entry.
	const uint32_t unit_links = rc::rd32(c.mem, f + 0x363c);
	for (int32_t i = 0; i < unit_types; ++i) {
		const auto other = static_cast<int32_t>(rc::rd32(c.mem, types + 0x138 * u32(i) + 0xa0));
		if (other != -1) set(unit_links + 4 * u32(i), rc::rd32(c.mem, unit_links + 4 * u32(other)));
	}
	for (int32_t i = 0; i < self.count(); ++i) virtual_at(c, depth, self.entry(i).addr, CivilopediaEntry::link_slot);
	for (int32_t i = 0; i < self.count(); ++i) direct_at<civilopedia_entry_sort_allowed>(c, depth, self.entry(i));
	method_at(c, depth, civ3_text_reader_close, reader);
	const uint32_t surface = f + 0x662c;
	const auto screen_w = Field<int32_t>(c.mem, globals::screen_width).get();
	const auto screen_h = Field<int32_t>(c.mem, globals::screen_height).get();
	method_at(c, depth, civ3_surface_init, surface, {u32(screen_w), u32(screen_h), 8, 1, 0, 0});
	method_at(c, depth, civ3_surface_fill, surface,
	          {0, 0, u32(Field<int32_t>(c.mem, globals::screen_width).get()),
	           u32(Field<int32_t>(c.mem, globals::screen_height).get()), 0xff});
	Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_clear, civ3::ui::civilopedia_clear);
CIV3_ADAPTER(civilopedia_compare, civ3::ui::civilopedia_compare);
CIV3_ADAPTER(civilopedia_find_key, civ3::ui::civilopedia_find_key);
CIV3_ADAPTER(civilopedia_find, civ3::ui::civilopedia_find);
CIV3_ADAPTER(civilopedia_link, civ3::ui::civilopedia_link);
CIV3_ADAPTER(civilopedia_link_record, civ3::ui::civilopedia_link_record);
CIV3_ADAPTER(civilopedia_link_kind, civ3::ui::civilopedia_link_kind);
CIV3_ADAPTER(civilopedia_open, civ3::ui::civilopedia_open);
CIV3_ADAPTER(civilopedia_show_entry, civ3::ui::civilopedia_show_entry);
CIV3_ADAPTER(civilopedia_show, civ3::ui::civilopedia_show);
CIV3_ADAPTER(civilopedia_read, civ3::ui::civilopedia_read);
