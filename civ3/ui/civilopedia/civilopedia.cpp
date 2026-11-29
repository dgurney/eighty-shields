#include "civ3/ui/front_end.h"
#include "civ3/engine/state.h"
#include "civ3/ui/image_strings.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
// The Civilopedia (civ3/include/civ3/ui/civilopedia.h).

#include "civ3/ui/ui_styles.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/building.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(civilopedia_bars, char[17][64], {
	"art\\Civilopedia\\bar-red.pcx",
	"art\\Civilopedia\\bar-orange.pcx",
	"art\\Civilopedia\\bar-orange.pcx",
	"art\\Civilopedia\\bar-orange.pcx",
	"art\\Civilopedia\\bar-purple.pcx",
	"art\\Civilopedia\\bar-yello.pcx",
	"art\\Civilopedia\\bar-grey.pcx",
	"art\\Civilopedia\\bar-green.pcx",
	"art\\Civilopedia\\bar-green.pcx",
	"art\\Civilopedia\\bar-blue.pcx",
	"art\\Civilopedia\\bar-yello.pcx",
	"art\\Civilopedia\\bar-yello.pcx",
	"art\\Civilopedia\\bar-red.pcx",
	"art\\Civilopedia\\bar-red.pcx",
	"art\\Civilopedia\\bar-orange.pcx",
	"art\\Civilopedia\\bar-red.pcx",
	"art\\Civilopedia\\bar-red.pcx"
});
CIV3_STRING(str_civilopedia_advances, "art\\civilopedia\\advances.pcx");
CIV3_STRING(str_civilopedia_arrows, "art\\civilopedia\\civilo_Up_Next_Back_ARROWS.pcx");
CIV3_STRING(str_civilopedia_fwdback_arrows, "art\\civilopedia\\fwdbackarrows.pcx");
CIV3_STRING(str_game_concepts_keys, "GAME_CONCEPTS_KEYS");
CIV3_STRING(str_the, "THE ");

} // namespace source_literals
} // namespace

#include "civ3/ui/civilopedia.h"
#include "civ3/ui/text_spill.h"
#include "civ3/raw.h"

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
#include "civ3/ui/art_assets.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/controls.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(civilopedia_backgrounds, civilopedia_backgrounds, gaddr<const char>[8], {
	str_civilopedia_backgrounds_0.ptr(),
	str_civilopedia_backgrounds_1.ptr(),
	str_civilopedia_backgrounds_2.ptr(),
	str_civilopedia_backgrounds_3.ptr(),
	str_civilopedia_backgrounds_4.ptr(),
	str_civilopedia_backgrounds_5.ptr(),
	str_civilopedia_backgrounds_6.ptr(),
	str_civilopedia_backgrounds_7.ptr()
});
CIV3_GLOBAL_INIT(civilopedia_cover_pictures, civilopedia_cover_pictures, gaddr<const char>[8], {
	str_civilopedia_cover_pictures_0.ptr(),
	str_civilopedia_cover_pictures_1.ptr(),
	str_civilopedia_cover_pictures_2.ptr(),
	str_civilopedia_cover_pictures_3.ptr(),
	str_civilopedia_cover_pictures_4.ptr(),
	str_civilopedia_cover_pictures_5.ptr(),
	str_civilopedia_cover_pictures_6.ptr(),
	str_civilopedia_cover_pictures_7.ptr()
});

} // namespace
} // namespace civ3::image_strings

