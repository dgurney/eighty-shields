// The interface's side of the rules' interface: each entry the calls that
// the rules made of the interface where the original makes them.
#include "civ3/ui/game_interface.h"

#include "civ3/game/interface.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit_state.h"
#include "civ3/engine/window.h"
#include "civ3/guest/frame.h"
#include "civ3/net/popup_text.h"
#include "civ3/net/session.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/era_splash.h"
#include "civ3/ui/error_message.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/map_view.h"
#include "platform/input.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/tutorial_popup.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/file_browser.h"
#include "civ3/engine/unit_art.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/screen_clears.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/scenario_art_free.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/interface_start_up.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/popup.h"
#include "civ3/source_literals.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/text.h"
#include "civ3/engine/audio.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/screen_clears.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/ui/scenario_art_free.h"
#include "civ3/ui/screens_start_up.h"
#include "civ3/ui/end_screens.h"
#include "civ3/guest/override.h"
#include "civ3/game/int_vector.h"
#include "civ3/ui/animator_state.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/wonder_splash.h"

#include <memory>

namespace civ3::game {

// A popup form that a rule builds: the game's own popup or a lasting one of
// the interface's, or one of the rule's own, which only its storage here
// stands for (zeroed, as the original's frame is where it is constructed).
struct PopupForm {
	std::unique_ptr<storage_t<GamePopup>> own;
	::civ3::Popup popup;
};

} // namespace civ3::game

namespace civ3::ui {

namespace {

// The espionage advisor's picture of an embassy.
CIV3_GLOBAL(embassy_picture, embassy_picture, Sprite);

CIV3_GLOBAL(history_book_static, history_book, HistoryBook);
CIV3_GLOBAL(advisor_map_view, advisor_map_view, MapView);
CIV3_GLOBAL(no_game_running, no_game_running, int32_t);
CIV3_GLOBAL(map_grid_shown, map_grid_shown, int32_t);
// The popups' kind of player list (ui_styles.cpp resets it).
CIV3_GLOBAL(player_list_kind, popup_player_list, uint32_t);
// The main screen's and the turn window's state while a person of a hotseat
// game gives a password [guess]. The original asks jgl's IsRGB565 (slot
// 0xb4) before each window's state and doesn't use the answer, which is 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
constexpr uint32_t window_hidden = 0x80000000u;

using game::PopupEnd;
using game::PopupForm;
using game::PopupKind;
using game::PopupPicture;
using game::Screen;

class GameInterface final : public game::Interface {
public:
	// ---------------------------------------------------------------- queries

	int32_t screen_player() override { return the_main_screen().screen_player(); }
	void set_screen_player(int32_t player) override { the_main_screen().screen_player() = player; }
	bool tile_on_screen(int32_t x, int32_t y, int32_t margin_x, int32_t margin_y) override {
		return main_screen_tile_on_screen(the_main_screen(), x, y, margin_x, margin_y) != 0;
	}
	bool unit_on_screen(Unit u, int32_t margin_x, int32_t margin_y) override {
		return main_screen_unit_on_screen(the_main_screen(), u, margin_x, margin_y) != 0;
	}
	bool watches(int32_t x, int32_t y, Unit u) override { return main_screen_watches_unit_at(the_main_screen(), x, y, u) != 0; }
	game::ScreenTiles screen_tiles() override {
		const MainScreen s = the_main_screen();
		return {s.screen_tile_left(), s.screen_tile_top(), s.screen_tile_right(), s.screen_tile_bottom()};
	}
	Unit selected_unit() override { return Unit(the_main_screen().current_unit().get()); }
	bool shown(Screen screen) override { return engine::window_shown(form(screen).window()) != 0; }
	City aerial_city() override { return City(the_aerial_view().city().get()); }

	// ---------------------------------------------------- popups and screens

