// The art and texts that a scenario's load reads anew for its interface
// (0x0059a760, civ3/game/scenario_load.cpp): the units' palettes, the
// citizens' heads and texts, the leaders' pictures of the main screen, the
// advisors' backgrounds, pictures, tabs and texts, and the diplomacy form's
// tables. Each file is resolved through the scenario's folders; most
// loaders keep the path they read last and read a file again only where the
// path differs (the C runtime's _stricmp, ASCII case folding).
//
// The surfaces and text readers are in the originals' frames, whose
// addresses go to their callees: they are where the originals have them,
// and the calls go below the frame.

#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/save.h"
#include "civ3/override.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/scenario_art.h"

#include <string>
#include <string_view>
#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(palette_construct);
CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(diplomacy_form_load_art);
CIV3_HAND_WRITTEN(diplomacy_form_reset);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_copy_surface);

namespace {

namespace globals = civ3::globals;
using civ3::gaddr;
using rc::Cpu;

uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

std::string_view text(const Cpu& c, uint32_t a) { return reinterpret_cast<const char*>(c.mem + a); }

// The file through the scenario's folders, from `depth` below the frame.
uint32_t resolve(Cpu& c, uint32_t depth, uint32_t name) {
	return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, civ3::Scenario(c, globals::scenario),
	                                                      gaddr<const char>(name), true)
	    .addr;
}

// The path kept where it differs from the one read last: false where it is
// the same, which the loaders do not read again.
bool changed(Cpu& c, uint32_t path, uint32_t kept) {
	if (strcasecmp(text(c, path).data(), text(c, kept).data()) == 0) return false;
	civ3::copy_str(c, kept, path);
	return true;
}

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = rc::rd8(c.mem, from + k);
		if (!b) break;
		rc::wr8(c.mem, to + k, b);
	}
	rc::wr8(c.mem, to + k, 0);
}

// A text reader's section of `lines` lines into buffers of 0x104 bytes
// from `at`, where it opens.
void read_lines(Cpu& c, uint32_t depth, uint32_t reader, uint32_t file, uint32_t section, uint32_t at,
                uint32_t lines) {
	if (civ3::method_at(c, depth, civ3_text_reader_open, reader, {file, section})) return;
	// The original pushes lstrcpynA's count before the line's read.
	for (uint32_t k = 0; k < lines; ++k)
		copy_line(c, at + 0x104 * k, civ3::method_at(c, depth + 4, civ3_text_reader_read_line, reader), 0x104);
}

void sprite(Cpu& c, uint32_t depth, uint32_t to, uint32_t surface, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
	civ3::method_at(c, depth, civ3_sprite_from_surface, to, {surface, x, y, w, h, 1, 1});
}

// A surface's JGL surface's height and width (its slots 0xdc and 0xd8),
// none without one.
constexpr uint32_t height_slot = 0xdc, width_slot = 0xd8;

// The whole surface copied into the sprite at `to`, its height asked first.
void copy_whole(Cpu& c, uint32_t depth, uint32_t to, uint32_t surface) {
	const uint32_t jgl = rd(c, surface + 4);
	const uint32_t h = jgl ? civ3::virtual_at(c, depth, jgl, height_slot) : 0;
	const uint32_t w = jgl ? civ3::virtual_at(c, depth, rd(c, surface + 4), width_slot) : 0;
	civ3::method_at(c, depth, civ3_sprite_copy_surface, to, {surface, 0, 0, w, h, 1, 1});
}

constexpr uint32_t sprite_size = 0x2c;
constexpr uint32_t line = 0x104;

} // namespace

