#include "civ3/ui/front_end.h"
#include "civ3/ui/image_strings.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
// The Civilopedia (civ3/include/civ3/ui/civilopedia.h).

#include "civ3/ui/native/ui_styles.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/building.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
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
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/controls.h"


namespace civ3::ui {

namespace {

CIV3_GLOBAL(the_slider_track_sprite, slider_track_sprite, Sprite);
CIV3_GLOBAL(civilopedia_covers, civilopedia_covers, embed<Sprite>[8]);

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


uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

namespace {

// The bytes of two texts compared as strcmp does them, unsigned: -1, 0 or 1.
int32_t compare_text(rc::Cpu& c, gaddr<const char> a, gaddr<const char> b) {
	for (;; a += 1, b += 1) {
		const uint8_t x = Bytes(c, a).at<uint8_t>(0).get(), y = Bytes(c, b).at<uint8_t>(0).get();
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

// An entry's name for its order: copied with the German letters spelt out
// (ß, ä, ö, ü as ss, ae, oe, ue), raised, and without a leading "THE ".
void sorting_name(rc::Cpu& c, gaddr<char> to, gaddr<char> from) {
	gaddr<char> at = to;
	for (uint8_t ch; (ch = Bytes(c, from).at<uint8_t>(0).get()) != 0; from += 1) {
		const char* spelt = ch == 0xdf ? "ss" : ch == 0xe4 ? "ae" : ch == 0xf6 ? "oe" : ch == 0xfc ? "ue" : nullptr;
		if (spelt) {
			Bytes(c, at).at<uint8_t>(0) = static_cast<uint8_t>(spelt[0]);
			Bytes(c, at).at<uint8_t>(1) = static_cast<uint8_t>(spelt[1]);
			at += 2;
		} else {
			Bytes(c, at).at<uint8_t>(0) = ch;
			at += 1;
		}
	}
	Bytes(c, at).at<uint8_t>(0) = 0;
}

void drop_article(rc::Cpu& c, gaddr<char> name) {
	crt::upper_case(c, name);
	const uint32_t n = static_cast<uint32_t>(::civ3::Bytes(c, ::source_literals::str_the.ptr()).str().size());
	if (std::strncmp(::source_literals::str_the.get(), reinterpret_cast<const char*>(Bytes(c, name).contiguous_data()), n) == 0)
		Bytes(c, name).strcpy(Bytes(c, name + n));
}

} // namespace

// Its entries and the kinds' tables of links freed: the tables of the first
// sixteen kinds alone, at the entries' indexes.
void civilopedia_clear(rc::Cpu& c, Civilopedia self) {
	if (self.entries()) {
		for (int32_t k = 0; k < self.count(); ++k) {
			if (k < 0x10 && self.links()[u32(k)]) {
				direct<crt::operator_delete>(c, gaddr<void>(self.links()[u32(k)].get()));
				self.links()[u32(k)] = nullptr;
			}
			if (const CivilopediaEntry entry = CivilopediaEntry(c, self.entries()[u32(k)].get())) {
				entry.delete_entry(c, 1);
				self.entries()[u32(k)] = nullptr;
			}
		}
		direct<crt::operator_delete>(c, gaddr<void>(self.entries().get()));
		self.entries() = nullptr;
	}
	self.count() = 0;
}

// The qsort order of the entries (civilopedia_read's): by their names as
// sorting_name makes them, then by their keys raised. The two texts are
// made where the original's frame has them, 0x48 bytes each.
int32_t civilopedia_compare(rc::Cpu& c, gaddr<const void> a, gaddr<const void> b) {

	civ3::storage_t<char[0x48]> second_storage{};
	civ3::storage_t<char[0x48]> first_storage{};
	const gaddr<char> first = civ3::local_view<char[0x48]>(first_storage).ptr(), second = civ3::local_view<char[0x48]>(second_storage).ptr();
	const CivilopediaEntry x = *deref(c, a.as<gaddr<CivilopediaEntry>>());
	const CivilopediaEntry y = *deref(c, b.as<gaddr<CivilopediaEntry>>());
	sorting_name(c, first, x.name().ptr());
	sorting_name(c, second, y.name().ptr());
	drop_article(c, first);
	drop_article(c, second);
	if (const int32_t by_name = compare_text(c, first, second)) return by_name;
	Bytes(c, first).strcpy(civ3::bytes_of(x.key()));
	Bytes(c, second).strcpy(civ3::bytes_of(y.key()));
	crt::upper_case(c, second);
	crt::upper_case(c, first);
	return compare_text(c, first, second);
}

// The index of the entry of `key`, or -1.
int32_t civilopedia_find_key(rc::Cpu& c, Civilopedia self, gaddr<const char> key) {
	for (int32_t k = 0; k < self.count(); ++k)
		if (compare_text(c, key, self.entry(k).key().ptr()) == 0) return k;
	return -1;
}

int32_t civilopedia_link(rc::Cpu&, Civilopedia self, int32_t index, int32_t kind) {
	return self.link(kind, index);
}

int32_t civilopedia_link_record(rc::Cpu&, Civilopedia self, int32_t link) {
	if (link < 0 || link > self.count()) return -1;
	return self.entry(link).record();
}

int32_t civilopedia_link_kind(rc::Cpu&, Civilopedia self, int32_t link) {
	if (link < 0 || link > self.count()) return -1;
	return self.entry(link).kind();
}

int32_t civilopedia_find(rc::Cpu& c, Civilopedia self, gaddr<const char> name, int32_t kind) {
	for (int32_t i = 0; i < self.count(); ++i) {
		const CivilopediaEntry e = self.entry(i);
		if (e.kind() == kind && ::civ3::Bytes(c, name).str() == civ3::bytes_of(e.name()).str()) return i;
	}
	return -1;
}

void civilopedia_open(rc::Cpu& c, Civilopedia self, gaddr<const char> key, uint8_t remember) {
	constexpr uint32_t depth = 0x18;
	int32_t found = -1;
	for (int32_t i = 0; i < self.count(); ++i)
		if (::civ3::Bytes(c, key).str() == civ3::bytes_of(self.entry(i).key()).str()) {
			found = i;
			break;
		}
	direct_at<civilopedia_show_entry>(c, depth, self, found, remember);
}

void civilopedia_show_entry(rc::Cpu& c, Civilopedia self, int32_t index, uint8_t remember) {
	constexpr uint32_t depth = 0x10;
	const auto shown = [&] { return civ3::direct_at<civ3::engine::window_shown>(c, depth,
		self.as<civ3::Window>()) != 0; };
	if (shown() && self.current() != -1) self.entry(self.current()).leave_page_at(c, depth);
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
		const CivilopediaStep step = CivilopediaStep(c, direct_at<crt::operator_new>(c, depth, sizeof(civ3::storage_t<CivilopediaStep>)).as<CivilopediaStep>());
		self.step().set(step);
		step.next() = 0;
		step.previous() = 0;
		step.entry() = self.current();
		step.page() = paged ? page : 0;
		direct_at<civilopedia_show>(c, depth, self);
		return;
	}
	if (remember) {
		for (CivilopediaStep at = *self.step(); const CivilopediaStep next = *at.next();) {
			at.next() = next.next().get();
			direct_at<crt::operator_delete>(c, depth, next.ptr());
			at = *self.step();
		}
		if (self.current() != self.step()->entry()) {
			const CivilopediaStep added = CivilopediaStep(c, direct_at<crt::operator_new>(c, depth, sizeof(civ3::storage_t<CivilopediaStep>)).as<CivilopediaStep>());
			self.step()->next() = added;
			added.previous() = self.step().get();
			self.step().set(added);
			self.step()->next() = 0;
			self.step()->entry() = self.current();
		}
		self.step()->page() = paged ? page : 0;
	}
	if (self.page_sound()) {
		civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x1a);
	} else {
		self.page_sound() = 1;
	}
	self.refresh_page_at(c, depth);
}

void civilopedia_show(rc::Cpu& c, Civilopedia self) {
	// The pictures' surface, where the original's frame has it; the calls
	// go below it.
	constexpr uint32_t depth = 0x2d4;
	Surface::Layout storage{};
	const Surface surface = local_view<Surface>(storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	self.hover_letter() = -1;
	self.hover() = -1;
	self.page_sound() = 1;
	// Its fonts: of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's styles 1, 2
	// and 4.
	constexpr uint32_t fonts[][2] = {{0x18, 0}, {0x12, 0}, {0xe, 0}, {0xc, 0}, {0xc, 1}, {0xc, 2}, {0xc, 4}};
	for (uint32_t k = 0; k < std::size(fonts); ++k)
		self.fonts()[k] = civ3::ui::font_get_at(c, depth, fonts[k][0], fonts[k][1], 0);
	// Blue, the same in both of jgl's formats, which the original asks
	// IsRGB565 (slot 0xb4) about first.
	civ3::direct_at<civ3::engine::surface_set_style1>(c, depth, self.form().surface(), 0x8000001f, ~0u, 2, 2);
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true);
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, path, civ3::Palette::none(c), 0, 0x100, 1);
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, sprite,
			surface, x, y, w, h, 1, 1);
	};
	// The whole picture, its height asked first (none without its jgl
	// surface).
	const auto whole = [&](Sprite sprite) {
		const auto jgl = [&] { return surface.jgl_surface().get(); };
		const int32_t h = jgl() ? static_cast<int32_t>(engine::WindowSurface(c, jgl().as<engine::WindowSurface>()).height_at(c, depth)) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(engine::WindowSurface(c, jgl().as<engine::WindowSurface>()).width_at(c, depth)) : 0;
		cut(sprite, 0, 0, w, h);
	};
	// The pages' cover-ups, the game's own, and the backgrounds of its
	// eight looks [guess: A to G by the kind shown].
	for (uint32_t k = 0; k < 8; ++k) {
		read(image_strings::civilopedia_cover_pictures(c)[k].get());
		whole(civilopedia_covers(c)[k]);
	}
	for (uint32_t k = 0; k < 8; ++k) {
		read(image_strings::civilopedia_backgrounds(c)[k].get());
		cut(self.backgrounds()[k], 0xac, 0xb, 0x2a5, 0x2de);
	}
	civ3::direct_at<civ3::engine::window_create>(c, depth, self.form(),
		(civ3::the_scenario(c).screen_width() - 0x400) / 2 + 0xac,
		(civ3::the_scenario(c).screen_height() - 0x300) / 2 + 0xb, 0x2a5, 0x2de, nullptr, 0, civ3::Window(c, 0),
		civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	// The bars of the 17 sections, each its colour's picture.
	for (uint32_t k = 0; k < 17; ++k) {
		read(elements(c, ::source_literals::civilopedia_bars.ptr())[k].ptr());
		whole(self.bars()[k]);
	}
	// The arrows forward and back, three each (normal, lit and pressed
	// [guess]).
	read(::source_literals::str_civilopedia_fwdback_arrows.ptr());
	for (int32_t x = 0x35, k = 0; x < 0x95; x += 0x20, ++k) {
		cut(self.backward_arrows()[u32(k)], x - 0x10, 1, 0x10, 0x18);
		cut(self.forward_arrows()[u32(k)], x, 1, 0x10, 0x18);
	}
	read(::civ3::source_literals::str_civilopedia_description_box.ptr());
	for (int32_t x = 1, k = 0; x < 0x136; x += 0x67, ++k) cut(self.more_pictures()[u32(k)], x, 1, 0x66, 0x11);
	// The advances' eight boxes, two in a row.
	read(::source_literals::str_civilopedia_advances.ptr());
	for (int32_t k = 0; k < 8; ++k) cut(self.advance_boxes()[u32(k)], k & 1 ? 0x87 : 1, k / 2 * 0xcb + 1, 0x85, 0xca);
	// The up, next and back arrows.
	read(::source_literals::str_civilopedia_arrows.ptr());
	for (int32_t x = 0x11, up = 1, k = 0; x < 0x71; x += 0x20, up += 0x19, ++k) {
		cut(self.back_arrows()[u32(k)], x - 0x10, 1, 0x10, 0x18);
		cut(self.next_arrows()[u32(k)], x, 1, 0x10, 0x18);
		cut(self.up_arrows()[u32(k)], up, 0x1a, 0x18, 0x10);
	}
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	// Its buttons: the close button (0), the up (3), back (2) and next (1)
	// arrows, each its pictures.
	const auto button = [&](Button control, int32_t id, int32_t x, int32_t y, const Array<Sprite, 3>& pictures) {
		direct_at<button_create>(c, depth, control, gaddr<const char>(nullptr), id, x, y, pictures[0].width(),
		                         pictures[0].height(), self.ptr(), 0u);
		for (uint32_t k = 0; k < 3; ++k) control.images()[k] = pictures[k];
	};
	const Sprite close = close_button_sprites(c)[0];
	const Sprite up = self.up_arrows()[0], back = self.back_arrows()[0], next = self.next_arrows()[0];
	button(self.close_button(), 0, 0x24c - close.width() / 2, 0x2b6, close_button_sprites(c));
	button(self.up_button(), 3, 0x24c - up.width() / 2, 0x14b, self.up_arrows());
	button(self.back_button(), 2, 0x243 - back.width() / 2 - back.width(), 0x15b, self.back_arrows());
	button(self.next_button(), 1, next.width() / 2 + 0xa + 0x24c, 0x15b, self.next_arrows());
	// The scroll bars of a tech's page: of the rows and of the columns of
	// what it allows.
	const ScrollBar row_bar = civilopedia_row_scroll(c), column_bar = civilopedia_column_scroll(c);
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, row_bar, 0x1b, 0x228, 0x14, 0x96, self.form().window().ptr(),
		0, 0);
	row_bar.as<Window>().close_at(c, depth);
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, column_bar, 0x94, 0x208, 0x12c, 0x14,
		self.form().window().ptr(), 1, 0);
	column_bar.colors()[1] = the_slider_track_sprite(c);
	column_bar.as<Window>().close_at(c, depth);
	civ3::direct_at<civ3::ui::window_open>(c, depth, self.form().window(), 0);
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x15);
	civ3::direct_at<civ3::ui::close_popups>(c, depth, false);
	self.form().window().run_at(c, depth, 0, 0, 0);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void civilopedia_read(rc::Cpu& c, Civilopedia self, gaddr<const char> texts, gaddr<const char> icons, uint8_t keep) {
	// The text reader and the two files' paths, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x458;
	TextReader::Layout reader_storage{};
	const TextReader reader = local_view<TextReader>(reader_storage);
	char icons_storage[260]{}, texts_storage[260]{};
	const gaddr<char> icons_path = local_view<char[260]>(icons_storage).ptr(), texts_path = local_view<char[260]>(texts_storage).ptr();
	const gaddr<char> texts_at = self.texts().ptr(), icons_at = self.icons().ptr();
	const auto alloc = [&](uint32_t size) { return direct_at<crt::operator_new>(c, depth, size); };
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c), civ3::text_labels(c)[(offset) / 4].get());
	};
	const auto open = [&](gaddr<const char> path, gaddr<const char> section) {
		return static_cast<uint32_t>(civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, path,
			section));
	};
	const auto read_line = [&] { return civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth,
		reader); };
	const auto resolve = [&](gaddr<const char> name) {
		return direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), name, true);
	};
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	self.current() = -1;
	self.step().set(nullptr);
	::civ3::Bytes(c, icons_path).strcpy(::civ3::Bytes(c, resolve(icons)));
	::civ3::Bytes(c, texts_path).strcpy(::civ3::Bytes(c, resolve(texts)));
	// The same files read before are kept, where `keep`.
	if (keep && crt::same_ignoring_case(c, texts_at, texts_path) && crt::same_ignoring_case(c, icons_at, icons_path)) {
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
		return;
	}
	::civ3::Bytes(c, texts_at).strcpy(::civ3::Bytes(c, texts_path));
	::civ3::Bytes(c, icons_at).strcpy(::civ3::Bytes(c, icons_path));
	civ3::direct_at<civ3::ui::civilopedia_clear>(c, depth, self);
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x400);
	// The game concepts' keys (GAME_CONCEPTS_KEYS), up to an empty line or
	// one of '#', a list of 0x10-byte nodes (the next at 4, the key's copy
	// on the heap at 0xc).
	ConceptKey head = ConceptKey::none(c), last = ConceptKey::none(c);
	int32_t keys = 0;
	if (!open(texts_at, ::source_literals::str_game_concepts_keys.ptr())) {
		for (;;) {
			const gaddr<char> line = read_line();
			const uint8_t first = Bytes(c, line).at<uint8_t>(0);
			if (!first || first == '#') break;
			const ConceptKey node(c, alloc(sizeof(ConceptKey::Layout)).as<ConceptKey>());
			if (!head) head = node;
			else last.next() = node;
			node.next() = nullptr;
			last = node;
			const gaddr<void> key = alloc(static_cast<uint32_t>(Bytes(c, line).str().size()) + 1);
			node.key().set(key.as<const char>());
			Bytes(c, key).strcpy(Bytes(c, line));
			++keys;
		}
	}
	// Each kind's table of its records' entries, -1 for none.
	self.links()[CivilopediaEntry::concept_kind] = nullptr;
	const auto table = [&](int32_t kind, int32_t n, bool always) {
		const Ptr<Field<int32_t>> places = self.links()[u32(kind)];
		if (n || always) places.set(alloc(u32(n) * 4).as<int32_t>());
		for (int32_t k = 0; k < n; ++k) places[u32(k)] = -1;
	};
	const Scenario scenario = civ3::the_scenario(c);
	const int32_t goods = scenario.resource_count(), governments = scenario.government_count();
	const int32_t buildings = scenario.building_count(), techs = scenario.tech_count();
	const int32_t jobs = scenario.worker_job_count(), terrains = scenario.terrain_count();
	const int32_t unit_types = scenario.unit_type_count(), civs = scenario.civilization_count();
	const auto shared_tables = [&](int32_t n, std::initializer_list<int32_t> kinds) {
		if (n)
			for (const int32_t kind : kinds) self.links()[u32(kind)].set(alloc(u32(n) * 4).as<int32_t>());
		for (int32_t k = 0; k < n; ++k)
			for (const int32_t kind : kinds) self.links()[u32(kind)][u32(k)] = -1;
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
		if (biq::UnitType(c, types.plus(k)).base_type() != -1) ++duplicates;
	self.count() = civs - duplicates + governments + terrains + jobs + unit_types + goods + buildings + techs + keys + 0x14;
	self.entries().set(alloc(u32(self.count()) * sizeof(gaddr<CivilopediaEntry>)).as<gaddr<CivilopediaEntry>>());
	int32_t n = 0;
	const auto add = [&](CivilopediaEntry e) { self.entries()[u32(n++)].set(e); };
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
		const CivilopediaSection e = CivilopediaSection(c, alloc(sizeof(CivilopediaSection::Layout)).as<CivilopediaSection>());
		add(e ? direct_at<civilopedia_section_construct>(c, depth, e, sec.number, sec.kinds, label(sec.label), sec.kind)
		             .as<CivilopediaEntry>()
		      : CivilopediaEntry::none(c));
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
	const auto text = [&](Text<0x40> field, gaddr<const char> value) {
		civ3::bytes_of(field).strcpy(Bytes(c, value));
		field.bytes()[0x3f] = 0;
	};
	const auto fill = [&](CivilopediaEntry e, Vtable vtable, int32_t kind, gaddr<const char> name, gaddr<const char> key) {
		initialize(e, vtable, kind);
		text(e.name(), name);
		text(e.key(), key);
	};
	const auto invalid = [&](CivilopediaEntry addr, gaddr<const char> key) {
		const CivilopediaEntry e = addr;
		initialize(e, CIV3_VTABLE(civilopedia_invalid_vtable), CivilopediaEntry::invalid);
		text(e.name(), label(labels::invalid));
		text(e.key(), key);
	};
	// The concepts, each its first line from Text\Civilopedia.txt where the
	// scenario's file has not its section; the keys freed.
	for (ConceptKey addr = head; addr;) {
		const ConceptKey node = addr;
		const gaddr<const char> key = node.key().get();
		uint32_t failed = open(texts_at, key);
		if (failed && !crt::same_ignoring_case(c, texts_at, ::civ3::source_literals::str_civilopedia_file.ptr().as<char>()))
			failed = open(::civ3::source_literals::str_civilopedia_file.ptr(), key);
		gaddr<char> line = nullptr;
		if (!failed) line = read_line();
		const bool found = !failed && Bytes(c, line).at<uint8_t>(0) != '#';
		const CivilopediaEntry e = CivilopediaEntry(c, alloc(sizeof(CivilopediaEntry::Layout)).as<CivilopediaEntry>());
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
		direct_at<crt::operator_delete>(c, depth, node.key().get().as<void>());
		direct_at<crt::operator_delete>(c, depth, addr.ptr());
		addr = ConceptKey(c, next);
	}
	// A record's entry, the invalid one where its key is empty.
	const auto record = [&](auto name, auto key, auto make) {
		if (!key.bytes()[0].get()) {
			const CivilopediaEntry e(c, alloc(sizeof(CivilopediaEntry::Layout)).as<CivilopediaEntry>());
			if (e) invalid(e, name.ptr());
			add(e);
		} else {
			add(make());
		}
	};
	const auto inline_entry = [&](Vtable vtable, int32_t kind, int32_t i, gaddr<void> rec, gaddr<char> name, gaddr<char> key) {
		const CivilopediaRecordEntry e = CivilopediaRecordEntry(c, alloc(sizeof(CivilopediaRecordEntry::Layout)).as<CivilopediaRecordEntry>());
		if (!e) return CivilopediaEntry::none(c);
		const CivilopediaRecordEntry entry = e;
		fill(entry.entry(), vtable, kind, name, key);
		entry.entry().record() = i;
		entry.record_at() = rec;
		return CivilopediaEntry(entry.entry());
	};
	for (int32_t i = 0; i < techs; ++i) {
		const biq::Tech tech = scenario.techs()[u32(i)];
		record(tech.name(), tech.civilopedia(), [&] {
			return inline_entry(CIV3_VTABLE(civilopedia_tech_vtable), CivilopediaEntry::tech, i,
			                    tech.ptr(), tech.name().ptr(), tech.civilopedia().ptr());
		});
	}
	for (int32_t i = 0; i < buildings; ++i) {
		const biq::Building building = scenario.buildings()[u32(i)];
		record(building.name(), building.civilopedia(), [&] {
			const CivilopediaEntry e = CivilopediaEntry(c, alloc(sizeof(CivilopediaRecordEntry::Layout)).as<CivilopediaEntry>());
			return e ? direct_at<civilopedia_building_construct>(c, depth, e, i) : CivilopediaEntry::none(c);
		});
	}
	for (int32_t i = 0; i < goods; ++i) {
		const biq::Resource good = scenario.resources()[u32(i)];
		record(good.name(), good.civilopedia_entry(), [&] {
			const CivilopediaEntry e = CivilopediaEntry(c, alloc(sizeof(CivilopediaRecordEntry::Layout)).as<CivilopediaEntry>());
			return e ? direct_at<civilopedia_good_construct>(c, depth, e, i) : CivilopediaEntry::none(c);
		});
	}
	for (int32_t i = 0; i < unit_types; ++i) {
		const biq::UnitType type = biq::UnitType(c, types.plus(i));
		if (type.base_type() != -1) continue;
		record(type.name(), type.civilopedia_entry(), [&] {
			return inline_entry(CIV3_VTABLE(civilopedia_unit_vtable), CivilopediaEntry::unit, i,
			                    type.ptr(), type.name().ptr(), type.civilopedia_entry().ptr());
		});
	}
	const auto job = [&](int32_t i, uint8_t made) {
		const CivilopediaMadeEntry e = CivilopediaMadeEntry(c, alloc(sizeof(CivilopediaMadeEntry::Layout)).as<CivilopediaMadeEntry>());
		return e ? CivilopediaEntry(direct_at<civilopedia_worker_job_construct>(c, depth, e, i, made).entry()) : CivilopediaEntry::none(c);
	};
	for (int32_t i = 0; i < jobs; ++i) {
		const biq::WorkerJob worker = scenario.worker_jobs()[u32(i)];
		record(worker.name(), worker.civilopedia_entry(), [&] { return job(i, 0); });
	}
	// And one more worker job's, the game's own: the colony's.
	add(job(std::max(jobs, 0), 1));
	// The terrains, their names asked of the records, and those up to 17
	// that the scenario has not, the game's own.
	const auto terrain = [&](int32_t i, uint8_t made) {
		const CivilopediaMadeEntry e = CivilopediaMadeEntry(c, alloc(sizeof(CivilopediaMadeEntry::Layout)).as<CivilopediaMadeEntry>());
		return e ? CivilopediaEntry(direct_at<civilopedia_terrain_construct>(c, depth, e, i, made).entry()) : CivilopediaEntry::none(c);
	};
	for (int32_t i = 0; i < terrains; ++i) {
		const biq::Terrain ground = scenario.terrains()[u32(i)];
		if (!ground.civilopedia_entry().bytes()[0].get()) {
			const CivilopediaEntry e(c, alloc(sizeof(CivilopediaEntry::Layout)).as<CivilopediaEntry>());
			if (e) invalid(e, direct_at<biq::terrain::name>(c, depth, ground));
			add(e);
		} else {
			add(terrain(i, 0));
		}
	}
	for (int32_t i = std::max(terrains, 0); i < 0x11; ++i) add(terrain(i, 1));
	for (int32_t i = 0; i < governments; ++i) {
		const biq::Government government = scenario.governments()[u32(i)];
		record(government.name(), government.civilopedia(), [&] {
			return inline_entry(CIV3_VTABLE(civilopedia_government_vtable), CivilopediaEntry::government, i,
			                    government.ptr(), government.name().ptr(), government.civilopedia().ptr());
		});
	}
	// The civilizations but the barbarians, their names asked of the
	// records (Civilization::get_name_slot, slot 0xc) once each is made.
	for (int32_t i = 1; i < civs; ++i) {
		const biq::Civilization rec = civ3::the_scenario(c).civilizations()[u32(i)];
		const bool missing = !rec.civilopedia().bytes()[0].get();
		const CivilopediaEntry e = CivilopediaEntry(c, alloc(sizeof(CivilopediaEntry::Layout)).as<CivilopediaEntry>());
		if (e) {
			const gaddr<const char> name = rec.get_name_at(c, depth);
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
	direct_at<crt::qsort>(c, depth, gaddr<void>(self.entries().get()), u32(self.count()), sizeof(gaddr<CivilopediaEntry>),
	                     code_of<&civilopedia_compare>());
	for (int32_t i = 0; i < self.count(); ++i) {
		const CivilopediaEntry e = self.entry(i);
		e.place() = i;
		const int32_t kind = e.kind();
		if (kind != CivilopediaEntry::concept_kind && kind != CivilopediaEntry::invalid)
			self.links()[u32(std::min(kind, int32_t{CivilopediaEntry::section}))][u32(e.record())] = i;
		// Its icons' two lines (#ICON_<key> of the icons' file), none for
		// buildings or for a line of '#'.
		const auto icon = [&](Text<0x40> to, gaddr<const char> from) {
			if (from && Bytes(c, from).at<uint8_t>(0) != '#') civ3::bytes_of(to).strcpy(Bytes(c, from));
			else to.bytes()[0] = 0;
			to.bytes()[0x3f] = 0;
		};
		if (kind == CivilopediaEntry::great_wonder || kind == CivilopediaEntry::improvement || kind == CivilopediaEntry::small_wonder) {
			icon(e.large_picture(), nullptr);
			icon(e.small_picture(), nullptr);
			continue;
		}
		temp_str(c).bytes()[0] = 0;
		civ3::bytes_of(temp_str(c)).copy("ICON_", 6);
		Bytes(c, temp_str(c).ptr() + 5).strcpy(civ3::bytes_of(e.key()));
		if (open(icons_at, temp_str(c).ptr())) {
			icon(e.large_picture(), nullptr);
			icon(e.small_picture(), nullptr);
		} else {
			icon(e.large_picture(), read_line());
			icon(e.small_picture(), read_line());
		}
	}
	// A unit type that is another's shares its entry.
	const civ3::Array<Field<int32_t>, 0> unit_links = civ3::elements(c, self.links()[CivilopediaEntry::unit].get());
	for (int32_t i = 0; i < unit_types; ++i) {
		const int32_t other = biq::UnitType(c, types.plus(i)).base_type();
		if (other != -1) unit_links[u32(i)] = unit_links[u32(other)];
	}
	for (int32_t i = 0; i < self.count(); ++i) self.entry(i).link_entry_at(c, depth);
	for (int32_t i = 0; i < self.count(); ++i) direct_at<civilopedia_entry_sort_allowed>(c, depth, self.entry(i));
	civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
	const Surface surface = self.hit_surface();
	const auto screen_w = civ3::the_scenario(c).screen_width().get();
	const auto screen_h = civ3::the_scenario(c).screen_height().get();
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface, u32(screen_w), u32(screen_h),
		8, 1, 0, 0);
	civ3::direct_at<civ3::engine::surface_fill>(c, depth, surface, 0, 0,
		u32(civ3::the_scenario(c).screen_width().get()), u32(civ3::the_scenario(c).screen_height().get()), 0xff);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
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
