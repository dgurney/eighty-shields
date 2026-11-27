// The tech tree (civ3/include/civ3/ui/advisor_tree.h).

#include "platform/lifetime.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/image_strings.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/received.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/biq/era.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/game/unit_state.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/game/audio.h"
#include "civ3/guest/code.h"
#include "civ3/ui/native/screen_statics.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/advisor_tree.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/paths.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/popup.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(str_art_non_required, char[260], "art\\Advisors\\non_required.pcx");
CIV3_LITERAL(str_art_non_required_shadow, char[260], "art\\Advisors\\non_required_shadow.pcx");
CIV3_LITERAL(str_art_science_nav, char[260], "art\\tech chooser\\scienceNAV.pcx");
CIV3_LITERAL(str_art_tech_boxes, char[260], "art\\Advisors\\techboxes.pcx");
CIV3_STRING(str_tech_already_learned, "TECH_ALREADY_LEARNED");
CIV3_STRING(str_tech_already_learned_stealing, "TECH_ALREADY_LEARNED_STEALING");
CIV3_STRING(str_tech_button_labels, "TECH_BUTTON_LABELS");
CIV3_STRING(str_tech_debug_player, "%d:<%s> ");
CIV3_STRING(str_tech_has_not_learned, "TECH_HAS_NOT_LEARNED");
CIV3_STRING(str_tech_must_select_for_research, "TECH_MUST_SELECT_FOR_RESEARCH");
CIV3_STRING(str_tech_must_select_for_stealing, "TECH_MUST_SELECT_FOR_STEALING");
CIV3_STRING(str_tech_theft_confirmation, "TECH_THEFT_CONFIRMATION");

} // namespace source_literals
} // namespace

#include "platform/input.h"
#include "civ3/net/layer.h"
#include "platform/timer.h"
#include "civ3/crt/format.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisor_tree.h"

#include "civ3/engine/flc.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"

#include <charconv>
#include <cstring>


namespace civ3::ui {

namespace {

enum TreeFont : uint32_t { title_font, era_font, research_font, flagged_research_font, flagged_font, tech_font, heading_font };

CIV3_GLOBAL(explosion_filter, explosion_shade_tables, gaddr<uint8_t>);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A game's slots of the form that says which advisor it is, and its
// surface's jgl surface, whose slots give its sizes and colours.
// The global advisors' window's surface and two strings of its own: the
// leader's name and the country's, set when it opens [guess].

Player shown(rc::Cpu& c, TechTree self) { return player(c, self.player().get()); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

// The debug bit, which a network game ignores (and clears, where it asks
// again).
bool debugging(rc::Cpu& c) { return !multiplayer(c) && (the_game(c).debug_bits() & 4) == 4; }

Bytes string_end(Bytes text) {
	uint32_t n = 0;
	while (text.at<uint8_t>(n)) ++n;
	return text + n;
}

void append(rc::Cpu& c, gaddr<char> to, const char* s) { string_end(Bytes(c, to)).strcpy(s); }
void append_guest(rc::Cpu& c, gaddr<char> to, gaddr<char> from) { string_end(Bytes(c, to)).strcpy(Bytes(c, from)); }

// Each byte is read before its write, even if the strings overlap.
void copy_string(rc::Cpu& c, gaddr<char> to, gaddr<char> from) {
	const Bytes source(c, from), target(c, to);
	for (uint32_t k = 0;; ++k) {
		const uint8_t b = source.at<uint8_t>(k);
		target.at<uint8_t>(k) = b;
		if (!b) return;
	}
}

uint32_t length(rc::Cpu& c, gaddr<const char> s) { return static_cast<uint32_t>(Bytes(c, s).str().size()); }

// _stricmp's in the C locale, which the game never leaves: whether they differ.
bool differ_ignoring_case(rc::Cpu& c, gaddr<char> a, gaddr<char> b) {
	const auto lower = [](uint8_t ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<uint8_t>(ch + 0x20) : ch; };
	for (uint32_t k = 0;; ++k) {
		const uint8_t x = Bytes(c, a).at<uint8_t>(k), y = Bytes(c, b).at<uint8_t>(k);
		if (lower(x) != lower(y)) return true;
		if (!x) return false;
	}
}

// A picture's path, if it isn't the one read last into the buffer at `last`.
gaddr<char> changed_path(rc::Cpu& c, uint32_t depth, gaddr<const char> name, Text<0x104> last) {
	const gaddr<char> path = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
		the_scenario(c), name, true);
	if (!differ_ignoring_case(c, path, last.ptr())) return nullptr;
	copy_string(c, last.ptr(), path);
	return path;
}

// The label of the era before or after the one shown: a
// label of the game's, a space and the name.
void label_button(rc::Cpu& c, TechTree self, Button button, int32_t era_step) {
	const gaddr<const char> label = text_labels(c)[0x318 / sizeof(uint32_t)].get();
	const gaddr<char> text = civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::the_text_buffer(c), label);
	civ3::temp_str(c).bytes()[0] = 0;
	append_guest(c, civ3::temp_str(c).ptr(), text);
	append(c, civ3::temp_str(c).ptr(), " ");
	append_guest(c, civ3::temp_str(c).ptr(), the_scenario(c).eras()[self.era().get() + u32(era_step)].name().ptr());
	direct<button_set_text>(c, button.control(), temp_str(c).ptr().as<const char>());
	button.control().form().window().refresh(c);
}

// The era buttons' labels: the previous era's, the next's.
void label_back(rc::Cpu& c, TechTree self) { label_button(c, self, self.era_buttons()[0], -1); }
void label_next(rc::Cpu& c, TechTree self) { label_button(c, self, self.era_buttons()[1], 1); }

// A player's leader's title, by government and gender.
void leader_title_param(rc::Cpu& c, uint32_t index, Player p) {
	const uint32_t gender = static_cast<uint32_t>(civ3::direct<civ3::players::leader_gender>(c, p));
	const gaddr<char> title = civ3::direct<civ3::biq::government::leader_title>(c, leader_titles(c).ptr(),
		p.government(), static_cast<int32_t>(gender));
	civ3::direct<civ3::engine::text_param_string>(c, index, title, -1, -1);
}

// The popup's picture: the tech's icon, which it also keeps where it has no
// list [guess].
void popup_icon(rc::Cpu& c, uint32_t depth, Popup popup, gaddr<Sprite> icon) {
	const Popup form = popup;
	const ChoiceGrid grid = form.choices_storage().grid();
	form.unknown_13d8() = grid.pictures().count() ? gaddr<Sprite>(nullptr) : icon;
	direct_at<popup_picture_set>(c, depth, grid, icon, gaddr<const char>(nullptr), 0);
}

gaddr<Sprite> tech_icon(rc::Cpu&, TechTree self, int32_t tech) { return self.icons().get().plus(static_cast<int32_t>(tech)); }

// The goals emptied, and the rows' marks of them.
void clear_goals(rc::Cpu& c, TechTree self) {
	const TechTree tree = self;
	const Ring ring(c, tree.ring().get());
	tree.queued() = 0;
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 1;
	const auto n = the_scenario(c).tech_count().get();
	for (int32_t k = 0; k < n; ++k) tree.rows()[u32(k)].goal() = 0;
}

// What its era's buttons need after the era changed.
void era_changed(rc::Cpu& c, TechTree self) {
	civ3::direct<civ3::ui::tech_tree_sync_rows>(c, self);
	civ3::direct<civ3::ui::window_refresh>(c, civ3::the_advisors(c).form());
}

void step_labels(rc::Cpu& c, TechTree self) {
	if (self.era().get()) label_back(c, self);
	if (static_cast<int32_t>(self.era().get()) < 3) label_next(c, self);
}

} // namespace

// The original's frame: the surface at 0x2c4 below its entry esp.


