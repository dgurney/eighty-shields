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

#include "civ3/image_strings.h"
#include "civ3/ui/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/source_literals.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(advisor_background_files, char[10][260], {
	"art\\Advisors\\domestic.pcx",
	"art\\Advisors\\trade.pcx",
	"art\\Advisors\\military.pcx",
	"art\\Advisors\\foreign.pcx",
	"art\\Advisors\\culture.pcx",
	"art\\Advisors\\science_ancient.pcx",
	"art\\Advisors\\science_middle.pcx",
	"art\\Advisors\\science_industrial_new.pcx",
	"art\\Advisors\\science_modern.pcx",
	"art\\Advisors\\dialogbox.pcx"
});
CIV3_LITERAL(advisor_picture_files, char[6][260], {
	"art\\SmallHeads\\popupDomestic.pcx",
	"art\\SmallHeads\\popupTrade.pcx",
	"art\\SmallHeads\\popupMilitary.pcx",
	"art\\SmallHeads\\popupForeign.pcx",
	"art\\SmallHeads\\popupCulture.pcx",
	"art\\SmallHeads\\popupScience.pcx"
});
CIV3_STRING(str_advisor_exit, "art\\Advisors\\advisor_EXIT.pcx");
CIV3_STRING(str_advisor_moods, "ADVISOR_MOODS");
CIV3_STRING(str_advisor_science_industrial, "art\\Advisors\\science_industrial.pcx");
CIV3_STRING(str_advisor_tab, "art\\smallheads\\advisor_tab.pcx");
CIV3_STRING(str_advisors_section, "ADVISORS");
CIV3_STRING(str_citizen_descriptions, "CITIZEN_DESCRIPTIONS");
CIV3_STRING(str_citizen_unhappy_reasons, "CITIZEN_UNHAPPY_REASONS");
CIV3_STRING(str_foreign_mystery, "art\\Advisors\\foreignMYSTERY.pcx");
CIV3_STRING(str_unit_palettes, "Art\\Units\\Palettes\\ntp");

} // namespace source_literals
} // namespace

#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/save.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/scenario_art.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/unit_art.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/art_loader.h"
#include "civ3/ui/main_screen.h"

#include <string>

namespace {

using namespace civ3;

gaddr<char> resolve(rc::Cpu& c, uint32_t depth, gaddr<const char> name) {
	return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), name, true);
}

bool changed(rc::Cpu& c, gaddr<char> path, Text<0x104> kept) {
	if (crt::same_ignoring_case(c, path, kept.ptr())) return false;
	civ3::bytes_of(kept).strcpy(Bytes(c, path));
	return true;
}

template <size_t N>
void read_lines(rc::Cpu& c, uint32_t depth, TextReader reader, gaddr<char> file, gaddr<const char> section,
                Array<Text<0x104>, N> output) {
	if (direct_at<engine::text_reader_open>(c, depth, reader, file.as<const char>(), section)) return;
	// The original pushes lstrcpynA's count before reading the line.
	for (uint32_t k = 0; k < N; ++k)
		ui::copy_art_line(c, output[k], direct_at<engine::text_reader_read_line>(c, depth + 4, reader));
}

void cut(rc::Cpu& c, uint32_t depth, Sprite to, Surface surface, int32_t x, int32_t y, int32_t w, int32_t h) {
	direct_at<engine::sprite_from_surface>(c, depth, to, surface, x, y, w, h, 1, 1);
}

void copy_whole(rc::Cpu& c, uint32_t depth, Sprite to, Surface surface) {
	const JglSurface jgl(c, surface.jgl_surface());
	const int32_t h = jgl ? static_cast<int32_t>(jgl.height_at(c, depth)) : 0;
	const int32_t w = jgl ? static_cast<int32_t>(JglSurface(c, surface.jgl_surface()).width_at(c, depth)) : 0;
	direct_at<engine::sprite_copy_surface>(c, depth, to, surface, 0, 0, w, h, 1, 1);
}

} // namespace

