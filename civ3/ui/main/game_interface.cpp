// The interface's side of the rules' interface: each entry the calls that
// the rules made of the interface where the original makes them.
#include "civ3/ui/game_interface.h"

#include "civ3/game/interface.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit_state.h"
#include "civ3/engine/window.h"
#include "civ3/guest/global.h"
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
#include "civ3/ui/state.h"
#include "civ3/engine/state.h"

#include <memory>

namespace civ3::game {

// A popup form that a rule builds: the game's own popup or a lasting one of
// the interface's, or one of the rule's own, which only its storage here
// stands for (zeroed, as the original's frame is where it is constructed).
struct PopupForm {
	OwnedWindow<GamePopup> own;
	::civ3::Popup* popup;
};

} // namespace civ3::game

namespace civ3::ui {

namespace {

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

	int32_t screen_player() override { return the_main_screen().screen_player; }
	void set_screen_player(int32_t player) override { the_main_screen().screen_player = player; }
	bool tile_on_screen(int32_t x, int32_t y, int32_t margin_x, int32_t margin_y) override {
		return the_main_screen().tile_on_screen(x, y, margin_x, margin_y) != 0;
	}
	bool unit_on_screen(Unit* u, int32_t margin_x, int32_t margin_y) override {
		return the_main_screen().unit_on_screen(u, margin_x, margin_y) != 0;
	}
	bool watches(int32_t x, int32_t y, Unit* u) override { return the_main_screen().watches_unit_at(x, y, u) != 0; }
	game::ScreenTiles screen_tiles() override {
		MainScreen* s = &the_main_screen();
		return {s->screen_tile_left, s->screen_tile_top, s->screen_tile_right, s->screen_tile_bottom};
	}
	Unit* selected_unit() override { return static_cast<Unit*>(the_main_screen().current_unit_holder.current_unit); }
	bool shown(Screen screen) override { return engine::window_shown(form(screen)) != 0; }
	City* aerial_city() override { return static_cast<City*>(the_aerial_view().city); }

	// ---------------------------------------------------- popups and screens