void tech_tree_load_art(rc::Cpu& c, TechTree tree) {
	constexpr uint32_t depth = 0x2dc;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	const auto read = [&](gaddr<const char> path) { civ3::direct_at<civ3::engine::pcx_read>(c, depth,
		surface, path, civ3::Palette::none(c), 0, 0x100, 2); };
	const auto cut = [&](Sprite sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a) {
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, sprite,
			surface, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w),
			static_cast<int32_t>(h), 1, a);
	};
	const auto done = [&] { civ3::direct_at<civ3::engine::surface_release>(c, depth, surface); };
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	if (const gaddr<char> path = changed_path(c, depth, ::source_literals::str_art_science_nav.ptr(), tree.art_paths()[0])) {
		read(path);
		for (uint32_t k = 0; k < 3; ++k) cut(tree.nav_sprites()[k], 1, 1 + k * 0x22, 0x80, 0x21, 1);
		cut(tree.nav_sprites()[3], 1, 0x67, 0x2c, 9, 1);
		cut(tree.nav_sprites()[4], 0x2e, 0x67, 0x2c, 9, 1);
		done();
	}
	if (const gaddr<char> path = changed_path(c, depth, ::source_literals::str_art_tech_boxes.ptr(), tree.art_paths()[1])) {
		read(path);
		// Four eras, of four kinds of box, each in four states.
		for (uint32_t era = 0; era < 4; ++era) {
			const uint32_t y = 0x54 + era * 0x165;
			for (uint32_t kind = 0; kind < 4; ++kind) {
				const uint32_t at = era + kind * 4, x = 1 + kind * 0xbd;
				cut(tree.boxes()[at], x, y - 0x53, 0xbd, 0x53, 1);
				cut(tree.boxes()[at + 16], x, y, 0xbd, 0x53, 1);
				cut(tree.boxes()[at + 32], x, y + 0x53, 0xbd, 0x6b, 1);
				cut(tree.boxes()[at + 48], x, y + 0xbe, 0xbd, 0x53, 1);
			}
		}
		done();
	}
	if (const gaddr<char> path = changed_path(c, depth, ::source_literals::str_art_non_required.ptr(), tree.art_paths()[2])) {
		read(path);
		cut(tree.nav_sprites()[5], 1, 1, 0x1a, 0x1a, 0);
		done();
	}
	if (const gaddr<char> path = changed_path(c, depth, ::source_literals::str_art_non_required_shadow.ptr(), tree.art_paths()[3])) {
		read(path);
		const engine::WindowSurface picture = civ3::cast<civ3::engine::WindowSurface>(c, surface.jgl_surface().get());
		const uint32_t h = picture ? picture.height_at(c, depth) : 0;
		const uint32_t w = surface.jgl_surface().get() ? civ3::cast<civ3::engine::WindowSurface>(c, surface.jgl_surface().get()).width_at(c, depth) : 0;
		cut(tree.nav_sprites()[6], 1, 1, w - 1, h - 1, 0);
		done();
	}
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void tech_tree_build(rc::Cpu& c, TechTree tree) {
	constexpr uint32_t depth = 0x2dc;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	if (const gaddr<TechRow> rows = tree.rows().get()) {
		civ3::direct_at<civ3::crt::operator_delete>(c, depth, rows);
		tree.rows().set(0);
	}
	const auto techs = [&] { return the_scenario(c).tech_count().get(); };
	if (const int32_t n = techs()) {
		const gaddr<void> rows = civ3::direct_at<civ3::crt::operator_new>(c, depth, u32(n) * sizeof(TechRowLayout));
		if (rows) {
			for (int32_t k = 0; k < n; ++k) {
				const TechRow row = TechRow(c, rows.as<TechRow>().plus(k));
				row.off_chart() = 1;
				row.hovered() = 0;
				row.goal() = 0;
				row.units() = 0;
				row.order() = -1;
				row.player() = ~0u;
				row.rows().set(nullptr);
				row.tech() = ~0u;
			}
		}
		tree.rows().set(rows.as<TechRow>());
	}
	civ3::direct_at<civ3::ui::tech_tree_count_rows>(c, depth, tree);
	if (const Sprite icons = *tree.icons()) {
		icons.delete_vector_at(c, depth, 3);
		tree.icons().set(nullptr);
	}
	if (const int32_t n = techs()) {
		const gaddr<void> block = civ3::direct_at<civ3::crt::operator_new>(c, depth, u32(n) * Sprite::size + civ3::SpriteArray::header_size);
		gaddr<Sprite> icons = nullptr;
		if (block) {
			// The array's count, before its sprites, for its vector delete.
			deref(c, block.as<uint32_t>()) = u32(n);
			icons = (block.as<uint8_t>() + civ3::SpriteArray::header_size).as<Sprite>();
			civ3::direct_at<civ3::crt::eh_vector_constructor_iterator>(c, depth, icons, Sprite::size, n,
				::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
		}
		tree.icons().set(icons);
	}
	if (tree.icons().get()) {
		// Each tech's icon, from the file its PediaIcons entry names.
		for (int32_t k = 0; k < techs(); ++k) {
			const gaddr<char> list = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
				the_scenario(c), ::civ3::source_literals::str_pedia_icons.ptr(), true);
			const gaddr<char> entry = the_scenario(c).techs()[u32(k)].civilopedia().ptr();
			if (!civ3::direct_at<civ3::engine::text_open>(c, depth, list, entry)) {
				const gaddr<char> line = civ3::direct_at<civ3::engine::text_read_line>(c, depth);
				const gaddr<char> path = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
					the_scenario(c), line, true);
				civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, path, civ3::Palette::none(c), 0, 0x100, 2);
				civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth,
					tree.icons()[u32(k)], surface, 0, 0, 0x20,
					0x20, 1, 1);
			} else {
				const gaddr<char> file = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
					the_scenario(c), ::civ3::source_literals::str_pedia_icons.ptr(), true);
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, file, -1, -1);
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1,
					the_scenario(c).techs()[u32(k)].civilopedia().ptr(), -1, -1);
				civ3::direct_at<civ3::ui::error_message>(c, depth,
					::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
			}
		}
		civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	}
	civ3::direct_at<civ3::ui::tech_tree_load_art>(c, depth, tree);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void tech_tree_read_labels(rc::Cpu& c, TechTree tree) {
	constexpr uint32_t depth = 0x234;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	if (const gaddr<char> path = changed_path(c, depth, ::civ3::image_strings::tech_labels_file(c).get(), tree.art_paths()[4])) {
		civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
		civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, path,
			::source_literals::str_tech_button_labels.ptr());
		for (uint32_t k = 0; k < 4; ++k) {
			const gaddr<char> line = civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth,
				reader);
			civ3::direct_at<civ3::crt::strncpy_msvc>(c, depth, tree.labels()[k].ptr(), line, 0x103);
			tree.labels()[k].bytes()[0x103] = 0;
		}
		civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
	}
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
}

void tech_tree_make_buttons(rc::Cpu& c, TechTree tree) {
	const TechTree self = tree;
	static constexpr struct { uint32_t x, y; } places[2] = {{0xe5, 0x2d8}, {0x2a0, 0x2d8}};
	for (uint32_t k = 0; k < 2; ++k) {
		const Button button = tree.era_buttons()[k];
		const Sprite size = tree.nav_sprites()[k];
		direct<button_create>(c, button, tree.labels()[k * 2].ptr().as<const char>(),
			static_cast<int32_t>(k), static_cast<int32_t>(places[k].x), static_cast<int32_t>(places[k].y),
			size.width().get(), size.height().get(), self.ptr(), 0u);
		for (uint32_t i = 0; i < 3; ++i) button.images()[i] = tree.nav_sprites()[i];
		direct<engine::surface_set_font>(c, button.control().form().surface(),
			*tree.fonts()[title_font], DrawingFont::none(c), DrawingFont::none(c), DrawingFont::none(c));
		button.control().form().window().refresh(c);
		direct<button_set_tooltip>(c, button, tree.labels()[k * 2 + 1].ptr().as<const char>());
		button.control().form().window().close(c);
	}
	const Button close = tree.close();
	direct<button_create>(c, close, gaddr<const char>(nullptr), 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t i = 0; i < 3; ++i) close.images()[i] = advisor_close_sprites(c)[i];
	const gaddr<const char> label = text_labels(c)[0x6f0 / sizeof(uint32_t)].get();
	civ3::temp_str(c).bytes()[0] = 0;
	append_guest(c, civ3::temp_str(c).ptr(), civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::the_text_buffer(c), label));
	civ3::direct<civ3::ui::button_set_tooltip>(c, close, civ3::temp_str(c).ptr());
	close.control().form().window().close(c);
}

