// The diplomacy screen's pictures and names (civ3/include/civ3/ui/diplomacy_window.h).

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/surface.h"
#include "civ3/ui/source_literals.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/override.h"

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

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_read_field_pooled);
CIV3_HAND_WRITTEN(text_close);

namespace civ3::ui {

void diplomacy_form_load_art(rc::Cpu& c, DiplomacyForm self) {
	// The pictures' surface, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x2dc;
	const Surface surface = Frame(c).local<Surface>(0x2c4);
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true).addr;
	};
	// A picture read where the scenario resolves it to another path than
	// the one kept.
	const auto read = [&](uint32_t name, DiplomacyForm::Path kept) {
		const uint32_t path = resolve(name), last = self.paths()[kept].addr;
		if (crt::same_ignoring_case(c, path, last)) return false;
		Bytes(c, last).strcpy(Bytes(c, path));
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, surface.addr), path, 0, 0, 0x100, 2);
		return true;
	};
	const auto cut = [&](Sprite sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, civ3::Sprite(c, sprite.addr),
			civ3::Surface(c, surface.addr), static_cast<int32_t>(x), static_cast<int32_t>(y),
			static_cast<int32_t>(w), static_cast<int32_t>(h), 1, 1);
	};
	const auto done = [&] { civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface.addr)); };
	const auto surface_width = [&] {
		const JglSurface jgl(c, surface.jgl_surface());
		return jgl ? jgl.width_at(c, depth) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl(c, surface.jgl_surface());
		return jgl ? jgl.height_at(c, depth) : 0;
	};
	// A sprite of the whole picture, its height asked first.
	const auto whole = [&](uint32_t name, DiplomacyForm::Path kept, Sprite sprite) {
		if (!read(name, kept)) return;
		const uint32_t h = surface_height(), w = surface_width();
		cut(sprite, 0, 0, w, h);
		done();
	};
	const auto arrow = [&](uint32_t name, DiplomacyForm::Path kept, Sprite sprite) {
		if (!read(name, kept)) return;
		cut(sprite, 0, 0, 0x1a, 0x18);
		done();
	};
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface.addr));
	whole(::source_literals::str_art_diplomacy_talk_offer.ptr().addr, DiplomacyForm::talk_art_path, self.talk_art());
	whole(::source_literals::str_art_diplomacy_consider.ptr().addr, DiplomacyForm::proposal_art_path, self.proposal_art());
	whole(::source_literals::str_art_diplomacy_counter.ptr().addr, DiplomacyForm::trade_art_path, self.trade_art());
	arrow(::source_literals::str_art_diplomacy_up_arrow.ptr().addr, DiplomacyForm::up_arrow_path, self.up_arrow());
	arrow(::source_literals::str_art_diplomacy_down_arrow.ptr().addr, DiplomacyForm::down_arrow_path, self.down_arrow());
	whole(::source_literals::str_art_diplomacy_mp_counter.ptr().addr, DiplomacyForm::person_art_path, self.person_art());
	if (read(::source_literals::str_art_diplomacy_icons.ptr().addr, DiplomacyForm::icons_path)) {
		// Each category's two icons: the large in the picture's first
		// column, the small in a column of their own.
		for (uint32_t k = 0; k < 11; ++k) {
			cut(self.expanded_icons()[k], 0, 0x27 * k, 0x25, 0x25);
			cut(self.icons()[k], 0xe6, 0x13 * k, 0x12, 0x12);
		}
		done();
	}
	whole(::source_literals::str_art_diplomacy_box.ptr().addr, DiplomacyForm::advice_box_path, self.advice_box());
	// The names, each section of Text\diplomacy.txt until one is missing:
	// the AI's moods, the categories, and the items of those whose items
	// have names of their own (one name for all of the players' three).
	const uint32_t words = resolve(::civ3::source_literals::str_diplomacy_file.ptr().addr);
	Bytes(c, self.paths()[DiplomacyForm::words_path].addr).strcpy(Bytes(c, words));
	const auto open = [&](uint32_t section) { return static_cast<uint32_t>(civ3::direct_at<civ3::engine::text_open>(c, depth, words,
		section)) == 0; };
	const auto name = [&] {
		civ3::direct_at<civ3::engine::text_read_line>(c, depth);
		return civ3::direct_at<civ3::engine::text_read_field_pooled>(c, depth).addr;
	};
	// A list made anew of `count` items, each with its line's name, or all
	// with one line's.
	const auto list = [&](auto items, uint32_t count, bool one) {
		if (items.get()) direct_at<crt::operator_delete>(c, depth, gaddr<void>(items.get()));
		items.set(direct_at<crt::operator_new>(c, depth, count * static_cast<uint32_t>(sizeof(TradableItemLayout))).addr);
		if (one) {
			const uint32_t shared = name();
			for (uint32_t k = 0; k < count; ++k) items[k].label().set(shared);
		} else {
			for (uint32_t k = 0; k < count; ++k) items[k].label().set(name());
		}
	};
	const auto names = [&] {
		if (!open(::source_literals::str_anger_at_levels.ptr().addr)) return;
		for (uint32_t k = 0; k < 5; ++k) self.moods()[k].set(name());
		if (!open(::source_literals::str_headings.ptr().addr)) return;
		list(self.categories(), 11, false);
		if (!open(::source_literals::str_agreements.ptr().addr)) return;
		list(self.items()[0], 3, false);
		if (!open(::source_literals::str_alliances.ptr().addr)) return;
		list(self.items()[1], 32, true);
		if (!open(::source_literals::str_embargoes.ptr().addr)) return;
		list(self.items()[2], 32, true);
		if (!open(::source_literals::str_maps.ptr().addr)) return;
		list(self.items()[3], 2, false);
		if (!open(::source_literals::str_communications.ptr().addr)) return;
		list(self.items()[4], 32, true);
		if (!open(::source_literals::str_gold.ptr().addr)) return;
		list(self.items()[7], 2, false);
		civ3::direct_at<civ3::engine::text_close>(c, depth);
	};
	names();
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface.addr));
}

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_load_art, civ3::ui::diplomacy_form_load_art);