namespace civ3::ui {

namespace {

// A key kept while civilopedia_read reads the concepts (0x004c9930).
struct ConceptKeyLayout {
	uint32_t unused_0;
	gaddr<struct ConceptKey> next;
	uint32_t unused_8;
	gaddr<const char> key;
};
// Original ConceptKeyLayout.next = 4.
// Original ConceptKeyLayout.key = 0xc.
// Original ConceptKeyLayout size = 0x10.
struct ConceptKey : View<ConceptKey, ConceptKeyLayout> {
	using View::View;
	CIV3_FIELDS(next, key)
};

} // namespace

namespace {

// The bytes of two texts compared as strcmp does them, unsigned: -1, 0 or 1.
int32_t compare_text(gaddr<const char> a, gaddr<const char> b) {
	for (const char *p = chars(a), *q = chars(b);; ++p, ++q) {
		const uint8_t x = static_cast<uint8_t>(*p), y = static_cast<uint8_t>(*q);
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

// An entry's name for its order: copied with the German letters spelt out
// (ß, ä, ö, ü as ss, ae, oe, ue), raised, and without a leading "THE ".
void sorting_name(gaddr<char> to, gaddr<char> from) {
	char* at = chars(to);
	for (const char* s = chars(from); *s; ++s) {
		const uint8_t ch = static_cast<uint8_t>(*s);
		const char* spelt = ch == 0xdf ? "ss" : ch == 0xe4 ? "ae" : ch == 0xf6 ? "oe" : ch == 0xfc ? "ue" : nullptr;
		if (spelt) {
			at[0] = spelt[0];
			at[1] = spelt[1];
			at += 2;
		} else {
			*at++ = *s;
		}
	}
	*at = 0;
}

void drop_article(gaddr<char> name) {
	crt::upper_case(name);
	char* const s = chars(name);
	const size_t n = std::strlen(::source_literals::str_the.get());
	if (std::strncmp(::source_literals::str_the.get(), s, n) == 0) cstr::copy(s, s + n);
}

} // namespace

// Its entries and the kinds' tables of links freed: the tables of the first
// sixteen kinds alone, at the entries' indexes.
void civilopedia_clear(Civilopedia self) {
	if (self.entries()) {
		for (int32_t k = 0; k < self.count(); ++k) {
			if (k < 0x10 && self.links()[k]) {
				crt::operator_delete(gaddr<void>(self.links()[k].get()));
				self.links()[k] = nullptr;
			}
			if (const CivilopediaEntry entry = CivilopediaEntry(self.entries()[k].get())) {
				entry.delete_entry(1);
				self.entries()[k] = nullptr;
			}
		}
		crt::operator_delete(gaddr<void>(self.entries().get()));
		self.entries() = nullptr;
	}
	self.count() = 0;
}

// The qsort order of the entries (civilopedia_read's): by their names as
// sorting_name makes them, then by their keys raised. The two texts are
// made where the original's frame has them, 0x48 bytes each.
void civilopedia_entry_copy_text(CivilopediaEntry e, FixedString<0x40>& field, std::string_view text) {
	TextSpill spill(text);
	FixedString<0x40>* const texts[] = {&e.name(), &e.key(), &e.small_picture(), &e.large_picture()};
	uint32_t k = 0;
	while (texts[k] != &field) ++k;
	for (; k < std::size(texts); ++k) spill.into(*texts[k]);
	spill.into(e.shown_more());
	// pad0 (0x105, 3 bytes): nothing reads it.
	spill.skip(sizeof(CivilopediaEntry::Layout::pad0));
	spill.into(e.place()).into(e.kind()).into(e.record());
	spill.end("CivilopediaEntry::record");
}

int32_t civilopedia_compare(gaddr<const void> a, gaddr<const void> b) {

	civ3::FixedString<0x48> second{};
	civ3::FixedString<0x48> first{};
	const CivilopediaEntry x = *deref(a.as<gaddr<CivilopediaEntry>>());
	const CivilopediaEntry y = *deref(b.as<gaddr<CivilopediaEntry>>());
	sorting_name(first.ptr(), x.name().ptr());
	sorting_name(second.ptr(), y.name().ptr());
	drop_article(first.ptr());
	drop_article(second.ptr());
	if (const int32_t by_name = compare_text(first.ptr(), second.ptr())) return by_name;
	first.assign(x.key().view());
	second.assign(y.key().view());
	crt::upper_case(second.ptr());
	crt::upper_case(first.ptr());
	return compare_text(first.ptr(), second.ptr());
}

// The index of the entry of `key`, or -1.
int32_t civilopedia_find_key(Civilopedia self, gaddr<const char> key) {
	for (int32_t k = 0; k < self.count(); ++k)
		if (compare_text(key, self.entry(k).key().ptr()) == 0) return k;
	return -1;
}

int32_t civilopedia_link(Civilopedia self, int32_t index, int32_t kind) {
	return self.link(kind, index);
}

int32_t civilopedia_link_record(Civilopedia self, int32_t link) {
	if (link < 0 || link > self.count()) return -1;
	return self.entry(link).record();
}

int32_t civilopedia_link_kind(Civilopedia self, int32_t link) {
	if (link < 0 || link > self.count()) return -1;
	return self.entry(link).kind();
}

int32_t civilopedia_find(Civilopedia self, gaddr<const char> name, int32_t kind) {
	for (int32_t i = 0; i < self.count(); ++i) {
		const CivilopediaEntry e = self.entry(i);
		if (e.kind() == kind && cstr::view(chars(name)) == e.name().view()) return i;
	}
	return -1;
}

void civilopedia_open(Civilopedia self, gaddr<const char> key, uint8_t remember) {
	int32_t found = -1;
	for (int32_t i = 0; i < self.count(); ++i)
		if (cstr::view(chars(key)) == self.entry(i).key().view()) {
			found = i;
			break;
		}
	civilopedia_show_entry(self, found, remember);
}

void civilopedia_show_entry(Civilopedia self, int32_t index, uint8_t remember) {
	const auto shown = [&] { return civ3::engine::window_shown(self.as<civ3::Window>()) != 0; };
	if (shown() && self.current() != -1) self.entry(self.current()).leave_page();
	bool paged = false;
	int32_t page = 0;
	if (index >= 0 && index <= self.count()) {
		self.current() = index;
		self.entry(index).shown_more() = 0;
		const CivilopediaEntry e = self.entry(self.current());
		if (const CivilopediaSection head = e.as<CivilopediaSection>(); e.is_section() && head.paged()) {
			paged = true;
			page = head.page();
		}
	} else {
		self.current() = -1;
	}
	if (!shown()) {
		const CivilopediaStep step = CivilopediaStep(crt::operator_new(sizeof(civ3::storage_t<CivilopediaStep>)).as<CivilopediaStep>());
		self.step().set(step);
		step.next() = 0;
		step.previous() = 0;
		step.entry() = self.current();
		step.page() = paged ? page : 0;
		civilopedia_show(self);
		return;
	}
	if (remember) {
		for (CivilopediaStep at = *self.step(); const CivilopediaStep next = *at.next();) {
			at.next() = next.next().get();
			crt::operator_delete(next.ptr());
			at = *self.step();
		}
		if (self.current() != self.step()->entry()) {
			const CivilopediaStep added = CivilopediaStep(crt::operator_new(sizeof(civ3::storage_t<CivilopediaStep>)).as<CivilopediaStep>());
			self.step()->next() = added;
			added.previous() = self.step().get();
			self.step().set(added);
			self.step()->next() = 0;
			self.step()->entry() = self.current();
		}
		self.step()->page() = paged ? page : 0;
	}
	if (self.page_sound()) {
		civ3::game::play_sound_effect(0x1a);
	} else {
		self.page_sound() = 1;
	}
	self.refresh_page();
}

void civilopedia_show(Civilopedia self) {
	// The pictures' surface, where the original's frame has it; the calls
	// go below it.
	Surface::Layout storage{};
	const Surface surface = local_view<Surface>(storage);
	civ3::engine::surface_construct(surface);
	self.hover_letter() = -1;
	self.hover() = -1;
	self.page_sound() = 1;
	// Its fonts: of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's styles 1, 2
	// and 4.
	constexpr uint32_t fonts[][2] = {{0x18, 0}, {0x12, 0}, {0xe, 0}, {0xc, 0}, {0xc, 1}, {0xc, 2}, {0xc, 4}};
	for (uint32_t k = 0; k < std::size(fonts); ++k)
		self.fonts()[k] = civ3::ui::font_get(fonts[k][0], fonts[k][1]);
	// Blue, the same in both of jgl's formats, which the original asks
	// IsRGB565 (slot 0xb4) about first.
	civ3::engine::surface_set_style1(self.form().surface(), 0x8000001f, ~0u, 2, 2);
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path =
		    paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
		civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1);
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::engine::sprite_copy_surface(sprite, surface, x, y, w, h, 1, 1);
	};
	// The whole picture, its height asked first (none without its jgl
	// surface).
	const auto whole = [&](Sprite sprite) {
		const auto jgl = [&] { return surface.jgl_surface().get(); };
		const int32_t h = jgl() ? static_cast<int32_t>(engine::WindowSurface(jgl().as<engine::WindowSurface>()).height()) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(engine::WindowSurface(jgl().as<engine::WindowSurface>()).width()) : 0;
		cut(sprite, 0, 0, w, h);
	};
	// The pages' cover-ups, the game's own, and the backgrounds of its
	// eight looks [guess: A to G by the kind shown].
	for (uint32_t k = 0; k < 8; ++k) {
		read(image_strings::civilopedia_cover_pictures()[k].get());
		whole(civilopedia_covers()[k]);
	}
	for (uint32_t k = 0; k < 8; ++k) {
		read(image_strings::civilopedia_backgrounds()[k].get());
		cut(self.backgrounds()[k], 0xac, 0xb, 0x2a5, 0x2de);
	}
	civ3::engine::window_create(self.form(), (civ3::the_scenario().screen_width() - 0x400) / 2 + 0xac, (civ3::the_scenario().screen_height() - 0x300) / 2 + 0xb, 0x2a5, 0x2de, nullptr, 0, civ3::Window(0), civ3::Window(0), civ3::engine::WindowFrameMetrics(0));
	// The bars of the 17 sections, each its colour's picture.
	for (uint32_t k = 0; k < 17; ++k) {
		read(elements(::source_literals::civilopedia_bars.ptr())[k].ptr());
		whole(self.bars()[k]);
	}
	// The arrows forward and back, three each (normal, lit and pressed
	// [guess]).
	read(::source_literals::str_civilopedia_fwdback_arrows.ptr());
	for (int32_t x = 0x35, k = 0; x < 0x95; x += 0x20, ++k) {
		cut(self.backward_arrows()[k], x - 0x10, 1, 0x10, 0x18);
		cut(self.forward_arrows()[k], x, 1, 0x10, 0x18);
	}
	read(::civ3::source_literals::str_civilopedia_description_box.ptr());
	for (int32_t x = 1, k = 0; x < 0x136; x += 0x67, ++k) cut(self.more_pictures()[k], x, 1, 0x66, 0x11);
	// The advances' eight boxes, two in a row.
	read(::source_literals::str_civilopedia_advances.ptr());
	for (int32_t k = 0; k < 8; ++k) cut(self.advance_boxes()[k], k & 1 ? 0x87 : 1, k / 2 * 0xcb + 1, 0x85, 0xca);
	// The up, next and back arrows.
	read(::source_literals::str_civilopedia_arrows.ptr());
	for (int32_t x = 0x11, up = 1, k = 0; x < 0x71; x += 0x20, up += 0x19, ++k) {
		cut(self.back_arrows()[k], x - 0x10, 1, 0x10, 0x18);
		cut(self.next_arrows()[k], x, 1, 0x10, 0x18);
		cut(self.up_arrows()[k], up, 0x1a, 0x18, 0x10);
	}
	civ3::engine::surface_release(surface);
	// Its buttons: the close button (0), the up (3), back (2) and next (1)
	// arrows, each its pictures.
	const auto button = [&](Button control, int32_t id, int32_t x, int32_t y, const Array<Sprite, 3>& pictures) {
		button_create(control, gaddr<const char>(nullptr), id, x, y, pictures[0].width(), pictures[0].height(), self.ptr(), 0u);
		for (uint32_t k = 0; k < 3; ++k) control.images()[k] = pictures[k];
	};
	const Sprite close = close_button_sprites()[0];
	const Sprite up = self.up_arrows()[0], back = self.back_arrows()[0], next = self.next_arrows()[0];
	button(self.close_button(), 0, 0x24c - close.width() / 2, 0x2b6, close_button_sprites());
	button(self.up_button(), 3, 0x24c - up.width() / 2, 0x14b, self.up_arrows());
	button(self.back_button(), 2, 0x243 - back.width() / 2 - back.width(), 0x15b, self.back_arrows());
	button(self.next_button(), 1, next.width() / 2 + 0xa + 0x24c, 0x15b, self.next_arrows());
	// The scroll bars of a tech's page: of the rows and of the columns of
	// what it allows.
	const ScrollBar row_bar = civilopedia_row_scroll(), column_bar = civilopedia_column_scroll();
	civ3::ui::scroll_bar_create(row_bar, 0x1b, 0x228, 0x14, 0x96, self.form().window().ptr(), 0, 0);
	row_bar.as<Window>().close();
	civ3::ui::scroll_bar_create(column_bar, 0x94, 0x208, 0x12c, 0x14, self.form().window().ptr(), 1, 0);
	column_bar.colors()[1] = art_assets::slider_track_sprite();
	column_bar.as<Window>().close();
	civ3::ui::window_open(self.form().window(), 0);
	civ3::game::play_sound_effect(0x15);
	civ3::ui::close_popups(false);
	self.form().window().run(0, 0, 0);
	civ3::engine::surface_destruct(surface);
}

void civilopedia_read(Civilopedia self, gaddr<const char> texts, gaddr<const char> icons, uint8_t keep) {
	// The text reader and the two files' paths, where the original's frame
	// has them; the calls go below it.
	TextReader::Layout reader_storage{};
	const TextReader reader = local_view<TextReader>(reader_storage);
	civ3::FixedString<260> icons_path{}, texts_path{};
	const gaddr<char> texts_at = self.texts().ptr(), icons_at = self.icons().ptr();
	const auto alloc = [&](uint32_t size) { return crt::operator_new(size); };
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
	};
	const auto open = [&](gaddr<const char> path, gaddr<const char> section) {
		return static_cast<uint32_t>(civ3::engine::text_reader_open(reader, path, section));
	};
	const auto read_line = [&] { return civ3::engine::text_reader_read_line(reader); };
	const auto resolve = [&](gaddr<const char> name) {
		return paths::scenario_resolve(civ3::the_scenario(), name, true);
	};
	civ3::engine::text_reader_construct(reader);
	self.current() = -1;
	self.step().set(nullptr);
	icons_path.assign(cstr::view(chars(resolve(icons))));
	texts_path.assign(cstr::view(chars(resolve(texts))));
	// The same files read before are kept, where `keep`.
	if (keep && crt::same_ignoring_case(texts_at, texts_path.ptr()) && crt::same_ignoring_case(icons_at, icons_path.ptr())) {
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::engine::text_reader_base_destruct(reader);
		return;
	}
	self.texts().assign(texts_path.view());
	self.icons().assign(icons_path.view());
	civ3::ui::civilopedia_clear(self);
	civ3::engine::text_reader_init(reader, 0x400);
	// The game concepts' keys (GAME_CONCEPTS_KEYS), up to an empty line or
	// one of '#', a list of 0x10-byte nodes (the next at 4, the key's copy
	// on the heap at 0xc).
	ConceptKey head = ConceptKey::none(), last = ConceptKey::none();
	int32_t keys = 0;
	if (!open(texts_at, ::source_literals::str_game_concepts_keys.ptr())) {
		for (;;) {
			const gaddr<char> line = read_line();
			const uint8_t first = static_cast<uint8_t>(chars(line)[0]);
			if (!first || first == '#') break;
			const ConceptKey node(alloc(sizeof(ConceptKey::Layout)).as<ConceptKey>());
			if (!head) head = node;
			else last.next() = node;
			node.next() = nullptr;
			last = node;
			const gaddr<void> key = alloc(static_cast<uint32_t>(std::strlen(chars(line))) + 1);
			node.key().set(key.as<const char>());
			cstr::copy(chars(key.as<char>()), cstr::view(chars(line)));
			++keys;
		}
	}
	// Each kind's table of its records' entries, -1 for none.
	self.links()[CivilopediaEntry::concept_kind] = nullptr;
	const auto table = [&](int32_t kind, int32_t n, bool always) {
		const Ptr<Field<int32_t>> places = self.links()[kind];
		if (n || always) places.set(alloc(static_cast<uint32_t>(n) * 4).as<int32_t>());
		for (int32_t k = 0; k < n; ++k) places[k] = -1;
	};
	const Scenario scenario = civ3::the_scenario();
	const int32_t goods = scenario.resource_count(), governments = scenario.government_count();
	const int32_t buildings = scenario.building_count(), techs = scenario.tech_count();
	const int32_t jobs = scenario.worker_job_count(), terrains = scenario.terrain_count();
	const int32_t unit_types = scenario.unit_type_count(), civs = scenario.civilization_count();
	const auto shared_tables = [&](int32_t n, std::initializer_list<int32_t> kinds) {
		if (n)
			for (const int32_t kind : kinds) self.links()[kind].set(alloc(static_cast<uint32_t>(n) * 4).as<int32_t>());
		for (int32_t k = 0; k < n; ++k)
			for (const int32_t kind : kinds) self.links()[kind][k] = -1;
	};
	shared_tables(goods, {CivilopediaEntry::bonus_resource, CivilopediaEntry::luxury_resource, CivilopediaEntry::strategic_resource});
	table(CivilopediaEntry::government, governments, false);
	shared_tables(buildings, {CivilopediaEntry::improvement, CivilopediaEntry::great_wonder, CivilopediaEntry::small_wonder});
	table(CivilopediaEntry::tech, techs, false);
	table(CivilopediaEntry::worker_job, jobs + 1, true);
	table(CivilopediaEntry::terrain, terrains + 3, true);
	table(CivilopediaEntry::unit, unit_types, false);
	table(CivilopediaEntry::section, 17, true);
	table(CivilopediaEntry::civilization, civs, false);
	// The entries: the sections, the concepts, and the records', but the
	// unit types that are another's and the barbarians.
	const civ3::gaddr<biq::UnitType> types = scenario.unit_types().get();
	int32_t duplicates = 0;
	for (int32_t k = 0; k < unit_types; ++k)
		if (biq::UnitType(types.plus(k)).base_type() != -1) ++duplicates;
	self.count() = civs - duplicates + governments + terrains + jobs + unit_types + goods + buildings + techs + keys + 0x14;
	self.entries().set(alloc(static_cast<uint32_t>(self.count()) * sizeof(gaddr<CivilopediaEntry>)).as<gaddr<CivilopediaEntry>>());
	int32_t n = 0;
	const auto add = [&](CivilopediaEntry e) { self.entries()[n++].set(e); };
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
		const CivilopediaSection e = CivilopediaSection(alloc(sizeof(CivilopediaSection::Layout)).as<CivilopediaSection>());
		add(e ? civilopedia_section_construct(e, sec.number, sec.kinds, label(sec.label), sec.kind)
		             .as<CivilopediaEntry>()
		      : CivilopediaEntry::none());
	}
	// The fields set by the inlined constructors.
	const auto initialize = [](CivilopediaEntry e, Vtable vtable, int32_t kind) {
		e.vtable() = vtable;
		e.allowed() = nullptr;
		e.allowed_count() = 0;
		e.lines() = 0;
		e.more_lines() = 0;
		e.kind() = kind;
		e.more_count() = -1;
		e.line_count() = -1;
	};
	// Copied whole, then cut to the field.
	const auto text = [&](CivilopediaEntry e, civ3::FixedString<0x40>& field, gaddr<const char> value) {
		civilopedia_entry_copy_text(e, field, cstr::view(chars(value)));
		field[0x3f] = 0;
	};
	const auto fill = [&](CivilopediaEntry e, Vtable vtable, int32_t kind, gaddr<const char> name, gaddr<const char> key) {
		initialize(e, vtable, kind);
		text(e, e.name(), name);
		text(e, e.key(), key);
	};
	const auto invalid = [&](CivilopediaEntry addr, gaddr<const char> key) {
		const CivilopediaEntry e = addr;
		initialize(e, CIV3_VTABLE(civilopedia_invalid_vtable), CivilopediaEntry::invalid);
		text(e, e.name(), label(labels::invalid));
		text(e, e.key(), key);
	};
	// The concepts, each its first line from Text\Civilopedia.txt where the
	// scenario's file has not its section; the keys freed.
	for (ConceptKey addr = head; addr;) {
		const ConceptKey node = addr;
		const gaddr<const char> key = node.key().get();
		uint32_t failed = open(texts_at, key);
		if (failed && !crt::same_ignoring_case(texts_at, ::civ3::source_literals::str_civilopedia_file.ptr().as<char>()))
			failed = open(::civ3::source_literals::str_civilopedia_file.ptr(), key);
		gaddr<char> line = nullptr;
		if (!failed) line = read_line();
		const bool found = !failed && static_cast<uint8_t>(chars(line)[0]) != '#';
		const CivilopediaEntry e = CivilopediaEntry(alloc(sizeof(CivilopediaEntry::Layout)).as<CivilopediaEntry>());
		if (found) {
			if (e) {
				const CivilopediaEntry entry = e;
				fill(entry, CIV3_VTABLE(civilopedia_concept_vtable), CivilopediaEntry::concept_kind, line, key);
				entry.record() = -1;
			}
		} else if (e) {
			invalid(e, key);
		}
		add(e);
		const gaddr<ConceptKey> next = node.next().get();
		crt::operator_delete(node.key().get().as<void>());
		crt::operator_delete(addr.ptr());
		addr = ConceptKey(next);
	}
	// A record's entry, the invalid one where its key is empty.
	const auto record = [&](auto& name, auto& key, auto make) {
		if (!key[0]) {
			const CivilopediaEntry e(alloc(sizeof(CivilopediaEntry::Layout)).as<CivilopediaEntry>());
			if (e) invalid(e, name.ptr());
			add(e);
		} else {
			add(make());
		}
	};
	const auto inline_entry = [&](Vtable vtable, int32_t kind, int32_t i, gaddr<void> rec, gaddr<char> name, gaddr<char> key) {
		const CivilopediaRecordEntry e = CivilopediaRecordEntry(alloc(sizeof(CivilopediaRecordEntry::Layout)).as<CivilopediaRecordEntry>());
		if (!e) return CivilopediaEntry::none();
		const CivilopediaRecordEntry entry = e;
		fill(entry.entry(), vtable, kind, name, key);
		entry.entry().record() = i;
		entry.record_at() = rec;
		return CivilopediaEntry(entry.entry());
	};
	for (int32_t i = 0; i < techs; ++i) {
		const biq::Tech tech = scenario.techs()[i];
		record(tech.name(), tech.civilopedia(), [&] {
			return inline_entry(CIV3_VTABLE(civilopedia_tech_vtable), CivilopediaEntry::tech, i,
			                    tech.ptr(), tech.name().ptr(), tech.civilopedia().ptr());
		});
	}
	for (int32_t i = 0; i < buildings; ++i) {
		const biq::Building building = scenario.buildings()[i];
		record(building.name(), building.civilopedia(), [&] {
			const CivilopediaEntry e = CivilopediaEntry(alloc(sizeof(CivilopediaRecordEntry::Layout)).as<CivilopediaEntry>());
			return e ? civilopedia_building_construct(e, i) : CivilopediaEntry::none();
		});
	}
	for (int32_t i = 0; i < goods; ++i) {
		const biq::Resource good = scenario.resources()[i];
		record(good.name(), good.civilopedia_entry(), [&] {
			const CivilopediaEntry e = CivilopediaEntry(alloc(sizeof(CivilopediaRecordEntry::Layout)).as<CivilopediaEntry>());
			return e ? civilopedia_good_construct(e, i) : CivilopediaEntry::none();
		});
	}
	for (int32_t i = 0; i < unit_types; ++i) {
		const biq::UnitType type = biq::UnitType(types.plus(i));
		if (type.base_type() != -1) continue;
		record(type.name(), type.civilopedia_entry(), [&] {
			return inline_entry(CIV3_VTABLE(civilopedia_unit_vtable), CivilopediaEntry::unit, i,
			                    type.ptr(), type.name().ptr(), type.civilopedia_entry().ptr());
		});
	}
	const auto job = [&](int32_t i, uint8_t made) {
		const CivilopediaMadeEntry e = CivilopediaMadeEntry(alloc(sizeof(CivilopediaMadeEntry::Layout)).as<CivilopediaMadeEntry>());
		return e ? CivilopediaEntry(civilopedia_worker_job_construct(e, i, made).entry()) : CivilopediaEntry::none();
	};
	for (int32_t i = 0; i < jobs; ++i) {
		const biq::WorkerJob worker = scenario.worker_jobs()[i];
		record(worker.name(), worker.civilopedia_entry(), [&] { return job(i, 0); });
	}
	// And one more worker job's, the game's own: the colony's.
	add(job(std::max(jobs, 0), 1));
	// The terrains, their names asked of the records, and those up to 17
	// that the scenario has not, the game's own.
	const auto terrain = [&](int32_t i, uint8_t made) {
		const CivilopediaMadeEntry e = CivilopediaMadeEntry(alloc(sizeof(CivilopediaMadeEntry::Layout)).as<CivilopediaMadeEntry>());
		return e ? CivilopediaEntry(civilopedia_terrain_construct(e, i, made).entry()) : CivilopediaEntry::none();
	};
	for (int32_t i = 0; i < terrains; ++i) {
		const biq::Terrain ground = scenario.terrains()[i];
		if (!ground.civilopedia_entry()[0]) {
			const CivilopediaEntry e(alloc(sizeof(CivilopediaEntry::Layout)).as<CivilopediaEntry>());
			if (e) invalid(e, biq::terrain::name(ground));
			add(e);
		} else {
			add(terrain(i, 0));
		}
	}
	for (int32_t i = std::max(terrains, 0); i < 0x11; ++i) add(terrain(i, 1));
	for (int32_t i = 0; i < governments; ++i) {
		const biq::Government government = scenario.governments()[i];
		record(government.name(), government.civilopedia(), [&] {
			return inline_entry(CIV3_VTABLE(civilopedia_government_vtable), CivilopediaEntry::government, i,
			                    government.ptr(), government.name().ptr(), government.civilopedia().ptr());
		});
	}
	// The civilizations but the barbarians, their names asked of the
	// records (Civilization::get_name_slot, slot 0xc) once each is made.
	for (int32_t i = 1; i < civs; ++i) {
		const biq::Civilization rec = civ3::the_scenario().civilizations()[i];
		const bool missing = !rec.civilopedia()[0];
		const CivilopediaEntry e = CivilopediaEntry(alloc(sizeof(CivilopediaEntry::Layout)).as<CivilopediaEntry>());
		if (e) {
			const gaddr<const char> name = rec.get_name();
			if (missing) {
				invalid(e, name);
			} else {
				const CivilopediaEntry entry = e;
				entry.record() = i;
				fill(entry, CIV3_VTABLE(civilopedia_concept_vtable), CivilopediaEntry::civilization,
				     name, rec.civilopedia().ptr());
			}
		}
		add(e);
	}
	// In order (civilopedia_compare), each its place, and the kinds' tables
	// of them (all past 0xd in 0xd's, none of the concepts' or invalid's).
	crt::qsort(gaddr<void>(self.entries().get()), static_cast<uint32_t>(self.count()), sizeof(gaddr<CivilopediaEntry>), code_of<&civilopedia_compare>());
	for (int32_t i = 0; i < self.count(); ++i) {
		const CivilopediaEntry e = self.entry(i);
		e.place() = i;
		const int32_t kind = e.kind();
		if (kind != CivilopediaEntry::concept_kind && kind != CivilopediaEntry::invalid)
			self.links()[std::min(kind, int32_t{CivilopediaEntry::section})][e.record()] = i;
		// Its icons' two lines (#ICON_<key> of the icons' file), none for
		// buildings or for a line of '#'.
		const auto icon = [&](civ3::FixedString<0x40>& to, gaddr<const char> from) {
			// Copied whole and cut, as the entry's texts are.
			if (from && static_cast<uint8_t>(chars(from)[0]) != '#') civilopedia_entry_copy_text(e, to, cstr::view(chars(from)));
			else to[0] = 0;
			to[0x3f] = 0;
		};
		if (kind == CivilopediaEntry::great_wonder || kind == CivilopediaEntry::improvement || kind == CivilopediaEntry::small_wonder) {
			icon(e.large_picture(), nullptr);
			icon(e.small_picture(), nullptr);
			continue;
		}
		temp_str()[0] = 0;
		temp_str().assign("ICON_");
		temp_str().append(e.key().view());
		if (open(icons_at, temp_str().ptr())) {
			icon(e.large_picture(), nullptr);
			icon(e.small_picture(), nullptr);
		} else {
			icon(e.large_picture(), read_line());
			icon(e.small_picture(), read_line());
		}
	}
	// A unit type that is another's shares its entry.
	const civ3::Array<Field<int32_t>, 0> unit_links = civ3::elements(self.links()[CivilopediaEntry::unit].get());
	for (int32_t i = 0; i < unit_types; ++i) {
		const int32_t other = biq::UnitType(types.plus(i)).base_type();
		if (other != -1) unit_links[i] = unit_links[other];
	}
	for (int32_t i = 0; i < self.count(); ++i) self.entry(i).link_entry();
	for (int32_t i = 0; i < self.count(); ++i) civilopedia_entry_sort_allowed(self.entry(i));
	civ3::engine::text_reader_close(reader);
	const Surface surface = self.hit_surface();
	const auto screen_w = civ3::the_scenario().screen_width().get();
	const auto screen_h = civ3::the_scenario().screen_height().get();
	civ3::engine::surface_init(surface, static_cast<uint32_t>(screen_w), static_cast<uint32_t>(screen_h), 8, 1, 0, 0);
	civ3::engine::surface_fill(surface, 0, 0, static_cast<uint32_t>(civ3::the_scenario().screen_width().get()), static_cast<uint32_t>(civ3::the_scenario().screen_height().get()), 0xff);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::engine::text_reader_base_destruct(reader);
}

} // namespace civ3::ui