bool tech_tree_can_close(rc::Cpu& c, TechTree tree) {
	const Popup popup(c, civ3::direct<civ3::ui::get_popup_form>(c));
	civ3::direct<civ3::engine::tooltip_hide>(c);
	const auto thief = [&] { return tree.thief().get(); };
	const auto ring = [&] { return Ring(c, tree.ring().get()); };
	const auto all_known = [&](Player p) { return p.tech_count() >= the_scenario(c).dated_tech_count().get(); };
	bool ask = false;
	if (!multiplayer(c)) {
		if (thief() != -1) {
			ask = !tree.stole().get() && !all_known(player(c, u32(thief())));
		} else if (ring().count() == 0 && !all_known(shown(c, tree))) {
			ask = static_cast<uint32_t>(civ3::direct<civ3::players::research_income>(c, shown(c, tree))) != 0;
		}
	}
	if (ask) {
		const auto flags = [&] { return multiplayer(c) ? 0x4000u : 0u; };
		gaddr<const char> key;
		if (thief() == -1) {
			const Player me = shown(c, tree);
			leader_title_param(c, 0, me);
			const gaddr<char> era = civ3::direct<civ3::biq::researcher_name>(c, the_scenario(c),
				u32(me.era()));
			civ3::direct<civ3::engine::text_param_string>(c, 1, era, -1, -1);
			key = ::source_literals::str_tech_must_select_for_research.ptr();
		} else {
			leader_title_param(c, 0, player(c, u32(thief())));
			civ3::direct<civ3::engine::text_param_string>(c, 1, tree.target_city()->name().ptr(), -1, -1);
			key = ::source_literals::str_tech_must_select_for_stealing.ptr();
		}
		civ3::direct<civ3::ui::popup_form_set_text>(c, popup, civ3::script_path(c).ptr(), key, -1, gaddr<const char>(nullptr),
			flags(), gaddr<Window>(nullptr));
		civ3::direct<civ3::ui::popup_show>(c, popup, 0, 0);
		return false;
	}
	if (thief() != -1) {
		tree.shown_player() = ~0u;
		tree.thief() = -1;
		tree.target_city() = nullptr;
		return true;
	}
	// Goals it has come to know are dropped.
	for (int32_t k = 0; k < ring().count(); ++k) {
		const int32_t tech = ring().items()[u32((ring().start() + k) % 256)];
		if (civ3::direct<civ3::players::has_tech>(c, shown(c, tree),
			tech)) {
			ring_remove_at(c, ring(), k);
			--k;
		}
	}
	if (ring().count() != 0) {
		const int32_t first = ring().items()[u32(ring().start() % 256)];
		if (first != shown(c, tree).research())
			civ3::direct<civ3::players::set_research>(c, shown(c, tree), first);
	}
	if (!ring().changed()) return true;
	if (multiplayer(c)) civ3::direct<civ3::ui::mp_send_goals>(c, civ3::the_mp_object(c),
		static_cast<int32_t>(tree.player().get()));
	ring().changed() = 0;
	return true;
}

bool tech_tree_show(rc::Cpu& c, TechTree tree) {
	const Advisor self = tree.as<Advisor>();
	tree.stole() = 0;
	const uint32_t wanted = tree.shown_player().get();
	tree.player() = wanted == ~0u ? static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()) : wanted;
	civ3::direct<civ3::ui::tech_tree_count_rows>(c, tree);
	const Player me = shown(c, tree);
	tree.ring().set(me.research_goals());
	me.research_goals().changed() = 0;
	tree.era() = u32(me.era());
	tech_tree_read_labels(c, tree);
	tech_tree_make_buttons(c, tree);
	step_labels(c, tree);
	civ3::direct<civ3::ui::tech_tree_sync_rows>(c, tree);
	if (static_cast<int32_t>(self.kind(c)) != 6) {
		civ3::direct<civ3::game::play_sound_effect>(c, 0x15);
		tree.advisor().said_at() = platform::timer::milliseconds(c);
		tree.advisor().fading() = 0;
		civ3::direct<civ3::ui::advisor_advice>(c, civ3::the_advisor_words(c),
			static_cast<int32_t>(self.kind(c)));
	}
	return static_cast<int32_t>(self.kind(c)) != 6;
}

void tech_tree_paint(rc::Cpu& c, TechTree tree) {
	const Form self = tree.as<Form>();
	// The rectangles and the two texts, where the original's frame has them.
	constexpr uint32_t depth = 0x24c;

	civ3::storage_t<char[0x104]> text_storage{};
	civ3::storage_t<char[0x104]> entry_storage{};
	const Text<0x104> text = civ3::local_view<char[0x104]>(text_storage), entry = civ3::local_view<char[0x104]>(entry_storage);
	civ3::storage_t<Clip> line_storage{};
	civ3::storage_t<Clip> heading_storage{};
	const Clip line = civ3::local_view<Clip>(line_storage), heading = civ3::local_view<Clip>(heading_storage);
	const Surface surface = self.surface();
	const auto rect = [](Clip area, int32_t top, int32_t bottom) {
		area.left() = 0xf7;
		area.top() = top;
		area.right() = 0x309;
		area.bottom() = bottom;
	};
	const auto font = [&](TreeFont index) {
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
			*tree.fonts()[index], civ3::DrawingFont::none(c), civ3::DrawingFont::none(c),
			civ3::DrawingFont::none(c));
		civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, surface,
			tree.text_colour().get(), ~0u, 2, 2);
	};
	const engine::WindowSurface jgl = civ3::cast<engine::WindowSurface>(c, surface.jgl_surface().get());
	direct_at<engine::form_clear>(c, depth, self, jgl ? jgl.clear_colour_at(c, depth) : 0xff);
	for (int32_t k = 0; k < the_scenario(c).tech_count().get(); ++k)
		if (!tree.rows()[u32(k)].off_chart().get())
			civ3::direct_at<civ3::ui::tech_tree_draw_box>(c, depth, tree, k);
	font(heading_font);
	// The heading, its two names in the language's order, upper case and
	// spread out.
	text.bytes()[0] = 0;
	const gaddr<char> name = civ3::the_advisors(c).tab_names()[5].ptr(), country = civ3::the_advisors(c).tab_names()[6].ptr();
	if (snippet_state::language(c).get() == 4) {
		append(c, text.ptr(), " ");
		append_guest(c, text.ptr(), country);
		append(c, text.ptr(), ":  ");
		append_guest(c, text.ptr(), name);
	} else {
		append_guest(c, text.ptr(), name);
		append(c, text.ptr(), " ");
		append_guest(c, text.ptr(), country);
	}
	for (uint32_t at = 0; const uint8_t ch = text.bytes()[at]; ++at)
		if (ch >= 'a' && ch <= 'z') text.bytes()[at] = static_cast<uint8_t>(ch - 0x20);
	civ3::direct_at<civ3::engine::text_spread>(c, depth, text.ptr(), 0x104, 0x20, 2);
	rect(heading, 0x15, 0x2f);
	const Surface background = the_advisors(c).form().surface();
	const engine::WindowSurface back = civ3::cast<engine::WindowSurface>(c, background.jgl_surface().get());
	const uint32_t back_width = back ? back.width_at(c, depth) : 0;
	civ3::direct_at<civ3::engine::surface_copy_same_area>(c, depth, background,
		surface, 0, 0x15, back_width, 0x1a);
	direct_at<engine::surface_draw_text_in_rect>(c, depth, surface, text.ptr().as<const char>(), heading, static_cast<int32_t>(length(c, text.ptr())));
	// With the debug bit, the players in the game, eight to a line.
	if (debugging(c)) {
		int32_t p = 1;
		uint32_t top = 0x33;
		do {
			rect(line, top, top + 0x1a);
			text.bytes()[0] = 0;
			append(c, text.ptr(), "Players:");
			int32_t listed = 0;
			for (; p < 32; ++p) {
				const Player other = player(c, u32(p));
				if (!(the_game(c).player_bits() & (1u << (other.id() & 31)))) continue;
				if (++listed > 8) break;
				const biq::Civilization civ = the_scenario(c).civilizations()[u32(other.race())];
				const gaddr<const char> noun = civ.get_noun_at(c, depth);
				civ3::crt::format(c, entry.ptr(), ::source_literals::str_tech_debug_player.ptr(), static_cast<int32_t>(u32(p)), civ3::crt::string_arg(c, noun));
				append_guest(c, text.ptr(), entry.ptr());
			}
			font(title_font);
			direct_at<engine::surface_draw_text_in_rect>(c, depth, surface, text.ptr().as<const char>(), line, static_cast<int32_t>(length(c, text.ptr())));
			top += 0x1e;
		} while (p < 32);
	}
	// The era's name, centred on its background.
	font(era_font);
	const gaddr<char> era_name = the_scenario(c).eras()[tree.era().get()].name().ptr();
	const engine::WindowSurface mine = civ3::cast<civ3::engine::WindowSurface>(c, surface.jgl_surface().get());
	const int32_t width = mine ? static_cast<int32_t>(mine.width_at(c, depth)) : 0;
	const uint32_t height = civ3::direct_at<civ3::engine::surface_baseline_height>(c, depth,
		surface);
	const uint32_t text_width = civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
		surface, civ3::gaddr<const char>(era_name));
	const auto half = (width - static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
		surface, civ3::gaddr<const char>(era_name)))) / 2;
	civ3::direct_at<civ3::engine::surface_copy_same_area>(c, depth, background,
		surface, u32(half), 0x2d8, text_width, height * 2);
	direct_at<engine::surface_draw_text_centered>(c, depth, surface, gaddr<const char>(era_name), 0, 0x2d8, 0x400, static_cast<int32_t>(length(c, era_name)));
	const auto show = [&](Button button, bool on) {
		if (on)
			button.control().form().window().open_at(c, depth, 0);
		else
			button.control().form().window().close_at(c, depth);
	};
	show(tree.era_buttons()[1], static_cast<int32_t>(tree.era().get()) < 3);
	show(tree.era_buttons()[0], static_cast<int32_t>(tree.era().get()) > 0);
	show(tree.close(), true);
	if (civ3::direct_at<civ3::engine::window_shown>(c, depth, tree.era_buttons()[0].control().form().window())) {
		const uint32_t x = 0xe5 - u32(tree.nav_sprites()[3].width());
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, tree.nav_sprites()[3],
			surface, x, 0x2e4, civ3::Palette::none(c));
	}
	if (civ3::direct_at<civ3::engine::window_shown>(c, depth, tree.era_buttons()[1].control().form().window()))
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, tree.nav_sprites()[4],
			surface, u32(tree.nav_sprites()[0].width()) + 0x2a0, 0x2e4, civ3::Palette::none(c));
	civ3::direct_at<civ3::ui::advisor_draw>(c, depth, self.as<civ3::Advisor>());
}