	gaddr<const char> popup_script() override { return script_path().ptr(); }
	PopupForm* popup_open(PopupKind kind) override {
		switch (kind) {
		case PopupKind::shared: return new PopupForm{nullptr, ::civ3::Popup(get_popup_form())};
		case PopupKind::own:
		case PopupKind::own_slot: {
			auto storage = std::make_unique<storage_t<GamePopup>>();
			const GamePopup popup = local_view<GamePopup>(*storage);
			if (kind == PopupKind::own) construct_game_popup(popup);
			return new PopupForm{std::move(storage), popup.popup()};
		}
		case PopupKind::telepad: return new PopupForm{nullptr, telepad_popup().popup()};
		case PopupKind::stealth_target: return new PopupForm{nullptr, stealth_target_popup().popup()};
		case PopupKind::unit_selection: return new PopupForm{nullptr, unit_selection_popup().popup()};
		case PopupKind::tutorial_lesson: return new PopupForm{nullptr, the_tutorial_screen().lesson_popup().popup()};
		}
		return nullptr;
	}
	int32_t popup_text(PopupForm* form, gaddr<const char> script, gaddr<const char> key, int32_t choice, gaddr<const char> field,
	                   uint32_t flags) override {
		return popup_form_set_text(form->popup, script, key, choice, field, flags, nullptr);
	}
	void popup_base_text(PopupForm* form, gaddr<const char> key, uint32_t flags) override {
		net::set_base_script_text(form->popup, key, flags);
	}
	int32_t popup_add_text(PopupForm* form, gaddr<const char> text, bool first) override { return ui::popup_add_text(form->popup, text, first); }
	int32_t popup_add_choice(PopupForm* form, gaddr<const char> text, int32_t value) override {
		return ui::popup_add_choice(form->popup.choices(), text, value);
	}
	void popup_add_field(PopupForm* form, gaddr<const char> label, gaddr<const char> text, int32_t size) override {
		text_field_group_add(form->popup.choices_storage().text_fields(), label, text, static_cast<uint32_t>(size));
	}
	gaddr<char> popup_entered(PopupForm*) override { return entered_text().ptr(); }
	void popup_title(PopupForm* form, gaddr<const char> text) override { popup_set_title(form->popup, text); }
	void popup_add_flags(PopupForm* form, uint32_t flags) override { form->popup.flags() |= flags; }
	void popup_place(PopupForm* form) override {
		const ::civ3::Popup p = form->popup;
		engine::window_move(p.as<GamePopup>().head().window(), static_cast<uint32_t>(p.want_x()), static_cast<uint32_t>(p.want_y()));
	}
	void popup_sprite_picture(PopupForm* form, Sprite picture, int32_t id) override {
		const ChoiceGrid grid = form->popup.picture_grid();
		form->popup.unknown_13d8() = grid.pictures().count() == 0 ? picture.ptr() : nullptr;
		popup_picture_set(grid, picture.ptr(), nullptr, id);
	}
	void popup_drop_picture(PopupForm* form, Sprite picture) override { ui::popup_drop_picture(form->popup, picture); }
	void tech_picture(int32_t tech, Sprite sprite) override { ui::tech_picture(the_tech_tree(), tech, sprite); }
	void large_scroll_bars() override { scroll_bar_defaults_large(); }
	void research_menu_open() override {
		research_menu_ = std::make_unique<storage_t<ContextMenu>>();
		context_menu_construct(local_view<ContextMenu>(*research_menu_));
	}
	void research_list_open() override {
		research_list_ = std::make_unique<storage_t<Picker>>();
		const Picker list = research_list();
		picker_construct(list);
		list.vtable() = CIV3_VTABLE(picker_vtable);
	}
	void research_menu_create() override { context_menu_create(local_view<ContextMenu>(*research_menu_), nullptr); }
	void research_list_first(gaddr<const char> text, int32_t link) override {
		const Picker list = research_list();
		picker_set_parent(list, the_main_screen().as<Window>().ptr());
		picker_add(list, text, link);
		picker_select(list, link);
		scroll_bar_defaults_small();
		engine::text_param_list(0, list.ptr(), link);
	}
	void research_list_add(gaddr<const char> text, int32_t link) override { picker_add(research_list(), text, link); }
	int32_t research_list_chosen() override { return civilopedia_link_record(the_civilopedia(), research_list().chosen()); }
	void research_list_close() override {
		picker_destruct(research_list());
		research_list_.reset();
	}
	void research_menu_close() override {
		context_menu_destruct(local_view<ContextMenu>(*research_menu_));
		research_menu_.reset();
	}
	void take_down_lesson() override { tutorial_key_check(); }
	void popup_picture(PopupForm* form, PopupPicture picture, int32_t id, int32_t kind) override;
	int32_t popup_show(PopupForm* form) override { return ui::popup_show(form->popup, 0, 0); }
	void popup_end(PopupForm* form, PopupEnd how) override {
		const GamePopup popup = local_view<GamePopup>(*form->own);
		if (how == PopupEnd::destroy) destroy_game_popup(popup);
		else game_popup_destruct(popup);
	}
	void popup_reopen(PopupForm* form) override { construct_game_popup(local_view<GamePopup>(*form->own)); }
	void popup_release(PopupForm* form) override { delete form; }
	void close_popups(bool force) override { ui::close_popups(force); }
	uint32_t error(gaddr<const char> key, int32_t code) override { return error_message(key, code); }