	const char* popup_script() override { return script_path().ptr(); }
	PopupForm* popup_open(PopupKind kind) override {
		switch (kind) {
		case PopupKind::shared: return new PopupForm{nullptr, static_cast<::civ3::Popup*>(get_popup_form())};
		case PopupKind::own:
		case PopupKind::own_slot: {
			auto storage = make_owned_window<GamePopup>();
			GamePopup* popup = &(*storage);
			if (kind == PopupKind::own) construct_game_popup(popup);
			return new PopupForm{std::move(storage), popup};
		}
		case PopupKind::telepad: return new PopupForm{nullptr, &telepad_popup()};
		case PopupKind::stealth_target: return new PopupForm{nullptr, &stealth_target_popup()};
		case PopupKind::unit_selection: return new PopupForm{nullptr, &unit_selection_popup()};
		case PopupKind::tutorial_lesson: return new PopupForm{nullptr, &the_tutorial_screen().lesson_popup};
		}
		return nullptr;
	}
	int32_t popup_text(PopupForm* form, const char* script, const char* key, int32_t choice, const char* field,
	                   uint32_t flags) override {
		return form->popup->form_set_text(script, key, choice, field, flags, nullptr);
	}
	void popup_base_text(PopupForm* form, const char* key, uint32_t flags) override {
		net::set_base_script_text(form->popup, key, flags);
	}
	int32_t popup_add_text(PopupForm* form, const char* text, bool first) override { return form->popup->add_text(text, first); }
	int32_t popup_add_choice(PopupForm* form, const char* text, int32_t value) override {
		return form->popup->choices()->add_choice(text, value);
	}
	void popup_add_field(PopupForm* form, const char* label, const char* text, int32_t size) override {
		form->popup->choices_storage.text_fields()->add(label, text, static_cast<uint32_t>(size));
	}
	char* popup_entered(PopupForm*) override { return snippet_state::entered_text()[0].ptr(); }
	void popup_title(PopupForm* form, const char* text) override { form->popup->set_title(text); }
	void popup_add_flags(PopupForm* form, uint32_t flags) override { form->popup->flags |= flags; }
	void popup_place(PopupForm* form) override {
		::civ3::Popup* p = form->popup;
		engine::window_move(&static_cast<GamePopup*>(p)->head, static_cast<uint32_t>(p->want_x), static_cast<uint32_t>(p->want_y));
	}
	void popup_sprite_picture(PopupForm* form, Sprite* picture, int32_t id) override {
		ChoiceGrid* grid = form->popup->picture_grid();
		form->popup->unknown_13d8 = grid->pictures.count == 0 ? picture : nullptr;
		popup_picture_set(grid, picture, nullptr, id);
	}
	void popup_drop_picture(PopupForm* form, Sprite* picture) override { form->popup->drop_picture(picture); }
	void tech_picture(int32_t tech, Sprite* sprite) override { ui::tech_picture(the_tech_tree().form(), tech, sprite); }
	void large_scroll_bars() override { scroll_bar_defaults_large(); }
	void research_menu_open() override {
		research_menu_ = make_owned_window<ContextMenu>();
		context_menu_construct(&(*research_menu_));
	}
	void research_list_open() override {
		research_list_ = std::make_unique<CivilopediaPicker>();
		Picker* list = research_list();
		picker_construct(list);
		new (&*research_list_) CivilopediaPicker;
	}
	void research_menu_create() override { (&(*research_menu_))->create_menu(nullptr); }
	void research_list_first(const char* text, int32_t link) override {
		Picker* list = research_list();
		list->set_parent(static_cast<Window*>(&the_main_screen()));
		list->add(text, link);
		list->select(link);
		scroll_bar_defaults_small();
		engine::text_param_list(0, list, link);
	}
	void research_list_add(const char* text, int32_t link) override { research_list()->add(text, link); }
	int32_t research_list_chosen() override { return the_civilopedia().link_record(research_list()->chosen); }
	void research_list_close() override {
		research_list()->destruct();
		research_list_.reset();
	}
	void research_menu_close() override {
		(&(*research_menu_))->destruct();
		research_menu_.reset();
	}
	void take_down_lesson() override { tutorial_key_check(); }
	void popup_picture(PopupForm* form, PopupPicture picture, int32_t id, int32_t kind) override;
	int32_t popup_show(PopupForm* form) override { return form->popup->show(0, 0); }
	void popup_end(PopupForm* form, PopupEnd how) override {
		GamePopup* popup = &(*form->own);
		if (how == PopupEnd::destroy) destroy_game_popup(popup);
		else popup->GamePopup::destruct();
	}
	void popup_reopen(PopupForm* form) override { construct_game_popup(&(*form->own)); }
	void popup_release(PopupForm* form) override { delete form; }
	void close_popups(bool force) override { ui::close_popups(force); }
	uint32_t error(const char* key, int32_t code) override { return error_message(key, code); }