int32_t tech_tree_key(rc::Cpu& c, TechTree tree, int32_t character, int32_t key) {
	const auto refresh = [&] {
		era_changed(c, tree);
		return 1;
	};
	if (debugging(c) && (character == '+' || character == '=')) {
		if (u32(tree.thief().get()) != ~0u) return 1;
		clear_goals(c, tree);
		const Player me = shown(c, tree);
		civ3::direct<civ3::players::set_research>(c, me, -1);
		for (int32_t k = 0; k < the_scenario(c).tech_count().get(); ++k) {
			if (tree.rows()[u32(k)].off_chart().get()) continue;
			if (civ3::direct<civ3::players::has_tech>(c, me, k)) continue;
			civ3::direct<civ3::players::unlock_technology>(c, me, k, 0, 1, 1);
		}
		return refresh();
	}
	switch (key) {
	case 0x25: // VK_LEFT
	case 100:  // VK_NUMPAD4
		if (!civ3::direct<civ3::engine::window_shown>(c, tree.era_buttons()[0].control().form().window())) return 1;
		if (!tree.era().get()) return 1;
		break;
	case 0x27: // VK_RIGHT
	case 0x66: // VK_NUMPAD6
		if (!civ3::direct<civ3::engine::window_shown>(c, tree.era_buttons()[1].control().form().window())) return 1;
		if (tree.era().get() == u32(the_scenario(c).era_count())) return 1;
		break;
	default:
		return 0;
	}
	tree.era() = tree.era().get() + (key == 0x25 || key == 100 ? ~0u : 1u);
	step_labels(c, tree);
	return refresh();
}

void tech_tree_click(rc::Cpu& c, TechTree tree, int32_t x, int32_t y) {
	const Advisor self = tree.as<Advisor>();
	// The theft's confirmation, on the stack where the original's frame has it.
	constexpr uint32_t depth = 0x26d0;
	const Popup popup(c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth));
	civ3::direct_at<civ3::ui::advisor_click>(c, depth, self, x, y);
	const auto hit = civ3::direct_at<civ3::ui::tech_tree_hit>(c, depth, tree, x, y);
	if (hit == -1) return;
	civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x1e);
	const uint32_t tech = u32(hit);
	const auto thief_at = [&] { return u32(tree.thief().get()); };
	const auto has = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::players::has_tech>(c, depth,
		shown(c, tree), static_cast<int32_t>(tech))) != 0; };
	const auto flags = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? 0x4000u : 0u; };
	const auto title = [&](Player p) {
		const uint32_t gender = static_cast<uint32_t>(civ3::direct_at<civ3::players::leader_gender>(c, depth, p));
		const gaddr<char> name = civ3::direct_at<civ3::biq::government::leader_title>(c, depth, leader_titles(c).ptr(),
			p.government(), static_cast<int32_t>(gender));
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name, -1, -1);
	};
	const auto refuse = [&](gaddr<const char> key, bool directly) {
		const uint32_t f = flags();
		if (directly)
			civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, popup, civ3::script_path(c).ptr(),
				key, -1, gaddr<const char>(nullptr), f, gaddr<Window>(nullptr));
		else
			popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, -1, 0, f, 0);
		popup_icon(c, depth, popup, tech_icon(c, tree, hit));
		civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
	};
	if (thief_at() == ~0u) {
		if (has()) {
			title(shown(c, tree));
			refuse(::source_literals::str_tech_already_learned.ptr(), true);
			return;
		}
		if (static_cast<int32_t>(tree.era().get()) > shown(c, tree).era()) return;
		if (!(civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10) >> 8 & 0xff)) clear_goals(c, tree);
		tech_row_queue(c, tree.rows()[tech], tree.queued().ptr().as<uint32_t>(), *tree.ring());
		civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::the_advisors(c).form());
		return;
	}
	const auto can = [&] { return static_cast<uint32_t>(civ3::direct_at<civ3::players::can_research>(c, depth,
		player(c, thief_at()), static_cast<int32_t>(tech))) != 0; };
	if (!(can() && has())) {
		const Player thief = player(c, thief_at());
		const bool known = has();
		title(thief);
		if (known) {
			refuse(::source_literals::str_tech_already_learned_stealing.ptr(), false);
			return;
		}
		const Player victim = shown(c, tree);
		direct_at<engine::text_param_string>(c, depth, 1u, direct_at<players::leader_title>(c, depth, victim).as<const char>(), -1, -1);
		direct_at<engine::text_param_string>(c, depth, 2u, direct_at<players::leader_name>(c, depth, victim).as<const char>(), -1, -1);
		refuse(::source_literals::str_tech_has_not_learned.ptr(), false);
		return;
	}
	civ3::storage_t<GamePopup> ask_storage{};
	const GamePopup ask = civ3::local_view<GamePopup>(ask_storage);
	construct_game_popup(c, depth, ask);
	const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
		civ3::the_civilopedia(c), static_cast<int32_t>(tech), 6));
	civ3::direct_at<civ3::engine::text_param_link>(c, depth, 0, the_scenario(c).techs()[tech].name().ptr(),
		static_cast<int32_t>(link));
	title(player(c, thief_at()));
	ask.as<Popup>().set_script_text_at(c, depth, civ3::script_path(c).ptr(), ::source_literals::str_tech_theft_confirmation.ptr(), -1, 0, 0x40, 0);
	popup_icon(c, depth, ask.as<Popup>(), tech_icon(c, tree, hit));
	if (civ3::direct_at<civ3::ui::popup_show>(c, depth, ask.as<civ3::Popup>(), 0, 0) >= 0) {
		const uint32_t index = thief_at();
		tree.stole() = 1;
		if (civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::the_advisors(c).form().window()) &&
		    static_cast<uint8_t>(civ3::direct_at<civ3::ui::advisors_can_close>(c, depth,
			civ3::the_advisors(c)))) {
			::civ3::the_advisors(c).form().window().end_modal_at(c, depth);
			civ3::direct_at<civ3::ui::window_close>(c, depth, civ3::the_advisors(c).form().window());
		}
		const Player thief = player(c, index);
		if (static_cast<uint32_t>(thief.research()) == tech) {
			// The TECH_ACQUIRED popup (0x005625d0) names the civilization
			// from which it stole the advance it was researching.
			thief.tech_acquired_pending().set(1);
			const gaddr<char> noun = civ3::direct_at<civ3::players::civ_noun>(c, depth,
				shown(c, tree));
			copy_string(c, thief.tech_acquired_first_source().ptr(), noun);
			thief.tech_acquired_second_source().bytes()[0] = 0;
			thief.acquired_tech().set(static_cast<int32_t>(tech));
		}
		if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth))
			direct_at<net::unlock_technology>(c, depth, the_mp_object(c), index, tech, 0, 1, 1);
		else
			civ3::direct_at<civ3::players::unlock_technology>(c, depth, thief,
				static_cast<int32_t>(tech), 0, 1, 1);
	}
	destroy_game_popup(c, depth, ask);
}