	int32_t civilopedia_link(int32_t record, int32_t kind) override { return ui::civilopedia_link(net::screens::civilopedia(), record, kind); }
	void open_civilopedia(gaddr<const char> key, bool remember) override { civilopedia_open(net::screens::civilopedia(), key, remember); }
	void open_city(City city, int32_t opener) override { city_form_show(the_city_form(), city, opener); }
	void open_advisor(int32_t advisor) override { advisors_open(the_advisors(), advisor); }
	void open_espionage(int32_t row) override { espionage_screen_open(net::screens::espionage_screen(), row); }
	void diplomacy(int32_t message, int32_t arg, int32_t civ, uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, TripleList our_offers,
	               TripleList their_offers) override {
		diplomacy_form_do_diplomacy(the_diplomacy_form(), message, arg, civ, no_audience, meeting, their_proposal, our_offers, their_offers);
	}
	void name_unit(Unit u, bool leader) override { main_screen_name_unit(the_main_screen(), u, leader); }
	int32_t confirm_population_unit(int32_t type, City city) override {
		return main_screen_confirm_population_unit(the_main_screen(), type, city);
	}
	game::BuildChoice choose_build(City city, int32_t type, int32_t id) override { return production_done_popup(city, type, id); }
	void choose_build_end() override { production_done_end(); }
	void wonder_movie(int32_t building, City city) override { wonder_movie_play(the_wonder_splash(), building, city); }
	void needs_improvement(City city, int32_t building) override { main_screen_needs_improvement(the_main_screen(), city, building); }
	bool in_diplomacy() override { return the_diplomacy_form().open() != 0; }
	void new_government_available(int32_t tech) override { main_screen_new_government_available(the_main_screen().ptr(), tech); }
	void era_splash(int32_t era) override { era_splash_show(the_era_splash(), era); }
	void palace_view(Palace palace) override { palace_view_show(net::screens::palace_view(), palace); }
	int32_t palace_view_parts() override { return net::screens::palace_view().most_parts(); }
	void end_screens(int32_t kind, int32_t winner) override { end_screens_show(kind, winner); }
	void file_window_open() override {
		file_window_ = std::make_unique<storage_t<FileWindow>>();
		file_window_construct(file_window());
	}
	void file_window_create(uint32_t caption) override { file_window_create_titled(file_window(), caption); }
	void file_window_set_file(gaddr<const char> path) override { file_browser_set_file(file_window().browser(), path); }
	void file_window_add_extension(gaddr<const char> extension) override {
		file_browser_add_extension(file_window().browser(), extension);
	}
	gaddr<char> file_window_choose(bool save) override { return save ? file_window_save(file_window()) : file_window_load(file_window()); }
	void file_window_reset() override { engine::form_reset(file_window().as<Form>()); }
	void file_window_close(game::FileWindowEnd how) override {
		switch (how) {
		case game::FileWindowEnd::cancelled: file_window_destruct_cancelled(file_window()); break;
		case game::FileWindowEnd::saved: file_window_destruct_saved(file_window()); break;
		case game::FileWindowEnd::loaded: file_window_destruct_loaded(file_window()); break;
		}
		file_window_.reset();
	}
	bool in_game() override { return no_game_running() == 0; }
	void lay_out_loaded_views() override {
		const MapView view = net::screens::map_view();
		map_view_lay_out(view, -1, -1, 1);
		message_log_progress(the_main_gui(), 1, nullptr);
		map_view_update(view);
		message_log_progress(the_main_gui(), 1, nullptr);
		map_view_lay_out(advisor_map_view(), 0x12c, 0x91, 1);
		message_log_progress(the_main_gui(), 1, nullptr);
		map_view_update(advisor_map_view());
		message_log_progress(the_main_gui(), 1, nullptr);
	}
	void player_setup_open() override {
		player_setup_ = std::make_unique<storage_t<PlayerSetup>>();
		player_setup_screen_construct(local_view<PlayerSetup>(*player_setup_));
	}
	int32_t player_setup_run(gaddr<int32_t> civ_out, gaddr<int32_t> civs, gaddr<CustomLeaderLayout> leader, bool new_game) override {
		return player_setup_screen_run(local_view<PlayerSetup>(*player_setup_), civ_out, civs, leader, uint8_t{new_game});
	}
	void player_setup_close() override {
		player_setup_screen_destruct(local_view<PlayerSetup>(*player_setup_));
		player_setup_.reset();
	}
	void victory_movie(bool race) override { main_screen_victory_movie(the_main_screen(), race); }
	void popup_player_list(int32_t list) override { player_list_kind() = static_cast<uint32_t>(list); }