	int32_t civilopedia_link(int32_t record, int32_t kind) override { return the_civilopedia().linked_entry(record, kind); }
	void open_civilopedia(const char* key, bool remember) override { the_civilopedia().open_entry(key, remember); }
	void open_city(City* city, int32_t opener) override { the_city_form().show(city, opener); }
	void open_advisor(int32_t advisor) override { the_advisors().open_advisor(advisor); }
	void open_espionage(int32_t row) override { the_espionage_screen().open_on(row); }
	void diplomacy(int32_t message, int32_t arg, int32_t civ, uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, TripleList* our_offers,
	               TripleList* their_offers) override {
		the_diplomacy_form().do_diplomacy(message, arg, civ, no_audience, meeting, their_proposal, our_offers, their_offers);
	}
	void name_unit(Unit* u, bool leader) override { the_main_screen().name_unit(u, leader); }
	int32_t confirm_population_unit(int32_t type, City* city) override {
		return the_main_screen().confirm_population_unit(type, city);
	}
	game::BuildChoice choose_build(City* city, int32_t type, int32_t id) override { return production_done_popup(city, type, id); }
	void choose_build_end() override { production_done_end(); }
	void wonder_movie(int32_t building, City* city) override { the_wonder_splash().play(building, city); }
	void needs_improvement(City* city, int32_t building) override { the_main_screen().needs_improvement(city, building); }
	bool in_diplomacy() override { return the_diplomacy_form().is_open != 0; }
	void new_government_available(int32_t tech) override { the_main_screen().new_government_available(tech); }
	void era_splash(int32_t era) override { the_era_splash().show(era); }
	void palace_view(Palace* palace) override { the_palace_view().show(palace); }
	int32_t palace_view_parts() override { return the_palace_view().most_parts; }
	void end_screens(int32_t kind, int32_t winner) override { end_screens_show(kind, winner); }
	void file_window_open() override {
		file_window_ = make_owned_window<FileWindow>();
		file_window_construct(file_window());
	}
	void file_window_create(uint32_t caption) override { file_window()->create_titled(caption); }
	void file_window_set_file(const char* path) override { file_window()->browser.set_file(path); }
	void file_window_add_extension(const char* extension) override {
		file_window()->browser.add_extension(extension);
	}
	char* file_window_choose(bool save) override { return save ? file_window()->save() : file_window()->load(); }
	void file_window_reset() override { engine::form_reset(static_cast<Form*>(file_window())); }
	void file_window_close(game::FileWindowEnd how) override {
		switch (how) {
		case game::FileWindowEnd::cancelled: file_window()->destruct_cancelled(); break;
		case game::FileWindowEnd::saved: file_window()->destruct_saved(); break;
		case game::FileWindowEnd::loaded: file_window()->destruct_loaded(); break;
		}
		file_window_.reset();
	}
	bool in_game() override { return no_game_running() == 0; }
	void lay_out_loaded_views() override {
		MapView* view = &map_view();
		view->lay_out(-1, -1, 1);
		the_main_gui().log_progress(1, nullptr);
		view->update();
		the_main_gui().log_progress(1, nullptr);
		the_advisor_map_view().lay_out(0x12c, 0x91, 1);
		the_main_gui().log_progress(1, nullptr);
		the_advisor_map_view().update();
		the_main_gui().log_progress(1, nullptr);
	}
	void player_setup_open() override {
		player_setup_ = make_owned_window<PlayerSetup>();
		player_setup_screen_construct(&(*player_setup_));
	}
	int32_t player_setup_run(int32_t* civ_out, int32_t* civs, CustomLeader* leader, bool new_game) override {
		return (*player_setup_).run_setup(civ_out, civs, leader, uint8_t{new_game});
	}
	void player_setup_close() override {
		(*player_setup_).destruct();
		player_setup_.reset();
	}
	void victory_movie(bool race) override { the_main_screen().victory_movie(race); }
	void popup_player_list(int32_t list) override { civ3::popup_player_list() = static_cast<uint32_t>(list); }

	// ------------------------------------------------------------- messages

	void map_message(int32_t x, int32_t y, const char* key, int32_t pause) override {
		the_main_screen().map_message(x, y, key, pause);
	}
	void notice(const char* key, game::NoticeAction action) override;
	void wonder_started(int32_t player, int32_t building) override { the_main_screen().wonder_started(player, building); }
	void log(const char* text, int32_t x, int32_t y) override { the_main_gui().log_add(text, x, y); }
	void hut_message(int32_t player, int32_t x, int32_t y, int32_t tribe, int32_t kind, Word value, int32_t extra) override {
		the_main_screen().hut_message(player, x, y, tribe, kind, value, extra);
	}
	void disorder_report(City* city, bool deferred) override { the_main_screen().disorder_report(city, deferred); }
	void civ_destroyed(int32_t dead, int32_t killer) override { the_main_screen().civ_destroyed(dead, killer); }
	bool busy() override { return the_main_screen().cursor_busy_flag() != 0; }
	void progress_begin(uint32_t steps) override { the_main_gui().log_begin_progress(steps, 1, nullptr); }
	void progress(uint32_t step, const char* text) override { the_main_gui().log_progress(step, text); }
	// As the original inlines it: the cursor of the busy cursor's form
	// put back where it is up or shown, then the form reset.
	void end_busy() override {
		MainScreen* s = &the_main_screen();
		uint8_t& busy = s->cursor_busy_flag();
		if (busy || engine::window_shown(static_cast<Window*>(s->cursor_object())) != 0) {
			platform::input::set_cursor(static_cast<platform::input::SystemCursor>(s->cursor_handle()));
			busy = 0;
		}
		engine::form_reset(static_cast<Form*>(s->cursor_object()));
	}

	// -------------------------------------------------------------- redraws