namespace civ3::ui {

// The thirty-two palettes Art\Units\Palettes\ntpNN.pcx, each a new palette
// in place of the old, read as the palette of a PCX into a surface of the
// frame. Answers 0, or 7 at the first file that fails to read, whose
// palette stays.
int32_t unit_art_load_palettes(rc::Cpu& c, UnitArt self) {
	constexpr uint32_t depth = 0x328;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	direct_at<engine::surface_construct>(c, depth, surface);
	int32_t result = 0;
	for (uint32_t k = 0; k < self.palettes().count; ++k) {
		std::string path(::source_literals::str_unit_palettes.get());
		if (k < 10) path += ::civ3::source_literals::str_zero.get();
		path += std::to_string(k);
		path += ::civ3::source_literals::str_pcx.get();
		const Bytes name = civ3::bytes_of(temp_str(c));
		name.strcpy(path.c_str());
		const Ptr<Palette> slot = self.palettes()[k];
		if (const Palette old = *slot; old) {
			direct_at<engine::palette_destruct>(c, depth, old);
			direct_at<crt::operator_delete>(c, depth, old.ptr());
			slot.set(nullptr);
		}
		Palette palette = Palette(c, direct_at<crt::operator_new>(c, depth, Palette::size).as<Palette>());
		if (palette) palette = direct_at<engine::palette_construct>(c, depth, palette);
		slot.set(palette);
		const gaddr<char> file = resolve(c, depth, name.ptr<const char>());
		if (direct_at<engine::pcx_read>(c, depth, surface, file, *slot, 0, 0xff, 0)) {
			result = 7;
			break;
		}
	}
	direct_at<engine::surface_destruct>(c, depth, surface);
	return result;
}

// Art\SmallHeads\popHeads.pcx, where its path differs from the last read:
// the heads of the citizens of four kinds in each of four eras (an era's
// four rows hold its kinds 1, 0, 3 and 2) in ten moods across, and the
// citizens' specialists, two each, of every CTZN record but the last, in
// four eras.
void citizen_art_load_heads(rc::Cpu& c, CitizenArt self) {
	constexpr uint32_t depth = 0x2f8;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	direct_at<engine::surface_construct>(c, depth, surface);
	constexpr int32_t rows[4] = {1, 0, 3, 2};
	const gaddr<char> file = resolve(c, depth, ::civ3::image_strings::citizen_heads_file(c).get());
	if (changed(c, file, self.heads_file())) {
		direct_at<engine::pcx_read>(c, depth, surface, file, civ3::Palette::none(c), 0, 0x100, 2);
		const Array<Sprite, CitizenArt::sprite_count> sprites = self.sprites();
		for (uint32_t era = 0; era < 4; ++era) {
			for (uint32_t kind = 0; kind < 4; ++kind) {
				const int32_t y = (rows[kind] + 4 * static_cast<int32_t>(era)) * 50 + 1;
				uint32_t to = era + 4 * kind;
				for (int32_t x = 1; x < 0x1f5; x += 50, to += 4 * 13)
					cut(c, depth, sprites[to], surface, x, y, 0x31, 0x31);
			}
		}
		for (uint32_t era = 0; era < 4; ++era) {
			const int32_t x = 1 + 50 * static_cast<int32_t>(era);
			int32_t y = 0x321;
			uint32_t to = 5 * 4 + era;
			for (int32_t i = 0; i < the_scenario(c).citizen_count() - 1; ++i, y += 50, to += 4) {
				cut(c, depth, sprites[to], surface, x, y, 0x31, 0x31);
				cut(c, depth, sprites[to + 4 * 13 * 5], surface, x + 0xfa, y, 0x31, 0x31);
			}
		}
		direct_at<engine::surface_release>(c, depth, surface);
	}
	direct_at<engine::surface_destruct>(c, depth, surface);
}

// Text\labels.txt's CITIZEN_DESCRIPTIONS (five lines) and
// CITIZEN_UNHAPPY_REASONS (nine), where its path differs from the last
// read; the original reads both whether or not they open.
void citizen_art_load_texts(rc::Cpu& c, CitizenArt self) {
	constexpr uint32_t depth = 0x238;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	direct_at<engine::text_reader_construct>(c, depth, reader);
	const gaddr<char> file = resolve(c, depth, ::civ3::image_strings::citizen_labels_file(c).get());
	if (changed(c, file, self.texts_file())) {
		direct_at<engine::text_reader_init>(c, depth + 4, reader, 0x104);
		direct_at<engine::text_reader_open>(c, depth, reader, file.as<const char>(),
			::source_literals::str_citizen_descriptions.ptr());
		for (uint32_t k = 0; k < self.description_templates().count; ++k)
			copy_art_line(c, self.description_templates()[k], direct_at<engine::text_reader_read_line>(c, depth + 8, reader));
		direct_at<engine::text_reader_close>(c, depth + 4, reader);
		direct_at<engine::text_reader_open>(c, depth + 4, reader, file.as<const char>(),
			::source_literals::str_citizen_unhappy_reasons.ptr());
		for (uint32_t k = 0; k < self.unhappiness_reasons().count; ++k)
			copy_art_line(c, self.unhappiness_reasons()[k], direct_at<engine::text_reader_read_line>(c, depth + 4, reader));
		direct_at<engine::text_reader_close>(c, depth, reader);
	}
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	direct_at<engine::text_reader_base_destruct>(c, depth, reader);
}

// The texts, then the heads at this function's esp, as the original's tail
// jump to them.
void citizen_art_load(rc::Cpu& c, CitizenArt self) {
	direct_at<citizen_art_load_texts>(c, 4, self);
	citizen_art_load_heads(c, self);
}

// Each civilization's leader's twelve pictures of the main screen (three
// moods of four eras, 0x72 pixels square): from Art\Advisors\foreignMYSTERY.pcx
// where its RACE record's key has no entry in Text\PediaIcons.txt, else
// from the file of the entry's second line.
void main_screen_load_leaders(rc::Cpu& c, MainScreen) {
	constexpr uint32_t depth = 0x2e4;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	direct_at<engine::surface_construct>(c, depth, surface);
	const Scenario scenario = the_scenario(c);
	const int32_t count = scenario.civilization_count();
	const Array<Sprite, 384> pictures = art_assets::leader_pictures(c);
	for (int32_t i = 0; i < count; ++i) {
		uint32_t to = 12 * static_cast<uint32_t>(i);
		const gaddr<char> icons = resolve(c, depth, ::civ3::source_literals::str_pedia_icons.ptr());
		const gaddr<const char> key = scenario.civilizations()[static_cast<uint32_t>(i)].civilopedia().ptr();
		if (direct_at<engine::text_open>(c, depth, icons.as<const char>(), key)) {
			const gaddr<char> mystery = resolve(c, depth, ::source_literals::str_foreign_mystery.ptr());
			direct_at<engine::pcx_read>(c, depth, surface, mystery, civ3::Palette::none(c), 0, 0x100, 1);
			for (uint32_t k = 0; k < 12; ++k)
				direct_at<engine::sprite_copy_surface>(c, depth, pictures[to++], surface, 0, 0, 0x72, 0x72, 1, 1);
		} else {
			direct_at<engine::text_read_line>(c, depth);
			const gaddr<char> name = direct_at<engine::text_read_line>(c, depth);
			const gaddr<char> sheet = resolve(c, depth, name.as<const char>());
			direct_at<engine::pcx_read>(c, depth, surface, sheet, civ3::Palette::none(c), 0, 0x100, 2);
			for (int32_t x = 0; x < 4 * 0x73; x += 0x73)
				for (int32_t y = 0; y < 3 * 0x73; y += 0x73)
					cut(c, depth, pictures[to++], surface, x, y, 0x72, 0x72);
		}
	}
	direct_at<engine::surface_destruct>(c, depth, surface);
}

// Text\labels.txt's ADVISORS (seven lines: the tabs' names and the word
// after them) and ADVISOR_MOODS (four), where the file's path differs from
// the last read and each section opens.
void advisors_load_texts(rc::Cpu& c, AdvisorsForm self) {
	constexpr uint32_t depth = 0x238;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	direct_at<engine::text_reader_construct>(c, depth, reader);
	const gaddr<char> file = resolve(c, depth, ::civ3::image_strings::labels_file(c).get());
	if (changed(c, file, self.loaded_labels())) {
		direct_at<engine::text_reader_init>(c, depth + 4, reader, 0x104);
		read_lines(c, depth + 4, reader, file, ::source_literals::str_advisors_section.ptr(), self.tab_names());
		read_lines(c, depth + 4, reader, file, ::source_literals::str_advisor_moods.ptr(), self.mood_names());
		direct_at<engine::text_reader_close>(c, depth + 4, reader);
	}
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	direct_at<engine::text_reader_base_destruct>(c, depth, reader);
}

// The advisors' art, each file where its path differs from the last read
// and it reads: the ten backgrounds whole; with a save of minor version
// below 10, the science advisor's industrial background (the original reads
// the file by its name, not by the path it resolves); the tabs' eighteen
// sprites; the six advisors' sixteen pictures (four eras of four moods);
// the close button's three; then the texts.
void advisors_load(rc::Cpu& c, AdvisorsForm self) {
	constexpr uint32_t depth = 0x2e8;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	direct_at<engine::surface_construct>(c, depth, surface);
	const auto read = [&](gaddr<char> file, Text<0x104> kept, uint32_t mode, gaddr<const char> name) {
		if (!changed(c, file, kept)) return false;
		return direct_at<engine::pcx_read>(c, depth, surface, name, civ3::Palette::none(c), 0, 0x100, mode) == 0;
	};
	const Array<Text<0x104>, 10> backgrounds =
		Bytes(c, ::source_literals::advisor_background_files.ptr()).at<char[10][0x104]>(0);
	for (uint32_t k = 0; k < backgrounds.count; ++k) {
		const gaddr<char> file = resolve(c, depth, backgrounds[k].ptr().as<const char>());
		if (read(file, self.loaded_backgrounds()[k], 1, file.as<const char>()))
			copy_whole(c, depth, self.background_sprites()[k], surface);
	}
	if (save_minor(c) < 10) {
		const gaddr<const char> name = ::source_literals::str_advisor_science_industrial.ptr();
		const gaddr<char> file = resolve(c, depth, name);
		if (read(file, self.loaded_backgrounds()[7], 1, name))
			copy_whole(c, depth, self.background_sprites()[7], surface);
	}
	const gaddr<char> tabs = resolve(c, depth, ::source_literals::str_advisor_tab.ptr());
	if (read(tabs, self.loaded_tabs(), 2, tabs.as<const char>())) {
		for (uint32_t row = 0; row < 6; ++row)
			for (uint32_t column = 0; column < 3; ++column)
				cut(c, depth, self.tab_sprites()[row][column], surface, 0x38 * static_cast<int32_t>(column),
					0x38 * static_cast<int32_t>(row), 0x38, 0x38);
	}
	const Array<Text<0x104>, 6> pictures =
		Bytes(c, ::source_literals::advisor_picture_files.ptr()).at<char[6][0x104]>(0);
	for (uint32_t k = 0; k < pictures.count; ++k) {
		const gaddr<char> file = resolve(c, depth, pictures[k].ptr().as<const char>());
		if (!read(file, self.loaded_pictures()[k], 2, file.as<const char>())) continue;
		uint32_t to = 16 * k;
		for (int32_t y = 0x29; y < 0x29 + 4 * 0x96; y += 0x96)
			for (int32_t x = 1; x < 1 + 4 * 0x96; x += 0x96)
				cut(c, depth, self.advisor_pictures()[to++], surface, x, y, 0x95, 0x6d);
	}
	const gaddr<char> exit = resolve(c, depth, ::source_literals::str_advisor_exit.ptr());
	if (read(exit, self.loaded_close(), 2, exit.as<const char>())) {
		for (uint32_t k = 0; k < self.close_pictures().count; ++k)
			cut(c, depth, self.close_pictures()[k], surface, 1 + 0x1a * static_cast<int32_t>(k), 1, 0x1a, 0x1e);
	}
	direct_at<advisors_load_texts>(c, depth, self);
	direct_at<engine::surface_destruct>(c, depth, surface);
}

// The art, then each screen's own (its slot 0x188).
void advisors_load_all(rc::Cpu& c, AdvisorsForm self) {
	direct_at<advisors_load>(c, 8, self);
	for (uint32_t k = 0; k < 8; ++k)
		if (const Advisor screen = self.screens()[k]->as<Advisor>()) screen.load_art_at(c, 8);
}

// The form's art, then its three tables made anew: a record of 12 bytes,
// its first -1, per GOOD record (two) and per TECH record (one), each the
// old one freed first. A table of a count of 0 is freed and its pointer
// kept, as the original does; then the form's reset.
void diplomacy_form_load_tables(rc::Cpu& c, DiplomacyForm self) {
	direct_at<diplomacy_form_load_art>(c, 4, self);
	const Scenario scenario = the_scenario(c);
	const auto table = [&](Ptr<TradableItem> items, Field<int32_t> count) {
		if (items) direct_at<crt::operator_delete>(c, 4, gaddr<void>(items.get()));
		if (const int32_t n = count)
			items.set(direct_at<crt::operator_new>(c, 4, static_cast<uint32_t>(n) * sizeof(TradableItemLayout)).as<TradableItem>());
		for (int32_t i = 0; i < count; ++i)
			items[static_cast<uint32_t>(i)].label() = TradableItem::generated_name(c);
	};
	table(self.items()[DiplomacyForm::strategic_resources], scenario.resource_count());
	table(self.items()[DiplomacyForm::luxuries], scenario.resource_count());
	table(self.items()[DiplomacyForm::technologies], scenario.tech_count());
	// The original tail-jumps into the reset.
	direct<diplomacy_form_reset>(c, self);
}

Sprite citizen_head_sprite(rc::Cpu& c, CitizenArt self, uint32_t era, uint32_t kind, uint32_t mood,
                           uint32_t variant, int32_t culture) {
	uint32_t group = culture >= 0 && culture < 5 ? static_cast<uint32_t>(culture) : 0;
	uint32_t row = mood;
	if (static_cast<int32_t>(kind) != the_scenario(c).default_citizen()) {
		row = kind + 4;
		group = 0;
	}
	return self.sprites()[era + 4 * (row + 13 * (5 * variant + group))];
}

} // namespace civ3::ui

CIV3_ADAPTER(unit_art_load_palettes, civ3::ui::unit_art_load_palettes);
CIV3_ADAPTER(citizen_art_load_heads, civ3::ui::citizen_art_load_heads);

CIV3_ADAPTER(citizen_head_sprite, civ3::ui::citizen_head_sprite);
CIV3_ADAPTER(citizen_art_load_texts, civ3::ui::citizen_art_load_texts);
CIV3_ADAPTER(citizen_art_load, civ3::ui::citizen_art_load);
CIV3_ADAPTER(main_screen_load_leaders, civ3::ui::main_screen_load_leaders);
CIV3_ADAPTER(advisors_load_texts, civ3::ui::advisors_load_texts);
CIV3_ADAPTER(advisors_load, civ3::ui::advisors_load);
CIV3_ADAPTER(advisors_load_all, civ3::ui::advisors_load_all);
CIV3_ADAPTER(diplomacy_form_load_tables, civ3::ui::diplomacy_form_load_tables);