	// ------------------------------------------------------------- messages

	void map_message(int32_t x, int32_t y, gaddr<const char> key, int32_t pause) override {
		main_screen_map_message(the_main_screen(), x, y, key, pause);
	}
	void notice(gaddr<const char> key, game::NoticeAction action) override;
	void wonder_started(int32_t player, int32_t building) override { main_screen_wonder_started(the_main_screen(), player, building); }
	void log(gaddr<const char> text, int32_t x, int32_t y) override { message_log_add(the_main_gui(), text, x, y); }
	void hut_message(int32_t player, int32_t x, int32_t y, int32_t tribe, int32_t kind, Word value, int32_t extra) override {
		main_screen_hut_message(the_main_screen(), player, x, y, tribe, kind, value, extra);
	}
	void disorder_report(City city, bool deferred) override { main_screen_disorder_report(the_main_screen(), city, deferred); }
	void civ_destroyed(int32_t dead, int32_t killer) override { main_screen_civ_destroyed(the_main_screen(), dead, killer); }
	bool busy() override { return the_main_screen().cursor_busy_flag() != 0; }
	void progress_begin(uint32_t steps) override { message_log_begin_progress(the_main_gui(), steps, 1, DrawingFont::none()); }
	void progress(uint32_t step, gaddr<const char> text) override { message_log_progress(the_main_gui(), step, text); }
	// As the original inlines it: the cursor of the busy cursor's form
	// put back where it is up or shown, then the form reset.
	void end_busy() override {
		const MainScreen s = the_main_screen();
		Field<uint8_t> busy = s.cursor_busy_flag();
		if (busy || engine::window_shown(cast<Window>(s.cursor_object())) != 0) {
			platform::input::set_cursor(static_cast<platform::input::SystemCursor>(s.cursor_handle().get()));
			busy = 0;
		}
		engine::form_reset(cast<Form>(s.cursor_object()));
	}

	// -------------------------------------------------------------- redraws

	void redraw_screen() override { request_redraw(); }
	void redraw_map() override { the_animator().map_redraw() = 1; }
	void redraw_sight() override { the_animator().sight_redraw() = 1; }
	void refresh_map(int32_t x, int32_t y, int32_t level) override { map_view_refresh(net::screens::map_view(), x, y, level); }
	void redraw_all_tiles() override { map_view_redraw_tiles(net::screens::map_view(), 1); }
	void refresh_map_view(uint32_t bits) override { the_main_screen().map_view_flags() |= bits; }
	void remove_tile_effect(TileEffect effect) override { animator_remove_animation(the_animator(), effect, 1); }
	// The renderer's teardown as the map's destructor inlines it.
	void free_map_renderer(Map map) override {
		const MapRenderer renderer = cast<MapRenderer>(map.renderer());
		renderer.vtable() = CIV3_VTABLE(map_renderer_vtable);
		map_renderer_free_resource_sprites(renderer);
		destroy_map_renderer_sprites(renderer);
	}
	void construct_map_renderer(Map map) override { map_renderer_construct(cast<MapRenderer>(map.renderer())); }
	void destruct_map_renderer(Map map) override { map_renderer_destruct(cast<MapRenderer>(map.renderer())); }
	void redraw_tile(int32_t x, int32_t y) override { main_screen_redraw_tile(the_main_screen(), x, y); }
	void redraw_explored_tile(int32_t x, int32_t y) override { main_screen_redraw_explored_tile(the_main_screen(), x, y); }
	void draw_tile(int32_t x, int32_t y) override { main_screen_draw_tile(the_main_screen(), x, y, 0, 0); }
	void extend_dirty(int32_t x, int32_t y) override { main_screen_extend_dirty(the_main_screen(), x, y); }
	void refresh(Screen screen) override { window_refresh(form(screen)); }
	void city_changed() override {
		if (city_form_open()) city_form_refresh(the_city_form());
	}
	void city_drafted() override {
		if (engine::window_shown(the_city_form().as<Window>())) city_form_after_draft(the_city_form());
	}
	void spaceship_changed(bool locked) override { spaceship_screen_update(net::screens::spaceship_screen(), locked); }
	bool show_tile(int32_t x, int32_t y) override { return main_screen_show_tile(the_main_screen(), x, y) != 0; }
	void center_on(int32_t x, int32_t y, int32_t force, bool always) override { main_screen_center_on(the_main_screen(), x, y, 0, force, always); }
	void scroll_back() override {
		const MainScreen s = the_main_screen();
		main_screen_scroll_to(s, s.scroll_x(), s.scroll_y(), 0, 1);
	}
	void select_unit(Unit unit, uint32_t regroup) override { main_screen_select_unit(the_main_screen(), unit, regroup); }
	void new_selectable_unit(int32_t owner, int32_t id) override {
		const MainScreen screen = the_main_screen();
		if (screen.turn_waiting() && owner == screen.screen_player())
			game::unit_id_list_insert_after(screen.selectable(), id, *screen.cycle_cursor());
	}