	void redraw_screen() override { request_redraw(); }
	void redraw_map() override { the_animator().map_redraw = 1; }
	void redraw_sight() override { the_animator().sight_redraw = 1; }
	void refresh_map(int32_t x, int32_t y, int32_t level) override { map_view().refresh_at(x, y, level); }
	void redraw_all_tiles() override { map_view().redraw_tiles(1); }
	void refresh_map_view(uint32_t bits) override { the_main_screen().map_view_flags() |= bits; }
	void remove_tile_effect(TileEffect* effect) override { the_animator().remove_animation(effect, 1); }
	// The renderer's teardown as the map's destructor inlines it.
	void free_map_renderer(Map* map) override {
		MapRenderer* renderer = static_cast<MapRenderer*>(&map->renderer);
		renderer->free_resource_sprites();
		renderer->destroy_sprites();
	}
	void construct_map_renderer(Map* map) override { map_renderer_construct(static_cast<MapRenderer*>(&map->renderer)); }
	void destruct_map_renderer(Map* map) override { static_cast<MapRenderer*>(&map->renderer)->destruct(); }
	void redraw_tile(int32_t x, int32_t y) override { the_main_screen().redraw_tile(x, y); }
	void redraw_explored_tile(int32_t x, int32_t y) override { the_main_screen().redraw_explored_tile(x, y); }
	void draw_tile(int32_t x, int32_t y) override { the_main_screen().draw_tile(x, y, 0, 0); }
	void extend_dirty(int32_t x, int32_t y) override { the_main_screen().extend_dirty(x, y); }
	void refresh(Screen screen) override { window_refresh(form(screen)); }
	void city_changed() override {
		if (city_form_open()) the_city_form().redraw();
	}
	void city_drafted() override {
		if (engine::window_shown(static_cast<Window*>(&the_city_form()))) the_city_form().after_draft();
	}
	void spaceship_changed(bool locked) override { the_spaceship_screen().update(locked); }
	bool show_tile(int32_t x, int32_t y) override { return the_main_screen().show_tile(x, y) != 0; }
	void center_on(int32_t x, int32_t y, int32_t force, bool always) override { the_main_screen().center_on(x, y, 0, force, always); }
	void scroll_back() override {
		MainScreen* s = &the_main_screen();
		s->scroll_to(s->scroll_x, s->scroll_y, 0, 1);
	}
	void select_unit(Unit* unit, uint32_t regroup) override { the_main_screen().select_unit(unit, regroup); }
	void new_selectable_unit(int32_t owner, int32_t id) override {
		MainScreen* screen = &the_main_screen();
		if (screen->turn_waiting && owner == screen->screen_player)
			screen->selectable.insert_after(id, screen->cycle_cursor);
	}

	// ----------------------------------------------------------- animations

	void play_unit(Unit* u, int32_t kind, bool pump) override { the_animator().play_unit(u, kind, pump); }
	void run_animations() override { the_animator().run(); }
	void wait(int32_t ms, bool pump) override { the_animator().wait(ms, pump); }
	void collect_units() override { the_animator().collect_units(); }
	int32_t add_moving(Unit* u) override { return the_animator().add_moving(u); }
	void drop_moving(Unit* u) override { the_animator().drop_unit(u); }
	void forget_unit(Unit* u) override { the_animator().forget_unit(u); }
	void set_animating(bool on) override { the_animator().animating = on; }
	bool animating() override { return the_animator().animating != 0; }
	void show_battle(bool on) override {
		if (on) the_animator().battle_shown |= 1;
		else the_animator().battle_shown &= ~1;
	}
	void end_shown_battle() override {
		the_main_screen().unknown_4e94 = 1;
		show_battle(false);
	}
	void add_battle_unit(Unit* u) override { the_animator().battle_units.append(u); }
	void add_battle_effect(Animation* effect) override { the_animator().battle_effects.append(effect); }
	// Emptied as int_copy(end, end, first) leaves a vector.
	void clear_battle_units() override {
		PointerVector* units = &the_animator().battle_units;
		units->last = units->first;
	}
	void clear_battle_effects() override {
		PointerVector* effects = &the_animator().battle_effects;
		effects->last = effects->first;
	}
	int32_t moving_count() override { return the_animator().moving_count; }
	void update_animations() override { the_animator().update(); }
	void end_moves() override { the_animator().end_moves(); }
	void toggle_shaking() override {
		Animator* animator = &the_animator();
		animator->shaking = !animator->shaking;
	}
	void keep_cursor() override { the_animator().keep_cursor = 1; }

	// ------------------------------------------------------------ the turns

