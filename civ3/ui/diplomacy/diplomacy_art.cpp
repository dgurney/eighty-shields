// The diplomacy screen's pictures and names (civ3/include/civ3/ui/diplomacy_window.h).

#include "civ3/guest/frame.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/source_literals.h"
#include "civ3/engine/text.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"

namespace {
namespace source_literals {

CIV3_STRING(str_agreements, "AGREEMENTS");
CIV3_STRING(str_alliances, "ALLIANCES");
CIV3_STRING(str_anger_at_levels, "ANGER_AT_LEVELS");
CIV3_STRING(str_art_diplomacy_box, "art\\Advisors\\diplowinbox.pcx");
CIV3_STRING(str_art_diplomacy_consider, "Art\\Diplomacy\\consider.pcx");
CIV3_STRING(str_art_diplomacy_counter, "Art\\Diplomacy\\counter.pcx");
CIV3_STRING(str_art_diplomacy_down_arrow, "Art\\Diplomacy\\downarrow.pcx");
CIV3_STRING(str_art_diplomacy_icons, "Art\\Diplomacy\\diplo_icons.pcx");
CIV3_STRING(str_art_diplomacy_mp_counter, "Art\\Diplomacy\\MPcounter.pcx");
CIV3_STRING(str_art_diplomacy_talk_offer, "Art\\Diplomacy\\talk_offer.pcx");
CIV3_STRING(str_art_diplomacy_up_arrow, "Art\\Diplomacy\\uparrow.pcx");
CIV3_STRING(str_communications, "COMMUNICATIONS");
CIV3_STRING(str_embargoes, "EMBARGOES");
CIV3_STRING(str_gold, "GOLD");
CIV3_STRING(str_headings, "HEADINGS");
CIV3_STRING(str_maps, "MAPS");

} // namespace source_literals
} // namespace

#include "civ3/ui/diplomacy_window.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"

namespace civ3::ui {

void diplomacy_form_load_art(DiplomacyForm self) {
	// The pictures' surface, where the original's frame has it; the calls go
	// below it.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	const auto resolve = [&](gaddr<const char> name) {
		return paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
	};
	// A picture read where the scenario resolves it to another path than
	// the one kept.
	const auto read = [&](gaddr<const char> name, DiplomacyForm::Path kept) {
		const gaddr<char> path = resolve(name), last = self.paths()[kept].ptr();
		if (crt::same_ignoring_case(path, last)) return false;
		self.paths()[kept].assign(cstr::view(chars(path)));
		civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 2);
		return true;
	};
	const auto cut = [&](Sprite sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		civ3::engine::sprite_from_surface(sprite, surface, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w), static_cast<int32_t>(h), 1, 1);
	};
	const auto done = [&] { civ3::engine::surface_release(surface); };
	const auto surface_width = [&] {
		const JglSurface jgl(surface.jgl_surface());
		return jgl ? jgl.width() : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl(surface.jgl_surface());
		return jgl ? jgl.height() : 0;
	};
	// A sprite of the whole picture, its height asked first.
	const auto whole = [&](gaddr<const char> name, DiplomacyForm::Path kept, Sprite sprite) {
		if (!read(name, kept)) return;
		const uint32_t h = surface_height(), w = surface_width();
		cut(sprite, 0, 0, w, h);
		done();
	};
	const auto arrow = [&](gaddr<const char> name, DiplomacyForm::Path kept, Sprite sprite) {
		if (!read(name, kept)) return;
		cut(sprite, 0, 0, 0x1a, 0x18);
		done();
	};
	civ3::engine::surface_construct(surface);
	whole(::source_literals::str_art_diplomacy_talk_offer.ptr(), DiplomacyForm::talk_art_path, self.talk_art());
	whole(::source_literals::str_art_diplomacy_consider.ptr(), DiplomacyForm::proposal_art_path, self.proposal_art());
	whole(::source_literals::str_art_diplomacy_counter.ptr(), DiplomacyForm::trade_art_path, self.trade_art());
	arrow(::source_literals::str_art_diplomacy_up_arrow.ptr(), DiplomacyForm::up_arrow_path, self.up_arrow());
	arrow(::source_literals::str_art_diplomacy_down_arrow.ptr(), DiplomacyForm::down_arrow_path, self.down_arrow());
	whole(::source_literals::str_art_diplomacy_mp_counter.ptr(), DiplomacyForm::person_art_path, self.person_art());
	if (read(::source_literals::str_art_diplomacy_icons.ptr(), DiplomacyForm::icons_path)) {
		// Each category's two icons: the large in the picture's first
		// column, the small in a column of their own.
		for (uint32_t k = 0; k < 11; ++k) {
			cut(self.expanded_icons()[k], 0, 0x27 * k, 0x25, 0x25);
			cut(self.icons()[k], 0xe6, 0x13 * k, 0x12, 0x12);
		}
		done();
	}
	whole(::source_literals::str_art_diplomacy_box.ptr(), DiplomacyForm::advice_box_path, self.advice_box());
	// The names, each section of Text\diplomacy.txt until one is missing:
	// the AI's moods, the categories, and the items of those whose items
	// have names of their own (one name for all of the players' three).
	const gaddr<char> words = resolve(::civ3::source_literals::str_diplomacy_file.ptr());
	self.paths()[DiplomacyForm::words_path].assign(cstr::view(chars(words)));
	const auto open = [&](gaddr<const char> section) { return static_cast<uint32_t>(civ3::engine::text_open(words, section)) == 0; };
	const auto name = [&] {
		civ3::engine::text_read_line();
		return civ3::engine::text_read_field_pooled();
	};
	// A list made anew of `count` items, each with its line's name, or all
	// with one line's.
	const auto list = [&](auto items, uint32_t count, bool one) {
		if (items.get()) crt::operator_delete(items.get());
		items.set(crt::operator_new(count * static_cast<uint32_t>(sizeof(TradableItemLayout))).as<TradableItem>());
		if (one) {
			const gaddr<char> shared = name();
			for (uint32_t k = 0; k < count; ++k) items[k].label().set(shared.as<int8_t>());
		} else {
			for (uint32_t k = 0; k < count; ++k) items[k].label().set(name().as<int8_t>());
		}
	};
	const auto names = [&] {
		if (!open(::source_literals::str_anger_at_levels.ptr())) return;
		for (uint32_t k = 0; k < 5; ++k) self.moods()[k].set(name().as<int8_t>());
		if (!open(::source_literals::str_headings.ptr())) return;
		list(self.categories(), 11, false);
		if (!open(::source_literals::str_agreements.ptr())) return;
		list(self.items()[0], 3, false);
		if (!open(::source_literals::str_alliances.ptr())) return;
		list(self.items()[1], 32, true);
		if (!open(::source_literals::str_embargoes.ptr())) return;
		list(self.items()[2], 32, true);
		if (!open(::source_literals::str_maps.ptr())) return;
		list(self.items()[3], 2, false);
		if (!open(::source_literals::str_communications.ptr())) return;
		list(self.items()[4], 32, true);
		if (!open(::source_literals::str_gold.ptr())) return;
		list(self.items()[7], 2, false);
		civ3::engine::text_close();
	};
	names();
	civ3::engine::surface_destruct(surface);
}

} // namespace civ3::ui