	// ----------------------------------------------------------- animations

	void play_unit(Unit u, int32_t kind, bool pump) override { animator_play_unit(the_animator(), u, kind, pump); }
	void run_animations() override { animator_run(the_animator()); }
	void wait(int32_t ms, bool pump) override { animator_wait(the_animator(), ms, pump); }
	void collect_units() override { animator_collect_units(the_animator()); }
	int32_t add_moving(Unit u) override { return animator_add_moving(the_animator(), u); }
	void drop_moving(Unit u) override { animator_drop_unit(the_animator(), u); }
	void forget_unit(Unit u) override { animator_forget_unit(the_animator(), u); }
	void set_animating(bool on) override { the_animator().animating() = on; }
	bool animating() override { return the_animator().animating() != 0; }
	void show_battle(bool on) override {
		if (on) the_animator().battle_shown() |= 1;
		else the_animator().battle_shown() &= ~1;
	}
	void end_shown_battle() override {
		the_main_screen().unknown_4e94() = 1;
		show_battle(false);
	}
	void add_battle_unit(Unit u) override { the_animator().battle_units().append(u.ptr()); }
	void add_battle_effect(Animation effect) override { the_animator().battle_effects().append(effect.ptr()); }
	// Emptied as int_copy(end, end, first) leaves a vector.
	void clear_battle_units() override {
		const PointerVector units = the_animator().battle_units();
		units.last() = units.first();
	}
	void clear_battle_effects() override {
		const PointerVector effects = the_animator().battle_effects();
		effects.last() = effects.first();
	}
	int32_t moving_count() override { return the_animator().moving_count(); }
	void update_animations() override { animator_update(the_animator()); }
	void end_moves() override { animator_end_moves(the_animator()); }
	void toggle_shaking() override {
		const Animator animator = the_animator();
		animator.shaking() = !animator.shaking();
	}
	void keep_cursor() override { the_animator().keep_cursor() = 1; }

	// ------------------------------------------------------------ the turns