void tech_tree_right_click(rc::Cpu& c, TechTree tree, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
	const auto hit = civ3::direct<civ3::ui::tech_tree_hit>(c, tree, x, y);
	if (hit == -1) return;
	const uint32_t tech = u32(hit);
	if ((platform::input::asynchronous_key_state(c, 0x10) >> 8 & 0xff) && debugging(c)) {
		const Player me = shown(c, tree);
		if (civ3::direct<civ3::players::has_tech>(c, me,
			static_cast<int32_t>(tech))) return;
		civ3::direct<civ3::players::unlock_technology>(c, me, static_cast<int32_t>(tech), 0,
			1, 1);
		civ3::direct<civ3::ui::window_refresh>(c, civ3::the_advisors(c).form());
		return;
	}
	const uint32_t link = static_cast<uint32_t>(civ3::direct<civ3::ui::civilopedia_link>(c, civ3::the_civilopedia(c),
		static_cast<int32_t>(tech), 6));
	civ3::direct<civ3::ui::civilopedia_show_entry>(c, civ3::the_civilopedia(c),
		static_cast<int32_t>(link), 1);
}

void tech_tree_describe(rc::Cpu& c, TechTree tree, int32_t tech) {
	const Form self = tree.as<Form>();
	// The tip's rectangle, where the original's frame has it.
	constexpr uint32_t depth = 0x78;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const uint32_t index = u32(tech);
	const Text<0x400> tip_text = tree.tip();
	const gaddr<char> tip = tip_text.ptr();
	const TechRow row = [&] { return tree.rows()[index]; }();
	tip_text.bytes()[0] = 0;
	if (row.goal().get()) {
		char digits[12];
		*std::to_chars(digits, digits + sizeof digits - 1, row.order().get()).ptr = 0;
		append(c, tip, digits);
		append(c, tip, ".");
	}
	const biq::Tech record = the_scenario(c).techs()[index];
	append_guest(c, tip, record.name().ptr());
	if (u32(tree.thief().get()) == ~0u && static_cast<uint32_t>(civ3::direct_at<civ3::players::can_research>(c, depth,
		shown(c, tree), static_cast<int32_t>(index)))) {
		const TechRow now = tree.rows()[index];
		if (!now.goal().get() || now.order().get() == 1) {
			append(c, tip, " ");
			append(c, tip, "(");
			civ3::direct_at<civ3::players::research_turns_text>(c, depth, shown(c, tree), tip,
				static_cast<int32_t>(index), true);
			append(c, tip, ")");
		}
	}
	// The box's style, by how many things the tech gives.
	const auto things = tree.rows()[index].units().get();
	const uint32_t style = things <= 1 ? 0 : things <= 3 ? 1 : things == 4 ? 3 : 2;
	static constexpr int32_t room[4] = {0x58, 0x8a, 0x8c, 0xae};
	const auto wide = static_cast<int32_t>(direct_at<engine::surface_text_width>(c, depth, self.surface(), gaddr<const char>(tip)));
	if (wide + 10 <= room[style]) return;
	const uint32_t box = (style << 4) + tree.era().get();
	const int32_t w = tree.boxes()[box].width().get(), h = tree.boxes()[box].height().get();
	const int32_t top = (civ3::the_scenario(c).screen_height().get() - 0x300) / 2 + record.y().get();
	const int32_t left = (civ3::the_scenario(c).screen_width().get() - 0x400) / 2 + record.x().get();
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + w;
	rect.bottom() = top + h;
	civ3::direct_at<civ3::engine::window_show_tip>(c, depth, self.as<civ3::Window>(), tip, rect);
}

void tech_tree_move(rc::Cpu& c, TechTree tree, int32_t x, int32_t y) {
	const Form self = tree.as<Form>();
	civ3::direct<civ3::ui::advisor_mouse_move>(c, self.as<civ3::Advisor>(), x, y);
	const auto hit = civ3::direct<civ3::ui::tech_tree_hit>(c, tree, x, y);
	const auto mark = [&](int32_t tech, uint8_t on) {
		tree.rows()[u32(tech)].hovered() = on;
		civ3::direct<civ3::ui::tech_tree_draw_box>(c, tree, tech);
		direct<engine::window_blit>(c, self);
	};
	if (hit != tree.hovered().get()) {
		civ3::direct<civ3::engine::tooltip_hide>(c);
		if (const int32_t old = tree.hovered().get(); old != -1) mark(old, 0);
		if (hit != -1) {
			if (static_cast<uint32_t>(civ3::direct<civ3::players::can_research>(c, shown(c, tree), hit)) || debugging(c)) {
				civ3::temp_str(c).bytes()[0] = 0;
				append(c, civ3::temp_str(c).ptr(), "SCIENCEADVICETECH");
				char digits[12];
				*std::to_chars(digits, digits + sizeof digits - 1, hit).ptr = 0;
				append(c, civ3::temp_str(c).ptr(), digits);
				tree.advisor().said_at() = platform::timer::milliseconds(c);
				tree.advisor().fading() = 0;
				civ3::direct<civ3::ui::advisor_say_key>(c, civ3::the_advisor_words(c),
					static_cast<int32_t>(self.as<Advisor>().kind(c)), civ3::temp_str(c).ptr());
				civ3::direct<civ3::ui::window_refresh>(c, self);
			}
			tech_tree_describe(c, tree, hit);
			civ3::direct<civ3::game::play_sound_effect>(c, 0xf);
			if (direct<engine::feedback_on>(c)) direct<engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverleftright.ptr());
			mark(hit, 1);
		}
		tree.hovered() = hit;
	}
	civ3::direct<civ3::ui::advisors_hover_tabs>(c, civ3::the_advisors(c), x, y);
}

void ring_remove_at(rc::Cpu&, Ring ring, int32_t index) {
	for (int32_t k = index; k < ring.count(); ++k)
		ring.items()[u32((ring.start() + k) % 256)] = ring.items()[u32((ring.start() + k + 1) % 256)].get();
	ring.changed() = 1;
	ring.count() = ring.count() - 1;
}

void tech_tree_button(rc::Cpu& c, TechTree tree, int32_t id) {
	const Window self = tree.as<Window>();
	if (id == 0x17) {
		self.parent()->window().invoke_button(c, 0);
		return;
	}
	if (id != 0 && id != 1) return;
	civ3::direct<civ3::game::play_sound_effect>(c, 0xc);
	const uint32_t era = tree.era().get();
	if (era != (id == 0 ? 0 : u32(the_scenario(c).era_count()))) {
		tree.era() = id == 0 ? era - 1 : era + 1;
		step_labels(c, tree);
		era_changed(c, tree);
	}
	self.refresh(c);
}

void tech_tree_free(rc::Cpu& c, TechTree tree) {
	if (const Sprite icons = *tree.icons()) {
		icons.delete_vector(c, 3);
		tree.icons().set(0);
	}
	if (const gaddr<TechRow> rows = tree.rows().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, rows);
		tree.rows().set(0);
	}
}

void tech_tree_reset(rc::Cpu& c, TechTree tree) {
	tree.advisor().said_at() = 0;
	tree.advisor().faded_at() = 0;
	tree.advisor().fade() = 0;
	tree.advisor().fading() = 0;
	// RGB555's colours: the original asks jgl's IsRGB565 (slot 0xb4) for
	// each, even black, which answers 0 (jgl/include/jgl/surface.h,
	// SurfaceFormat).
	tree.hover_colour() = 0x80005960;
	tree.text_colour() = 0x80000000;
	tree.colours()[1] = 0x800018a5;
	tree.colours()[3] = 0x800014d2;
	tree.colours()[2] = direct<engine::color_from_rgb>(c, 0x82u, 0x7bu, 0u);
	tree.colours()[4] = direct<engine::color_from_rgb>(c, 0u, 0x73u, 0xb9u);
	static constexpr struct { TreeFont index; uint32_t size, style; } fonts[] = {
	    {title_font, 0xc, 0}, {era_font, 0x18, 0}, {research_font, 0xa, 1}, {flagged_research_font, 0xa, 3},
	    {flagged_font, 0xa, 2}, {tech_font, 0xa, 0}, {heading_font, 0x18, 0}};
	for (const auto& f : fonts) tree.fonts()[f.index] = font_get_at(c, 0, f.size, f.style, 0);
}