namespace civ3::ui {

// The thirty-two palettes Art\Units\Palettes\ntpNN.pcx, each a new palette
// in place of the old, read as the palette of a PCX into a surface of the
// frame. Answers 0, or 7 at the first file that fails to read, whose
// palette stays.
int32_t unit_art_load_palettes(Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x328;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	int32_t result = 0;
	for (uint32_t k = 0; k < 32; ++k) {
		std::string path(text(c, globals::str_unit_palettes));
		if (k < 10) path += text(c, globals::str_zero);
		path += std::to_string(k);
		path += text(c, globals::str_pcx);
		for (uint32_t i = 0; i <= path.size(); ++i) rc::wr8(c.mem, globals::temp_str + i, i < path.size() ? path[i] : 0);
		const uint32_t slot = self + 4 + 4 * k;
		if (const uint32_t old = rd(c, slot)) {
			method_at(c, depth, civ3_palette_destruct, old);
			direct_at<crt::operator_delete>(c, depth, gaddr<void>(old));
			wr(c, slot, 0);
		}
		uint32_t palette = direct_at<crt::operator_new>(c, depth, 0x58u).addr;
		if (palette) palette = method_at(c, depth, civ3_palette_construct, palette);
		wr(c, slot, palette);
		const uint32_t file = resolve(c, depth, globals::temp_str);
		if (method_at(c, depth, civ3_pcx_read, surface, {file, rd(c, slot), 0, 0xff, 0})) {
			result = 7;
			break;
		}
	}
	method_at(c, depth, civ3_surface_destruct, surface);
	return result;
}

// Art\SmallHeads\popHeads.pcx, where its path differs from the last read:
// the heads of the four eras' citizens of the sixteen kinds (rows by
// kind, in the columns' order 1, 0, 3, 2 of each era's four) in ten moods,
// and the citizens' specialists, two each, of every CTZN record but the
// last, in four eras.
void citizen_art_load_heads(Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x2f8;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	constexpr uint32_t columns[4] = {1, 0, 3, 2};
	const uint32_t file = resolve(c, depth, rd(c, globals::citizen_heads_file));
	if (changed(c, file, self + CitizenArt::heads_path)) {
		method_at(c, depth, civ3_pcx_read, surface, {file, 0, 0, 0x100, 2});
		for (uint32_t era = 0; era < 16; era += 4) {
			for (uint32_t j = 0; j < 4; ++j) {
				const uint32_t y = (columns[j] + era) * 50 + 1;
				uint32_t to = self + CitizenArt::heads + era / 4 * sprite_size + j * 0xb0;
				for (uint32_t x = 1; x < 0x1f5; x += 50, to += 0x8f0) sprite(c, depth, to, surface, x, y, 0x31, 0x31);
			}
		}
		for (uint32_t x = 1, base = self + CitizenArt::specialists; x < 0xc9; x += 50, base += sprite_size) {
			uint32_t y = 0x321, at = base;
			for (int32_t i = 0; i < Field<int32_t>(c.mem, globals::scenario_citizen_count) - 1; ++i, y += 50, at += 0xb0) {
				sprite(c, depth, at, surface, x, y, 0x31, 0x31);
				sprite(c, depth, at + 0x2cb0, surface, x + 0xfa, y, 0x31, 0x31);
			}
		}
		method_at(c, depth, civ3_surface_release, surface);
	}
	method_at(c, depth, civ3_surface_destruct, surface);
}

// Text\labels.txt's CITIZEN_DESCRIPTIONS (five lines) and
// CITIZEN_UNHAPPY_REASONS (nine), where its path differs from the last
// read; the original reads both whether or not they open.
void citizen_art_load_texts(Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x238;
	const uint32_t reader = c.esp - 0x228;
	method_at(c, depth, civ3_text_reader_construct, reader);
	const uint32_t file = resolve(c, depth, rd(c, globals::citizen_labels_file));
	if (changed(c, file, self + CitizenArt::texts_path)) {
		method_at(c, depth + 4, civ3_text_reader_init, reader, {0x104});
		method_at(c, depth, civ3_text_reader_open, reader, {file, globals::str_citizen_descriptions});
		for (uint32_t k = 0; k < 5; ++k)
			copy_line(c, self + CitizenArt::descriptions + line * k,
			          method_at(c, depth + 8, civ3_text_reader_read_line, reader), line);
		method_at(c, depth + 4, civ3_text_reader_close, reader);
		method_at(c, depth + 4, civ3_text_reader_open, reader, {file, globals::str_citizen_unhappy_reasons});
		for (uint32_t k = 0; k < 9; ++k)
			copy_line(c, self + CitizenArt::unhappy_reasons + line * k,
			          method_at(c, depth + 4, civ3_text_reader_read_line, reader), line);
		method_at(c, depth, civ3_text_reader_close, reader);
	}
	wr(c, reader, globals::text_reader_vtable);
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

// The texts, then the heads at this function's esp, as the original's tail
// jump to them.
void citizen_art_load(Cpu& c, uint32_t self) {
	direct_at<citizen_art_load_texts>(c, 4, self);
	citizen_art_load_heads(c, self);
}

// Each civilization's leader's twelve pictures of the main screen (three
// moods of four eras, 0x72 pixels square): from Art\Advisors\foreignMYSTERY.pcx
// where its RACE record's key has no entry in Text\PediaIcons.txt, else
// from the file of the entry's second line.
void main_screen_load_leaders(Cpu& c, uint32_t) {
	constexpr uint32_t depth = 0x2e4;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const int32_t count = Field<int32_t>(c.mem, globals::scenario_civilization_count);
	for (int32_t i = 0; i < count; ++i) {
		const uint32_t pictures = globals::leader_pictures + 0x210 * static_cast<uint32_t>(i);
		const uint32_t icons = resolve(c, depth, globals::str_pedia_icons);
		const uint32_t key = rd(c, globals::scenario_civilizations) + 0x974 * static_cast<uint32_t>(i) + 0x54;
		if (call_at(c, depth, civ3_text_open, {icons, key})) {
			method_at(c, depth, civ3_pcx_read, surface, {resolve(c, depth, globals::str_foreign_mystery), 0, 0, 0x100, 1});
			uint32_t to = pictures;
			for (uint32_t k = 0; k < 12; ++k, to += sprite_size)
				method_at(c, depth, civ3_sprite_copy_surface, to, {surface, 0, 0, 0x72, 0x72, 1, 1});
		} else {
			call_at(c, depth, civ3_text_read_line);
			const uint32_t name = call_at(c, depth, civ3_text_read_line);
			method_at(c, depth, civ3_pcx_read, surface, {resolve(c, depth, name), 0, 0, 0x100, 2});
			uint32_t to = pictures;
			for (uint32_t x = 0; x < 4 * 0x73; x += 0x73)
				for (uint32_t y = 0; y < 3 * 0x73; y += 0x73, to += sprite_size)
					sprite(c, depth, to, surface, x, y, 0x72, 0x72);
		}
	}
	method_at(c, depth, civ3_surface_destruct, surface);
}

// Text\labels.txt's ADVISORS (seven lines: the tabs' names and the word
// after them) and ADVISOR_MOODS (four), where the file's path differs from
// the last read and each section opens.
void advisors_load_texts(Cpu& c, AdvisorsForm self) {
	constexpr uint32_t depth = 0x238;
	const uint32_t reader = c.esp - 0x228;
	method_at(c, depth, civ3_text_reader_construct, reader);
	const uint32_t file = resolve(c, depth, rd(c, globals::labels_file));
	if (changed(c, file, self.addr + AdvisorsForm::labels_path)) {
		method_at(c, depth + 4, civ3_text_reader_init, reader, {0x104});
		read_lines(c, depth + 4, reader, file, globals::str_advisors_section, self.tab_names().addr, 7);
		read_lines(c, depth + 4, reader, file, globals::str_advisor_moods, self.addr + AdvisorsForm::moods, 4);
		method_at(c, depth + 4, civ3_text_reader_close, reader);
	}
	wr(c, reader, globals::text_reader_vtable);
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

// The advisors' art, each file where its path differs from the last read
// and it reads: the ten backgrounds whole; with a save of minor version
// below 10, the science advisor's industrial background (the original reads
// the file by its name, not by the path it resolves); the tabs' eighteen
// sprites; the six advisors' sixteen pictures (four eras of four moods);
// the close button's three; then the texts.
void advisors_load(Cpu& c, AdvisorsForm self) {
	constexpr uint32_t depth = 0x2e8;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const auto read = [&](uint32_t file, uint32_t kept, uint32_t mode, uint32_t name) {
		if (!changed(c, file, kept)) return false;
		return method_at(c, depth, civ3_pcx_read, surface, {name, 0, 0, 0x100, mode}) == 0;
	};
	for (uint32_t k = 0; k < 10; ++k) {
		const uint32_t file = resolve(c, depth, globals::advisor_background_files + line * k);
		if (read(file, self.addr + AdvisorsForm::background_paths + line * k, 1, file))
			copy_whole(c, depth, self.addr + AdvisorsForm::backgrounds + sprite_size * k, surface);
	}
	if (Field<int32_t>(c.mem, globals::save_minor) < 10) {
		const uint32_t file = resolve(c, depth, globals::str_advisor_science_industrial);
		if (read(file, self.addr + AdvisorsForm::industrial_path, 1, globals::str_advisor_science_industrial))
			copy_whole(c, depth, self.addr + AdvisorsForm::industrial_background, surface);
	}
	const uint32_t tabs = resolve(c, depth, globals::str_advisor_tab);
	if (read(tabs, self.addr + AdvisorsForm::tabs_path, 2, tabs)) {
		uint32_t to = self.addr + AdvisorsForm::tabs;
		for (uint32_t y = 0; y < 0x150; y += 0x38)
			for (uint32_t x = 0; x < 0xa8; x += 0x38, to += sprite_size) sprite(c, depth, to, surface, x, y, 0x38, 0x38);
	}
	for (uint32_t k = 0; k < 6; ++k) {
		const uint32_t file = resolve(c, depth, globals::advisor_picture_files + line * k);
		if (!read(file, self.addr + AdvisorsForm::picture_paths + line * k, 2, file)) continue;
		uint32_t to = self.addr + AdvisorsForm::pictures + 0x2c0 * k;
		for (uint32_t y = 0x29; y < 0x29 + 4 * 0x96; y += 0x96)
			for (uint32_t x = 1; x < 1 + 4 * 0x96; x += 0x96, to += sprite_size) sprite(c, depth, to, surface, x, y, 0x95, 0x6d);
	}
	const uint32_t exit = resolve(c, depth, globals::str_advisor_exit);
	if (read(exit, self.addr + AdvisorsForm::close_path, 2, exit)) {
		uint32_t to = self.addr + AdvisorsForm::close_sprites;
		for (uint32_t x = 1; x < 0x4f; x += 0x1a, to += sprite_size) sprite(c, depth, to, surface, x, 1, 0x1a, 0x1e);
	}
	direct_at<advisors_load_texts>(c, depth, self);
	method_at(c, depth, civ3_surface_destruct, surface);
}

// The art, then each screen's own (its slot 0x188).
void advisors_load_all(Cpu& c, AdvisorsForm self) {
	direct_at<advisors_load>(c, 8, self);
	for (uint32_t k = 0; k < 8; ++k)
		if (const uint32_t screen = self.screens()[k]) virtual_at(c, 8, screen, AdvisorsForm::load_art);
}

// The form's art, then its three tables made anew: a record of 12 bytes,
// its first -1, per GOOD record (two) and per TECH record (one), each the
// old one freed first. A table of a count of 0 is freed and its pointer
// kept, as the original does; then the form's reset.
void diplomacy_form_load_tables(Cpu& c, uint32_t self) {
	method_at(c, 4, civ3_diplomacy_form_load_art, self);
	const auto table = [&](uint32_t at, uint32_t count_global) {
		if (const uint32_t old = rd(c, self + at)) direct_at<crt::operator_delete>(c, 4, gaddr<void>(old));
		if (const int32_t n = Field<int32_t>(c.mem, count_global))
			wr(c, self + at, direct_at<crt::operator_new>(c, 4, static_cast<uint32_t>(n) * 12).addr);
		for (int32_t i = 0; i < Field<int32_t>(c.mem, count_global); ++i)
			wr(c, rd(c, self + at) + 12 * static_cast<uint32_t>(i), 0xffffffffu);
	};
	table(0x13b4, globals::scenario_good_count);
	table(0x13b8, globals::scenario_good_count);
	table(0x13c0, globals::scenario_tech_count);
	// At this function's esp, as the original's tail jump.
	call_method(c, civ3_diplomacy_form_reset, self);
}

} // namespace civ3::ui

CIV3_ADAPTER(unit_art_load_palettes, civ3::ui::unit_art_load_palettes);
CIV3_ADAPTER(citizen_art_load_heads, civ3::ui::citizen_art_load_heads);

// A citizen's head among the art's sprites: by era, kind, mood, the
// fourth argument [what: not known; the citizen's unknown_12c] and culture
// group (0 out of 0 to 4). The default citizen's head is of its mood and
// culture group; another kind's of the kind, four rows on, of no culture
// group's.
CIV3_THISCALL(citizen_head_sprite, 5) {
	const uint32_t era = A(0), kind = A(1), mood = A(2), unknown = A(3);
	const auto culture = static_cast<int32_t>(A(4));
	uint32_t group = culture >= 0 && culture < 5 ? static_cast<uint32_t>(culture) : 0;
	uint32_t row = mood;
	if (static_cast<int32_t>(kind) != civ3::the_scenario(c).default_citizen()) {
		row = kind + 4;
		group = 0;
	}
	return c.ecx + civ3::CitizenArt::heads + uint32_t{sizeof(civ3::SpriteLayout)} * (era + 4 * (row + 13 * (5 * unknown + group)));
}
CIV3_ADAPTER(citizen_art_load_texts, civ3::ui::citizen_art_load_texts);
CIV3_ADAPTER(citizen_art_load, civ3::ui::citizen_art_load);
CIV3_ADAPTER(main_screen_load_leaders, civ3::ui::main_screen_load_leaders);
CIV3_ADAPTER(advisors_load_texts, civ3::ui::advisors_load_texts);
CIV3_ADAPTER(advisors_load, civ3::ui::advisors_load);
CIV3_ADAPTER(advisors_load_all, civ3::ui::advisors_load_all);
CIV3_ADAPTER(diplomacy_form_load_tables, civ3::ui::diplomacy_form_load_tables);