	int32_t front_end(bool loaded) override {
		no_game_running() = 1;
		return game_start(loaded);
	}
	void game_running() override { no_game_running() = 0; }
	void start_turns() override { the_main_screen().start_turns(); }
	void lay_out_advisor_map() override { the_advisor_map_view().lay_out(0x12c, 0x91, 1); }
	void history_book_start() override { the_history_book().start(); }
	void show_main_screen(int32_t x, int32_t y) override {
		MainScreen* s = &the_main_screen();
		window_open(&s->turn_window, 0);
		engine::form_clear(static_cast<Form*>(s), window_hidden);
		the_main_gui().start();
		Unit* selected(s->current_unit_holder.current_unit);
		if (selected) s->center_on(selected->x, selected->y, 0, 0, 0);
		else s->center_on(x, y, 0, 0, 0);
	}
	void debug_start() override { the_main_screen().debug_start(); }
	void start_turn_timer() override {
		MainScreen* s = &the_main_screen();
		engine::timer_set(&s->turn_timer, &main_screen_timer_tick, s, 30000, 5);
	}
	void stop_turn_timer() override { engine::timer_stop(&the_main_screen().turn_timer); }
	bool turn_waiting() override { return the_main_screen().turn_waiting != 0; }
	void set_turn_waiting(bool waiting) override { the_main_screen().turn_waiting = waiting; }
	void history_book(int32_t era) override { the_history_book().turn(era); }
	void hide_main() override {
		MainScreen* s = &the_main_screen();
		engine::form_clear(static_cast<Form*>(s), window_hidden);
		engine::form_clear(&s->turn_window, window_hidden);
		the_main_gui().close_gui(0);
	}
	void end_messages() override { the_animator().end_messages(); }
	// The person's screens: the map's view, the main screen, the turn's
	// panels, and the log, opened or (the first time) refreshed.
	void show_turn_screens() override {
		map_view().update();
		window_refresh(static_cast<Form*>(&the_main_screen()));
		for (Form* panel : {&turn_panel_1(), &turn_panel_2(), &turn_panel_3()})
			panel->open(0);
		uint8_t& log_shown = the_main_screen().main_gui_open();
		if (!log_shown) {
			log_shown = 1;
			static_cast<Window*>(&the_main_gui())->refresh();
		} else {
			window_open(static_cast<Window*>(&the_main_gui()), 0);
		}
	}
	void end_human_turn() override { the_main_screen().end_human_turn(); }
	void skip_if_sitting_out(int32_t player) override {
		MainScreen* s = &the_main_screen();
		if (s->player_sits_out(player)) s->skip_units(player);
	}
	void pause_input() override { input_pause(); }
	void resume_input() override { input_resume(); }
	// The log closed whole, then the turn's window cleared to its surface's
	// colour (0xff without one) and closed.
	void leave_main() override {
		the_main_gui().close_gui(1);
		Form* turn_window = &the_main_screen().turn_window;
		engine::WindowSurface* surface = static_cast<engine::WindowSurface*>(turn_window->jgl_surface);
		const uint32_t state = surface ? surface->get_clear_colour() : 0xffu;
		engine::form_clear(turn_window, state);
		window_close(&the_main_screen().turn_window);
	}

	DataIO* console_record() override { return &civ3::console_record(); }
	DataIO* foreign_advisor_record() override { return &civ3::ui::faxx_record(); }
	bool loading() override { return civ3::loading_game() != 0; }
	void set_loading(bool loading) override { civ3::loading_game() = loading ? 1 : 0; }
	void set_tech_tree_theft(int32_t thief, int32_t victim) override {
		civ3::technology_thief() = thief;
		civ3::technology_victim() = victim;
	}
	void add_list_defaults_flags(uint32_t bits) override { civ3::unknown_0074cf90() |= bits; }

	// ------------------------------------------------- the game's lifecycle

	void send_session_setup() override { the_mp_session().send_game_setup(0); }