void tech_row_queue(rc::Cpu& c, TechRow row, gaddr<uint32_t> order, Ring ring) {
	if (row.goal().get()) return;
	const uint32_t tech = row.tech().get();
	const Player p = player(c, row.player().get());
	if (civ3::direct<civ3::players::has_tech>(c, p,
		static_cast<int32_t>(tech))) return;
	row.goal() = 1;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t need = the_scenario(c).techs()[tech].prerequisites()[k].get();
		if (need != -1) tech_row_queue(c, row.rows()[u32(need)], order, ring);
	}
	ring.items()[u32((ring.start() + ring.count()) % 256)] = static_cast<int32_t>(tech);
	ring.count() = ring.count() + 1;
	ring.changed() = 1;
	Local<uint32_t> queued = deref(c, order);
	const uint32_t next = queued.get() + 1;
	queued = next;
	row.order() = static_cast<int32_t>(next);
}

void mp_send_goals(rc::Cpu& c, MpObject self, int32_t p) {
	// The message, where the original's frame has it. Its kind (0x14) goes out
	// only where the session has others to tell.
	constexpr uint32_t depth = 0x870, sent_depth = 0x860;
	civ3::storage_t<net::GoalsMessage> message_storage{};
	const net::GoalsMessage message = civ3::local_view<net::GoalsMessage>(message_storage);
	const Ring ring = player(c, u32(p)).research_goals();
	direct_at<net::message_make>(c, depth, message.head(), net::GoalsMessage::kind, uint32_t{sizeof(net::GoalsMessageLayout)}, 0u, int32_t{net::to_all});
	message.player() = p;
	message.ring_type() = civ3::globals::ring_vtable;
	message.changed() = 1;
	message.start() = ring.start().get();
	message.count() = ring.count().get();
	civ3::bytes_of(message.items()).copy(civ3::bytes_of(ring.items()), sizeof(RingLayout::items));
	if (self.started()) direct_at<net::message_send>(c, sent_depth, 0, message.head(), 8u);
}

int32_t tech_tree_advisor(rc::Cpu&, TechTree) { return 5; }

// The advisors' base, two arrows (0x12e8), a button (0x2090) and two arrays
// of sprites (7 at 0x27b0 and the techs' 64 at 0x28e4), and its vtables;
// its texts empty, its rows' dwords none, its pointers null.
TechTree tech_tree_construct(rc::Cpu& c, TechTree tree) {
	const Form self = tree.as<Form>();
	construct_advisor_base(c, self.as<Advisor>());
	direct<crt::eh_vector_constructor_iterator>(c, tree.era_buttons().ptr(), Button::size, 2,
	                                            ::civ3::code_of<&civ3::ui::button_construct>(), ::civ3::code_of<&civ3::ui::button_destruct>());
	construct_button(c, tree.close());
	direct<crt::eh_vector_constructor_iterator>(c, tree.nav_sprites().ptr(), Sprite::size, tree.nav_sprites().count,
	                                            ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	direct<crt::eh_vector_constructor_iterator>(c, tree.boxes().ptr(), Sprite::size, tree.boxes().count,
	                                            ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	self.window().vfptr() = CIV3_VTABLE(tech_tree_vtable);
	self.surface().vfptr() = CIV3_VTABLE(tech_tree_part_vtable);
	tree.stole() = 0;
	for (uint32_t k = 0; k < 4; ++k) tree.labels()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 4; ++k) tree.art_paths()[k].bytes()[0] = 0;
	tree.shown_player() = ~0u;
	tree.hover_colour() = ~0u;
	tree.hovered() = -1;
	for (uint32_t k = 0; k < 5; ++k) tree.colours()[k] = ~0u;
	tree.thief() = -1;
	tree.player() = ~0u;
	tree.art_paths()[4].bytes()[0] = 0;
	tree.target_city() = nullptr;
	tree.queued() = 0;
	tree.rows() = nullptr;
	tree.ring() = nullptr;
	tree.icons() = nullptr;
	return tree;
}
void tech_tree_destruct(rc::Cpu& c, TechTree tree) {
	const Form self = tree.as<Form>();
	self.window().vfptr() = CIV3_VTABLE(tech_tree_vtable);
	self.surface().vfptr() = CIV3_VTABLE(tech_tree_part_vtable);
	if (const Ptr<Sprite> icons = tree.icons()) {
		icons->delete_vector(c, 3);
		tree.icons() = nullptr;
	}
	if (const gaddr<TechRow> block = tree.rows().get()) {
		direct<crt::operator_delete>(c, gaddr<void>(block));
		tree.rows() = nullptr;
	}
	direct<crt::eh_vector_destructor_iterator>(c, tree.boxes().ptr(), Sprite::size, tree.boxes().count,
	                                           ::civ3::code_of<&civ3::engine::sprite_destruct>());
	direct<crt::eh_vector_destructor_iterator>(c, tree.nav_sprites().ptr(), Sprite::size, tree.nav_sprites().count,
	                                           ::civ3::code_of<&civ3::engine::sprite_destruct>());
	destruct_button_inline(c, tree.close());
	direct<crt::eh_vector_destructor_iterator>(c, tree.era_buttons().ptr(), Button::size, 2, ::civ3::code_of<&civ3::ui::button_destruct>());
	destruct_advisor_base(c, self.as<Advisor>());
}

TechTree tech_tree_delete(rc::Cpu& c, TechTree tree, uint32_t flags) {
	const TechTree self = tree;
	direct<tech_tree_destruct>(c, tree);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.ptr());
	return tree;
}

TechTree tech_tree_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags) {
	return tech_tree_delete(c, Form::from_surface(surface).as<TechTree>(), flags);
}

Ring player_ring_of(rc::Cpu&, Player player) { return player.research_goals(); }

void tech_tree_sync_rows(rc::Cpu& c, TechTree tree) {
	const auto techs = civ3::the_scenario(c).techs();
	const int32_t count = civ3::the_scenario(c).tech_count();
	for (int32_t t = 0; t < count; ++t) {
		const gaddr<TechRow> rows = tree.rows().get(), row = rows.plus(static_cast<int32_t>(t));
		TechRow(c, row).off_chart() = 1;
		TechRow(c, row).hovered() = 0;
		TechRow(c, row).goal() = 0;
		TechRow(c, row).order() = -1;
		TechRow(c, row).tech() = u32(t);
		TechRow(c, row).player() = tree.player().get();
		TechRow(c, row).rows().set(rows);
		const Player shown = player(c, tree.player().get());
		if (techs[u32(t)].era() == static_cast<int32_t>(tree.era().get()) &&
		    direct<players::tech_reachable>(c, shown, t))
			tree.rows()[u32(t)].off_chart() = 0;
	}
	// The goals, by their order in the player's ring.
	const auto ring = [&] { return Ring(c, tree.ring().get()); };
	if (!ring().count()) return;
	int32_t k = 0;
	for (; k < ring().count(); ++k) {
		const int32_t tech = ring().items()[u32((ring().start() + k) % 256)];
		if (tech < 0 || tech >= count) continue;
		const TechRow row = tree.rows()[u32(tech)];
		row.order() = u32(k + 1);
		row.goal() = 1;
	}
	tree.queued() = u32(k);
}

void tech_tree_count_rows(rc::Cpu& c, TechTree tree) {
	const auto types = civ3::the_scenario(c).unit_types();
	const auto buildings = civ3::the_scenario(c).buildings();
	const auto jobs = civ3::the_scenario(c).worker_jobs();
	for (int32_t t = 0; t < civ3::the_scenario(c).tech_count(); ++t) {
		// What the tech brings: the unit types of their own that the shown
		// player may build, the buildings it allows, the thirteen worker
		// jobs it allows and the buildings it makes obsolete.
		int32_t n = 0;
		for (int32_t u = 0; u < civ3::the_scenario(c).unit_type_count(); ++u) {
			if (types[u32(u)].base_type() != -1) continue;
			const Player shown = player(c, tree.player().get());
			if (direct<players::may_build_unit_type>(c, shown, u, 0) && types[u32(u)].required_tech() == t) ++n;
		}
		const int32_t built = civ3::the_scenario(c).building_count();
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].required_tech() == t) ++n;
		for (uint32_t j = 0; j < 13; ++j)
			if (jobs[j].required_tech() == t) ++n;
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].obsolete_by() == t) ++n;
		tree.rows()[u32(t)].units() = u32(n);
	}
}