	int32_t front_end(bool loaded) override {
		no_game_running() = 1;
		return game_start(loaded);
	}
	void game_running() override { no_game_running() = 0; }
	void start_turns() override { main_screen_start_turns(the_main_screen()); }
	void lay_out_advisor_map() override { map_view_lay_out(advisor_map_view(), 0x12c, 0x91, 1); }
	void history_book_start() override { ui::history_book_start(history_book_static()); }
	void show_main_screen(int32_t x, int32_t y) override {
		const MainScreen s = the_main_screen();
		window_open(s.turn_window().window(), 0);
		engine::form_clear(s.as<Form>(), window_hidden);
		main_gui_start(the_main_gui());
		const Unit selected(s.current_unit());
		if (selected) main_screen_center_on(s, selected.x(), selected.y(), 0, 0, 0);
		else main_screen_center_on(s, x, y, 0, 0, 0);
	}
	void debug_start() override { main_screen_debug_start(the_main_screen()); }
	void start_turn_timer() override {
		const MainScreen s = the_main_screen();
		engine::timer_set(s.turn_timer(), timer_callback<&main_screen_timer_tick>(), s, 30000, 5);
	}
	void stop_turn_timer() override { engine::timer_stop(the_main_screen().turn_timer()); }
	bool turn_waiting() override { return the_main_screen().turn_waiting() != 0; }
	void set_turn_waiting(bool waiting) override { the_main_screen().turn_waiting() = waiting; }
	void history_book(int32_t era) override { history_book_turn(history_book_static(), era); }
	void hide_main() override {
		const MainScreen s = the_main_screen();
		engine::form_clear(s.as<Form>(), window_hidden);
		engine::form_clear(s.turn_window(), window_hidden);
		main_gui_close(the_main_gui(), 0);
	}
	void end_messages() override { animator_end_messages(the_animator()); }
	// The person's screens: the map's view, the main screen, the turn's
	// panels, and the log, opened or (the first time) refreshed.
	void show_turn_screens() override {
		map_view_update(net::screens::map_view());
		window_refresh(the_main_screen().as<Form>());
		for (const Form panel : {net::screens::turn_panel_1(), net::screens::turn_panel_2(), net::screens::turn_panel_3()})
			panel.window().open(0);
		Field<uint8_t> log_shown = the_main_screen().main_gui_open();
		if (!log_shown) {
			log_shown = 1;
			the_main_gui().as<Window>().refresh();
		} else {
			window_open(the_main_gui().as<Window>(), 0);
		}
	}
	void end_human_turn() override { main_screen_end_human_turn(the_main_screen()); }
	void skip_if_sitting_out(int32_t player) override {
		const MainScreen s = the_main_screen();
		if (main_screen_player_sits_out(s, player)) main_screen_skip_units(s, player);
	}
	void pause_input() override { input_pause(); }
	void resume_input() override { input_resume(); }
	// The log closed whole, then the turn's window cleared to its surface's
	// colour (0xff without one) and closed.
	void leave_main() override {
		main_gui_close(the_main_gui(), 1);
		const Form turn_window = the_main_screen().turn_window();
		const engine::WindowSurface surface = turn_window.surface().jgl_surface()->as<engine::WindowSurface>();
		const uint32_t state = surface ? surface.clear_colour() : 0xffu;
		engine::form_clear(turn_window, state);
		window_close(the_main_screen().turn_window().window());
	}

	// ------------------------------------------------- the game's lifecycle

	void send_session_setup() override { net::send_game_setup(net::the_mp_session(), 0); }

	void start_fonts() override { interface_start_up(); }
	void start_up_screens(Scenario scenario) override { screens_start_up(scenario); }
	void start_up_advisor_words() override { advisor_words_start_up(); }
	void load_scenario_art(bool keep) override;
	void free_scenario_art() override;
	void reset_palace_view() override { palace_view_reset(net::screens::palace_view()); }
	void set_popup_script(gaddr<const char> path) override { script_set_path(path); }
	void scenario_screen_open(int32_t scenarios) override {
		scenario_screen_ = std::make_unique<storage_t<ScenarioScreen>>();
		scenario_screen_construct(local_view<ScenarioScreen>(*scenario_screen_), scenarios);
	}
	gaddr<char> scenario_screen_run() override {
		const ScenarioScreen screen = local_view<ScenarioScreen>(*scenario_screen_);
		ui::scenario_screen_run(screen);
		return screen.path().ptr();
	}
	void scenario_screen_close() override {
		scenario_screen_destruct(local_view<ScenarioScreen>(*scenario_screen_));
		scenario_screen_.reset();
	}
	void reset_animations() override { animator_reset(the_animator()); }
	void reset_screens() override {
		diplomacy_form_reset(the_diplomacy_form());
		domestic_advisor_reset_for_game(domestic_advisor_state());
		trade_advisor_reset_for_game(the_trade_advisor());
		military_advisor_reset_for_game(military_advisor_state());
		foreign_advisor_reset_for_game(foreign_advisor_state());
		culture_advisor_reset_for_game(culture_advisor_state());
	}
	bool turns_started() override { return the_main_screen().city_font() != nullptr; }
	void new_game() override { main_screen_new_game(the_main_screen()); }
	void reset_main_screen() override {
		const MainScreen s = the_main_screen();
		s.site_unit() = -1;
		main_screen_reset_units(s);
		for (uint32_t k = 0; k < 4; ++k) s.dirty_area()[k] = -1;
	}
	void show_grid() override {
		if (map_grid_shown() == 0) the_map_renderer().toggle_grid();
	}

private:
	// The research's context menu and list of techs while it chooses.
	std::unique_ptr<storage_t<ContextMenu>> research_menu_;
	std::unique_ptr<storage_t<Picker>> research_list_;
	Picker research_list() const { return local_view<Picker>(*research_list_); }
	// The player setup screen while a new game has it open.
	std::unique_ptr<storage_t<PlayerSetup>> player_setup_;
	// The file window while a Save or Load dialog has it open.
	std::unique_ptr<storage_t<FileWindow>> file_window_;
	FileWindow file_window() const { return local_view<FileWindow>(*file_window_); }
	// The scenario screen while a load has it open.
	std::unique_ptr<storage_t<ScenarioScreen>> scenario_screen_;