	void start_fonts() override { interface_start_up(); }
	void start_up_screens(Scenario* scenario) override { screens_start_up(scenario); }
	void start_up_advisor_words() override { advisor_words_start_up(); }
	void load_scenario_art(bool keep) override;
	void free_scenario_art() override;
	void reset_palace_view() override { the_palace_view().reset_style(); }
	void set_popup_script(const char* path) override { script_set_path(path); }
	void scenario_screen_open(int32_t scenarios) override {
		scenario_screen_ = make_owned_window<ScenarioScreen>();
		scenario_screen_construct(&(*scenario_screen_), scenarios);
	}
	char* scenario_screen_run() override {
		ScenarioScreen* screen = &(*scenario_screen_);
		screen->run_screen();
		return screen->path.ptr();
	}
	void scenario_screen_close() override {
		(*scenario_screen_).destruct();
		scenario_screen_.reset();
	}
	void reset_animations() override { the_animator().reset(); }
	void reset_screens() override {
		the_diplomacy_form().reset_form();
		the_domestic_advisor().reset_for_game();
		the_trade_advisor().reset_for_game();
		the_military_advisor().reset_for_game();
		the_foreign_advisor().reset_for_game();
		the_culture_advisor().reset_for_game();
	}
	bool turns_started() override { return the_main_screen().city_font != nullptr; }
	void new_game() override { the_main_screen().new_game(); }
	void reset_main_screen() override {
		MainScreen* s = &the_main_screen();
		s->site_unit = -1;
		s->reset_units();
		for (uint32_t k = 0; k < 4; ++k) s->dirty_area[k] = -1;
	}
	void show_grid() override {
		if (grid_shown() == 0) the_map_renderer().toggle_grid();
	}

private:
	// The research's context menu and list of techs while it chooses.
	OwnedWindow<ContextMenu> research_menu_;
	std::unique_ptr<CivilopediaPicker> research_list_;
	Picker* research_list() const { return &(*research_list_); }
	// The player setup screen while a new game has it open.
	OwnedWindow<PlayerSetup> player_setup_;
	// The file window while a Save or Load dialog has it open.
	OwnedWindow<FileWindow> file_window_;
	FileWindow* file_window() const { return &(*file_window_); }
	// The scenario screen while a load has it open.
	OwnedWindow<ScenarioScreen> scenario_screen_;

	// Each screen's form, whose window is its first part.
	static Form* form(Screen screen) {
		switch (screen) {
		case Screen::main: return static_cast<Form*>(&the_main_screen());
		case Screen::main_gui: return static_cast<Form*>(&the_main_gui());
		case Screen::city: return static_cast<Form*>(&the_city_form());
		case Screen::diplomacy: return static_cast<Form*>(&the_diplomacy_form());
		case Screen::advisors: return static_cast<Form*>(&the_advisors());
		case Screen::aerial: return &the_aerial_view();
		case Screen::spaceship: return &the_spaceship_screen();
		case Screen::popup: return static_cast<Form*>(static_cast<::civ3::Popup*>(get_popup_form()));
		case Screen::busy_cursor: return static_cast<Form*>(the_main_screen().cursor_object());
		}
		return nullptr;
	}
};

// A notice's click: the advisor that the summary opens, or nothing.
void GameInterface::notice(const char* key, game::NoticeAction action) {
	NoticeAction call{};
	switch (action) {
	case game::NoticeAction::none: break;
	case game::NoticeAction::culture_advisor: call = &summary_open_culture_advisor; break;
	case game::NoticeAction::foreign_advisor: call = &summary_open_foreign_advisor; break;
	}
	the_main_gui().show_notice(key, call);
}

// A picture of the popup's grid under `kind`, kept as the popup's own where
// it has none yet.
void GameInterface::popup_picture(PopupForm* form, PopupPicture, int32_t, int32_t kind) {
	Sprite* sprite = &art_assets::embassy_picture();
	ChoiceGrid* grid = form->popup->picture_grid();
	form->popup->unknown_13d8 = grid->pictures.count == 0 ? sprite : nullptr;
	popup_picture_set(grid, sprite, nullptr, kind);
}

// Each load followed by its step of the load's progress.
void GameInterface::load_scenario_art(bool keep) {
	const auto step = [] { the_main_gui().log_progress(1, nullptr); };
	unit_art_load_palettes(&the_unit_art());
	step();
	interface_load_art();
	step();
	the_citizen_art().load();
	step();
	the_main_screen().load_leaders();
	step();
	the_city_form().load_art();
	step();
	the_advisors().load_all();
	step();
	the_diplomacy_form().load_tables();
	step();
	the_civilopedia().read(::civ3::source_literals::str_civilopedia_file.ptr(), ::civ3::source_literals::str_pedia_icons.ptr(),
	                       static_cast<uint8_t>(keep));
	step();
	the_history_book().load_art();
	step();
	the_main_gui().load_art();
	step();
}

// The engine's texts and sound go between the screens' art and the
// interface's, as the original lets go of them.
void GameInterface::free_scenario_art() {
	the_advisors().free_art();
	engine::form_reset(&the_palace_view());
	the_civilopedia().clear();
	engine::text_labels_free();
	engine::string_pool_clear(&the_text_buffer());
	the_aerial_view().free_art();
	engine::engine_zero();
	interface_art_free();
	improvement_art_free();
	combo_art_free();
	the_main_screen().save_scroll_speed();
}

} // namespace

void install_interface() {
	static GameInterface ui;
	game::set_interface(ui);
}

} // namespace civ3::ui