int32_t tech_tree_hit(rc::Cpu& c, TechTree tree, int32_t x, int32_t y) {
	const auto techs = civ3::the_scenario(c).techs();
	for (int32_t t = 0; t < civ3::the_scenario(c).tech_count(); ++t) {
		const TechRow row = tree.rows()[u32(t)];
		if (row.off_chart().get()) continue;
		// The box's sprite: by how much the tech brings and the era.
		const auto units = static_cast<int32_t>(row.units().get());
		const int32_t style = units < 2 ? 0 : units < 4 ? 1 : (units == 4) + 2;
		const Sprite box = tree.boxes()[u32(style * 16 + static_cast<int32_t>(tree.era().get()))];
		const int32_t left = techs[u32(t)].x(), top = techs[u32(t)].y();
		if (x < left || x > box.width() + left || y > box.height() + top || y < top) continue;
		const JglSprite jgl = drawing_sprite(c, box);
		const gaddr<uint8_t> pixels = jgl.pixels(c);
		if (!pixels) continue;
		// Over the box where its picture is not transparent (0xff).
		const int32_t px = x - techs[u32(t)].x() - box.origin_x(), py = y - techs[u32(t)].y() - box.origin_y();
		const bool over = px >= 0 && px < static_cast<int32_t>(jgl.width(c)) && py >= 0 &&
		                  py < static_cast<int32_t>(jgl.height(c)) &&
		                  Bytes(c, pixels).at<uint8_t>(jgl.pitch(c) * u32(py) + u32(px)).get() != 0xff;
		jgl.written(c, 1);
		if (over) return t;
	}
	return -1;
}

void tech_tree_draw_icon(rc::Cpu& c, TechTree tree, Sprite sprite, UiRect place, int32_t slot, int32_t tech,
                         bool crossed) {
	constexpr uint32_t depth = 0xc;
	// Four to a line in a box of four, else three.
	const int32_t per_line = tree.rows()[u32(tech)].units().get() == 4 ? 4 : 3;
	const int32_t x = (slot % per_line) * 0x20 + place.left().get() + slot + 0x32;
	const int32_t y = (slot / per_line + 1) * 0x20 + place.top().get();
	const Surface surface = tree.form().surface();
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, sprite, surface, u32(x),
		u32(y), civ3::Palette::none(c));
	if (!crossed) return;
	// Red, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4) for each
	// line, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	constexpr uint32_t red = 0x80007c00u;
	civ3::direct_at<civ3::engine::surface_draw_line>(c, depth + 4, surface, u32(x), u32(y),
		u32(x + 0x1f), u32(y + 0x1f), red);
	civ3::direct_at<civ3::engine::surface_draw_line>(c, depth + 4, surface, u32(x), u32(y + 0x1f),
		u32(x + 0x1f), u32(y), red);
}

void tech_tree_draw_icons(rc::Cpu& c, TechTree tree, int32_t tech, UiRect place) {
	const TechTree self = tree;
	// The surface a unit's own picture is read into, where the original's
	// frame has it; the calls go below its frame.
	constexpr uint32_t depth = 0x2e4;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	const Surface target = self ? tree.form().surface() : Surface::none(c);
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, tree.icons()[u32(tech)],
		target, u32(place.left().get() + 0xc), u32(place.top().get() + 0x20),
		civ3::Palette::none(c));
	int32_t slot = 0;
	const auto room = [&] { return slot < tree.rows()[u32(tech)].units().get() && slot < 6; };
	const auto icon = [&](Sprite sprite, bool crossed) {
		direct_at<tech_tree_draw_icon>(c, depth, tree, sprite, place, slot, tech, crossed);
		++slot;
	};
	const auto types = civ3::the_scenario(c).unit_types();
	const auto buildings = civ3::the_scenario(c).buildings();
	// The units of their own that the shown player may build: their
	// Civilopedia entry's own picture, else their icon.
	for (int32_t u = 0; u < civ3::the_scenario(c).unit_type_count(); ++u) {
		if (!room()) break;
		if (types[u32(u)].base_type() != -1) continue;
		if (!static_cast<uint8_t>(civ3::direct_at<civ3::players::may_build_unit_type>(c, depth,
			shown(c, tree), u, 0))) continue;
		if (types[u32(u)].required_tech() != tech) continue;
		const auto picture = [&] {
			const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
				civ3::the_civilopedia(c), u, 9));
			const CivilopediaEntry entry = the_civilopedia(c).entry(static_cast<int32_t>(link));
			return civ3::direct_at<civ3::ui::civilopedia_entry_small_picture>(c, depth,
				entry);
		};
		if (!Bytes(c, picture()).at<uint8_t>(0)) {
			icon(the_unit_icons(c)[u32(types[u32(u)].icon())], false);
			continue;
		}
		const gaddr<void> block = civ3::direct_at<civ3::crt::operator_new>(c, depth, Sprite::size);
		const Sprite sprite = block ? civ3::direct_at<civ3::engine::sprite_construct>(c, depth,
			Sprite(c, block.as<Sprite>())) : Sprite::none(c);
		const gaddr<char> path = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
			the_scenario(c), picture(), true);
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, path, civ3::Palette::none(c), 0, 0x100, 1);
		const engine::WindowSurface jgl = civ3::cast<civ3::engine::WindowSurface>(c, surface.jgl_surface().get());
		const uint32_t height = jgl ? jgl.height_at(c, depth) : 0;
		const uint32_t width = jgl ? civ3::cast<civ3::engine::WindowSurface>(c, surface.jgl_surface().get()).width_at(c, depth) : 0;
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, sprite,
			surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
		icon(sprite, false);
		if (sprite) sprite.delete_vector_at(c, depth, 1);
	}
	// The buildings it allows, in the colours of the thief or the player.
	const auto owner = [&] {
		const int32_t thief = tree.thief().get();
		return u32(thief != -1 ? thief : static_cast<int32_t>(tree.player().get()));
	};
	const auto building_icon = [&](int32_t b) {
		return civ3::direct_at<civ3::ui::improvement_art_load_icon>(c, depth,
			the_improvement_art(c)[u32(b)], static_cast<int32_t>(owner()),
			false);
	};
	const int32_t built = civ3::the_scenario(c).building_count();
	for (int32_t b = 0; b < built; ++b) {
		if (!room()) break;
		if (buildings[u32(b)].required_tech() == tech) icon(building_icon(b), false);
	}
	// The worker jobs it allows, and the buildings it makes obsolete,
	// crossed out, past the room their first one finds.
	const auto jobs = civ3::the_scenario(c).worker_jobs();
	if (room())
		for (int32_t j = 0; j < 13; ++j)
			if (jobs[u32(j)].required_tech() == tech)
				icon(civ3::direct_at<civ3::ui::main_gui_job_icon>(c, depth, civ3::the_main_gui(c), j), false);
	if (room())
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].obsolete_by() == tech) icon(building_icon(b), true);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void tech_tree_draw_box(rc::Cpu& c, TechTree tree, int32_t tech) {
	// Its frame's locals: the box's place (left, top, right, bottom) and two
	// texts of 0x100 bytes; the calls go below its frame.
	constexpr uint32_t depth = 0x288;

	civ3::storage_t<UiRect> place_storage{};
	const UiRect place = civ3::local_view<UiRect>(place_storage);
	civ3::storage_t<char[0x100]> cut_text_storage{};
	civ3::storage_t<char[0x100]> kept_text_storage{};
	const Text<0x100> cut_text = civ3::local_view<char[0x100]>(cut_text_storage), kept_text = civ3::local_view<char[0x100]>(kept_text_storage);
	const TechRow row = tree.rows()[u32(tech)];
	if (row.off_chart().get()) return;
	const auto units = static_cast<int32_t>(row.units().get());
	const int32_t style = units < 2 ? 0 : units < 4 ? 1 : (units == 4) + 2;
	// The width its text may take, by its style.
	static constexpr int32_t text_room[4] = {0x58, 0x8a, 0x8c, 0xae};
	const int32_t room = text_room[style];
	const uint32_t box = u32(style * 16 + static_cast<int32_t>(tree.era().get()));
	const auto techs = civ3::the_scenario(c).techs();
	const int32_t left = techs[u32(tech)].x(), top = techs[u32(tech)].y();
	place.left() = left;
	place.top() = top;
	place.right() = left + tree.boxes()[box].width().get();
	place.bottom() = top + tree.boxes()[box].height().get();
	const Surface surface = tree.form().surface();
	const Player shown = player(c, tree.player().get());
	const auto has = [&](Player p) { return static_cast<uint8_t>(civ3::direct_at<civ3::players::has_tech>(c, depth,
		p, tech)) != 0; };
	const auto researchable = [&](Player p) { return static_cast<uint32_t>(civ3::direct_at<civ3::players::can_research>(c, depth,
		p, tech)) != 0; };
	// Its box by what the player knows of it: known, a goal, researchable or
	// out of reach, in the colour its text takes; a thief's chart shows
	// what the thief may research that the player knows as known.
	uint32_t sprite, colour;
	const int32_t thief = tree.thief().get();
	enum { known, goal, open, closed } kind;
	if (thief == -1)
		kind = has(shown) ? known : row.goal().get() ? goal : researchable(shown) ? open : closed;
	else
		kind = researchable(player(c, u32(thief))) && has(shown) ? known : closed;
	switch (kind) {
	case known: sprite = 0, colour = 3; break;
	case goal: sprite = 4, colour = 4; break;
	case open: sprite = 8, colour = 2; break;
	default: sprite = 12, colour = 1; break;
	}
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, tree.boxes()[sprite + box],
		surface, u32(left), u32(top), civ3::Palette::none(c));
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, surface, tree.colours()[colour].get(),
		~0u, 2, 2);
	direct_at<tech_tree_draw_icons>(c, depth, tree, tech, place);
	// The font: the one researched, and the marker of a tech flagged 0x20000.
	const bool flagged = (techs[u32(tech)].flags() & 0x20000) == 0x20000;
	const bool researched = shown.research() == tech;
	const TreeFont font = flagged ? (researched ? flagged_research_font : flagged_font) : (researched ? research_font : tech_font);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
		*tree.fonts()[font], civ3::DrawingFont::none(c), civ3::DrawingFont::none(c),
		civ3::DrawingFont::none(c));
	if (flagged) {
		static constexpr int32_t marker_x[4] = {0x58, 0x91, 0x91, 0xac}, marker_y[4] = {0, -4, -4, -4};
		const uint32_t mx = u32(left + marker_x[style]), my = u32(top + marker_y[style]);
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, tree.nav_sprites()[5],
			surface, mx, my, civ3::Palette::none(c));
		civ3::direct_at<civ3::engine::sprite_draw_filtered>(c, depth, tree.nav_sprites()[6],
			surface, mx, my, explosion_filter(c).get(), civ3::Palette::none(c));
	}
	// Its text: its goal's number, its name, in debug mode the players in
	// the game that know it, and where the player may research it, its turns.
	const gaddr<char> temp = civ3::temp_str(c).ptr();
	temp_str(c).bytes()[0] = 0;
	const auto number = [&](int32_t v) {
		char digits[16];
		*std::to_chars(digits, digits + 15, v).ptr = 0;
		append(c, temp, digits);
	};
	if (row.goal().get()) {
		number(row.order().get());
		append(c, temp, ".");
	}
	append_guest(c, temp, techs[u32(tech)].name().ptr());
	if (debugging(c)) {
		append(c, temp, " ");
		for (int32_t q = 1; q < 32; ++q) {
			const Player other = player(c, u32(q));
			if (!(the_game(c).player_bits() & (1u << (u32(other.id()) & 31))) || !has(other)) continue;
			number(q);
			append(c, temp, ",");
		}
	}
	if (thief == -1 && researchable(shown) && (!row.goal().get() || row.order().get() == 1)) {
		append(c, temp, " ");
		append(c, temp, "(");
		civ3::direct_at<civ3::players::research_turns_text>(c, depth, shown, temp, tech, true);
		append(c, temp, ")");
	}
	if (row.hovered().get())
		civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, surface, tree.hover_colour().get(),
			~0u, 2, 2);
	// Cut to the room with an ellipsis, but in debug mode.
	const auto width = [&](gaddr<char> text) { return static_cast<int32_t>(direct_at<engine::surface_text_width>(c, depth, surface, gaddr<const char>(text))); };
	if (!debugging(c) && width(temp) + 0xa > room) {
		bool cut = false;
		for (uint32_t k = 0; !cut; ++k) {
			const uint32_t n = k + 1;
			if (length(c, temp) < n) {
				copy_string(c, kept_text.ptr(), temp);
				break;
			}
			for (uint32_t j = 0; j < n; ++j) cut_text.bytes()[j] = temp_str(c).bytes()[j].get();
			cut_text.bytes()[n] = 0;
			if (width(cut_text.ptr()) + 0xa > room) {
				cut = true;
			} else {
				for (uint32_t j = 0; j < n; ++j) kept_text.bytes()[j] = cut_text.bytes()[j].get();
				kept_text.bytes()[n] = 0;
			}
		}
		temp_str(c).bytes()[0] = 0;
		append_guest(c, temp, kept_text.ptr());
		if (cut) append(c, temp, "...");
	}
	direct_at<engine::surface_draw_text>(c, depth, surface, gaddr<const char>(temp), u32(left + 0xf), u32(top + 0x12), static_cast<int32_t>(length(c, temp)));
}

} // namespace civ3::ui