	// Each screen's form, whose window is its first part.
	static Form form(Screen screen) {
		switch (screen) {
		case Screen::main: return the_main_screen().as<Form>();
		case Screen::main_gui: return the_main_gui().as<Form>();
		case Screen::city: return the_city_form().as<Form>();
		case Screen::diplomacy: return the_diplomacy_form().as<Form>();
		case Screen::advisors: return the_advisors().as<Form>();
		case Screen::aerial: return the_aerial_view().form();
		case Screen::spaceship: return net::screens::spaceship_screen();
		case Screen::popup: return ::civ3::Popup(get_popup_form()).as<Form>();
		case Screen::busy_cursor: return cast<Form>(the_main_screen().cursor_object());
		}
		return Form(nullptr);
	}
};

// A notice's click: the advisor that the summary opens, or nothing.
void GameInterface::notice(gaddr<const char> key, game::NoticeAction action) {
	NoticeAction call{};
	switch (action) {
	case game::NoticeAction::none: break;
	case game::NoticeAction::culture_advisor: call = code_of<&summary_open_culture_advisor>(); break;
	case game::NoticeAction::foreign_advisor: call = code_of<&summary_open_foreign_advisor>(); break;
	}
	main_gui_show_notice(the_main_gui(), key, call);
}

// A picture of the popup's grid under `kind`, kept as the popup's own where
// it has none yet.
void GameInterface::popup_picture(PopupForm* form, PopupPicture, int32_t, int32_t kind) {
	const Sprite sprite = embassy_picture();
	const ChoiceGrid grid = form->popup.picture_grid();
	form->popup.unknown_13d8() = grid.pictures().count() == 0 ? sprite.ptr() : nullptr;
	popup_picture_set(grid, sprite.ptr(), nullptr, kind);
}

// Each load followed by its step of the load's progress.
void GameInterface::load_scenario_art(bool keep) {
	const auto step = [] { message_log_progress(the_main_gui(), 1, nullptr); };
	unit_art_load_palettes(the_unit_art());
	step();
	interface_load_art();
	step();
	citizen_art_load(the_citizen_art());
	step();
	main_screen_load_leaders(the_main_screen());
	step();
	city_form_load_art(the_city_form());
	step();
	advisors_load_all(the_advisors());
	step();
	diplomacy_form_load_tables(the_diplomacy_form());
	step();
	civilopedia_read(the_civilopedia(), ::civ3::source_literals::str_civilopedia_file.ptr(), ::civ3::source_literals::str_pedia_icons.ptr(),
	                 static_cast<uint8_t>(keep));
	step();
	history_book_load_art(history_book_static());
	step();
	main_gui_load_art(the_main_gui());
	step();
}

// The engine's texts and sound go between the screens' art and the
// interface's, as the original lets go of them.
void GameInterface::free_scenario_art() {
	advisors_free_art(the_advisors());
	engine::form_reset(net::screens::palace_view().form());
	civilopedia_clear(the_civilopedia());
	engine::text_labels_free();
	engine::string_pool_clear(the_text_buffer());
	aerial_view_free_art(the_aerial_view());
	engine::engine_zero();
	interface_art_free();
	improvement_art_free();
	combo_art_free();
	main_screen_save_scroll_speed(the_main_screen());
}

} // namespace

void install_interface() {
	static GameInterface ui;
	game::set_interface(ui);
}

} // namespace civ3::ui