// The static form's constructor, and its destructor registered.
namespace civ3 {
CIV3_GLOBAL(tech_tree_object, tech_tree, ui::TechTree);
CIV3_GLOBAL_ALIAS(science_advisor_page, tech_tree, tech_tree_object(GlobalMemory{}).native().era);
CIV3_GLOBAL_ALIAS(tech_icons, tech_tree, tech_tree_object(GlobalMemory{}).native().icons);
CIV3_GLOBAL_ALIAS(advisor_spy, tech_tree, tech_tree_object(GlobalMemory{}).native().thief);
CIV3_GLOBAL_ALIAS(advisor_victim, tech_tree, tech_tree_object(GlobalMemory{}).native().shown_player);
Form the_tech_tree(GlobalMemory memory) { return tech_tree_object(memory).as<Form>(); }
}

uint32_t civ3::ui::tech_tree_static_init(rc::Cpu& c) {
	civ3::direct<civ3::ui::tech_tree_construct>(c, civ3::tech_tree_object(c));
	return platform::lifetime::on_exit(&civ3::ui::tech_tree_static_destruct);
}
CIV3_ADAPTER(tech_tree_static_init, civ3::ui::tech_tree_static_init);

CIV3_ADAPTER(mp_send_goals, civ3::ui::mp_send_goals);
CIV3_ADAPTER(tech_tree_advisor, civ3::ui::tech_tree_advisor);
CIV3_ADAPTER(tech_tree_construct, civ3::ui::tech_tree_construct);
CIV3_ADAPTER(tech_tree_destruct, civ3::ui::tech_tree_destruct);
CIV3_ADAPTER(tech_tree_delete, civ3::ui::tech_tree_delete);
CIV3_ADAPTER(tech_tree_delete_from_surface, civ3::ui::tech_tree_delete_from_surface);
CIV3_ADAPTER(player_ring_of, civ3::ui::player_ring_of);
CIV3_ADAPTER(tech_tree_build, civ3::ui::tech_tree_build);
CIV3_ADAPTER(tech_tree_load_art, civ3::ui::tech_tree_load_art);
CIV3_ADAPTER(tech_tree_read_labels, civ3::ui::tech_tree_read_labels);
CIV3_ADAPTER(tech_tree_make_buttons, civ3::ui::tech_tree_make_buttons);
CIV3_ADAPTER(tech_tree_can_close, civ3::ui::tech_tree_can_close);
CIV3_ADAPTER(tech_tree_show, civ3::ui::tech_tree_show);
CIV3_ADAPTER(tech_tree_paint, civ3::ui::tech_tree_paint);
CIV3_ADAPTER(tech_tree_key, civ3::ui::tech_tree_key);
CIV3_ADAPTER(tech_tree_click, civ3::ui::tech_tree_click);
CIV3_ADAPTER(tech_tree_right_click, civ3::ui::tech_tree_right_click);
CIV3_ADAPTER(tech_tree_describe, civ3::ui::tech_tree_describe);
CIV3_ADAPTER(tech_tree_move, civ3::ui::tech_tree_move);
CIV3_ADAPTER(ring_remove_at, civ3::ui::ring_remove_at);
CIV3_ADAPTER(tech_tree_button, civ3::ui::tech_tree_button);
CIV3_ADAPTER(tech_tree_free, civ3::ui::tech_tree_free);
CIV3_ADAPTER(tech_tree_reset, civ3::ui::tech_tree_reset);
CIV3_ADAPTER(tech_row_queue, civ3::ui::tech_row_queue);
CIV3_ADAPTER(tech_tree_sync_rows, civ3::ui::tech_tree_sync_rows);
CIV3_ADAPTER(tech_tree_count_rows, civ3::ui::tech_tree_count_rows);
CIV3_ADAPTER(tech_tree_hit, civ3::ui::tech_tree_hit);
CIV3_ADAPTER(tech_tree_draw_icon, civ3::ui::tech_tree_draw_icon);
CIV3_ADAPTER(tech_tree_draw_icons, civ3::ui::tech_tree_draw_icons);
CIV3_ADAPTER(tech_tree_draw_box, civ3::ui::tech_tree_draw_box);
