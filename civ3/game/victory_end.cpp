// End-of-game sequence, retirement, victory movies, and end-screen handlers.

#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/movies.h"
#include "civ3/engine/rectangle.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/text.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/dates.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/install.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/victory.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/layer.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/screen_views.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/victory_status.h"
#include "platform/timer.h"

#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_end_game_loss, "END_GAME_LOSS");
CIV3_STRING(str_end_game_win, "END_GAME_WIN");
CIV3_STRING(str_race_movie, "Art\\Movies\\race.bik");
CIV3_STRING(str_really_retire, "REALLYRETIRE");
CIV3_STRING(str_time_taken_suffix, "_TT");
CIV3_STRING(str_turn_limit_suffix, "2");
CIV3_STRING(str_victory_movie_file, "Art\\Movies\\victory_movie.bik");

} // namespace source_literals
} // namespace

namespace {

using civ3::Bytes;
using civ3::Field;
using civ3::Game;
using civ3::Player;
using civ3::gaddr;
constexpr uint32_t none = 0xFFFFFFFFu;
constexpr int32_t player_count = int32_t{Player::count};
constexpr uint32_t point_games = 0x26000;
constexpr uint32_t prefs_credits_music = 0x8, prefs_fade_music = 0x1;
constexpr uint32_t debug_no_score = 0x4, debug_network_bits = 0xc;
constexpr int32_t victory_label[] = {0, 3, 4, 2, 1, 0, 3, 5, 6};
constexpr int32_t defeat_label[] = {1, 4, 5, 3, 2, 7, 0, 6, 8};
constexpr int32_t other_victory_label = 3, other_defeat_label = 0;
constexpr int32_t ms_per_second = 1000, sixty = 60;
constexpr uint32_t setup_own_rules = 2;
constexpr uint32_t fade_ms = 2000;

CIV3_GLOBAL(campaign_scenario_path, scenario_file, char[0x104]);
CIV3_GLOBAL(campaign_screen, campaign_screen, civ3::CampaignScreen);
CIV3_GLOBAL(replay_screen, replay_screen, civ3::ReplayScreen);
CIV3_GLOBAL(high_scores, hall_of_fame, civ3::HallOfFame);
CIV3_GLOBAL(credits_playlist, credits_music, civ3::SoundProxy);
CIV3_GLOBAL(menu_playlist, menu_music, civ3::SoundProxy);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
Player player_at(int32_t p) { return civ3::player(u32(p)); }
int32_t id_of(int32_t p) { return player_at(p).id(); }
bool in_game(int32_t id) { return (civ3::the_game().player_bits() & bit(id)) != 0; }
bool human(int32_t id) { return (civ3::the_game().human_players() & bit(id)) != 0; }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

void append(gaddr<const char> text) {
	civ3::bytes_of(civ3::temp_str()).strcat(Bytes(text));
}

civ3::gaddr<char> label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[offset / sizeof(uint32_t)].get());
}
civ3::gaddr<char> leader_name(const Player& p) { return civ3::players::leader_name(p); }

void construct_popup(civ3::GamePopup popup) {
	civ3::ui::construct_game_popup(popup);
}
int32_t show(civ3::Popup popup) {
	return civ3::ui::popup_show(popup, 0, 0);
}

int32_t units_at(const civ3::Date& date, int32_t turn) {
	return civ3::date::units_at_turn(date, u32(turn));
}

void add_bonus(const Game& game, const civ3::Date& date, int32_t winner) {
	Field<float> score = player_at(winner).score();
	const float before = score.get();
	const int32_t now = units_at(date, game.turn());
	const int32_t limit = units_at(date, game.turn_limit());
	score = static_cast<float>(
		static_cast<double>(static_cast<int32_t>(u32(minus(limit, now)) * u32(plus(game.difficulty(), 1)))) +
		static_cast<double>(before));
}

void time_taken(const Game& game) {
	if (multiplayer() || game.is_offline_mp() || civ3::save_minor() < 5) return;
	append(::source_literals::str_time_taken_suffix.ptr());
	const uint32_t now = platform::timer::ticks();
	const uint32_t last = game.ticks_at_save();
	game.play_time() += now > last ? now - last : now - last - 1;
	game.ticks_at_save() = platform::timer::ticks();
	const int32_t seconds = static_cast<int32_t>(game.play_time().get()) / ms_per_second;
	civ3::engine::text_param_int(0, seconds / sixty / sixty);
	civ3::engine::text_param_int(1, seconds / sixty % sixty);
	civ3::engine::text_param_int(2, seconds % sixty);
}

void show_end_popup(const Game& game, const civ3::Date& date, ::civ3::Popup form, int32_t kind, int32_t winner) {
	const bool won = winner == screen_player() && kind != Game::end_retirement;
	if (kind != Game::end_retirement && kind != Game::end_score) add_bonus(game, date, winner);
	const bool known = u32(kind) < std::size(victory_label);
	civ3::temp_str().bytes()[0] = 0;
	if (won) {
		append(::source_literals::str_end_game_win.ptr());
		if (kind == Game::end_score) append(::source_literals::str_turn_limit_suffix.ptr());
		const int32_t k = known ? victory_label[kind] : other_victory_label;
		civ3::engine::text_param_string(0, label(civ3::labels::victories + 4 * u32(k)), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_string(1, leader_name(player_at(winner)), static_cast<int32_t>(none), static_cast<int32_t>(none));
	} else {
		append(::source_literals::str_end_game_loss.ptr());
		const int32_t k = known ? defeat_label[kind] : other_defeat_label;
		const bool humiliating = static_cast<int32_t>(civ3::crt::rand()) % 2 != 0;
		const uint32_t first = humiliating ? civ3::labels::humiliating_losses : civ3::labels::embarrassing_defeats;
		civ3::engine::text_param_string(0, label(first + 4 * u32(k)), static_cast<int32_t>(none), static_cast<int32_t>(none));
	}
	time_taken(game);
	form.set_script_text(civ3::script_path().ptr(), civ3::temp_str().ptr(), static_cast<int32_t>(none), 0, 0, 0);
	show(form);
}

template <auto Construct, auto Destroy, class Item, size_t N>
void construct_array(const civ3::Array<Item, N>& items) {
	civ3::crt::eh_vector_constructor_iterator(items.ptr(), sizeof(typename Item::Layout), N, civ3::code_of<Construct>(), civ3::code_of<Destroy>());
}

template <auto Destroy, class Item, size_t N>
void destruct_array(const civ3::Array<Item, N>& items) {
	civ3::crt::eh_vector_destructor_iterator(items.ptr(), sizeof(typename Item::Layout), N, civ3::code_of<Destroy>());
}

void destruct_member(civ3::Sprite sprite) {
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(sprite);
}

// 0x004f1990
void destruct_victory_screen(civ3::VictoryScreen screen) {
	for (const civ3::Sprite sprite : {screen.bubble_top(), screen.bubble_middle(), screen.bubble_bottom(), screen.loved()})
		destruct_member(sprite);
	destruct_array<&civ3::engine::sprite_destruct>(screen.leader_pictures());
	destruct_member(screen.picture());
	civ3::engine::form_destruct(screen.form());
}

void show_rank_view() {
	using namespace civ3::engine;
	civ3::storage_t<civ3::RankView> view_storage{};
	const civ3::RankView view = civ3::local_view<civ3::RankView>(view_storage);
	form_construct(view.form());
	sprite_construct(view.background());
	construct_array<&sprite_construct, &sprite_destruct>(view.banners());
	construct_array<&sprite_construct, &sprite_destruct>(view.bulbs());
	construct_array<&flc_construct, &flc_destruct>(view.flcs());
	construct_array<&flc_player_construct, &flc_player_destruct>(view.players());
	view.form().window().vtable() = CIV3_VTABLE(rank_view_vtable);
	view.form().surface().vtable() = CIV3_VTABLE(rank_view_part_vtable);
	civ3::ui::rank_view_show(view);
	destruct_array<&flc_player_destruct>(view.players());
	destruct_array<&flc_destruct>(view.flcs());
	destruct_array<&sprite_destruct>(view.bulbs());
	destruct_array<&sprite_destruct>(view.banners());
	destruct_member(view.background());
	form_destruct(view.form());
}

void add_campaign_win(const Game& game) {
	const int32_t screen = screen_player();
	if (screen != game.winner() || game.end_kind() == Game::end_retirement) return;
	const int32_t campaign = civ3::the_scenario().game_setup().unknown_1b94();
	if (!campaign) return;
	civ3::storage_t<char[0x104]> name_storage{};
	const Bytes name = civ3::bytes_of(civ3::local_view<char[0x104]>(name_storage));
	const std::string_view file = campaign_scenario_path().get();
	const std::string_view basename = file.substr(file.rfind('\\') + 1);
	name.copy(basename.data(), basename.size());
	name.at<uint8_t>(static_cast<uint32_t>(basename.size())) = 0;
	if (const size_t dot = basename.rfind('.'); dot != std::string_view::npos)
		name.at<uint8_t>(static_cast<uint32_t>(dot)) = 0;
	int32_t score;
	if (game.flags() & point_games) {
		score = civ3::player(screen).victory_points()[0];
	} else {
		score = civ3::ftol(static_cast<double>(player_at(screen).score().get()));
	}
	const int32_t race = civ3::player(screen).race();
	const civ3::CampaignRecord record = civ3::the_campaign_record();
	if (!civ3::hall_of_fame::record_add(record, campaign, name.ptr<const char>(), race, score, int32_t{civ3::player(screen).difficulty()}, int32_t{game.end_kind()}, race))
		return;
	if (civ3::hall_of_fame::record_all_won(record))
		civ3::main_screen::victory_movie(civ3::the_main_screen(), 0);
	civ3::hall_of_fame::screen_show(campaign_screen(), 0);
}

void show_end_screens(const Game& game, int32_t kind, int32_t winner) {
	bool clear = civ3::the_scenario().game_setup().debug_mode() != 0;
	if (!clear) {
		if (multiplayer()) game.debug_bits() &= ~debug_network_bits;
		clear = (game.debug_bits() & debug_no_score) != 0;
	}
	if (clear) player_at(screen_player()).score() = 0.0f;

	civ3::storage_t<civ3::VictoryScreen> screen_storage{};
	const civ3::VictoryScreen screen = civ3::local_view<civ3::VictoryScreen>(screen_storage);
	civ3::engine::form_construct(screen.form());
	civ3::engine::sprite_construct(screen.picture());
	construct_array<&civ3::engine::sprite_construct, &civ3::engine::sprite_destruct>(screen.leader_pictures());
	for (const civ3::Sprite sprite : {screen.loved(), screen.bubble_bottom(), screen.bubble_middle(), screen.bubble_top()})
		civ3::engine::sprite_construct(sprite);
	screen.form().window().vtable() = CIV3_VTABLE(victory_screen_vtable);
	screen.form().surface().vtable() = CIV3_VTABLE(victory_screen_part_vtable);
	civ3::ui::victory_screen_show(screen, kind, winner);
	civ3::ui::replay_screen_show(replay_screen());
	civ3::ui::demographics_show(civ3::net::screens::demographics());
	civ3::ui::victory_status_show(civ3::net::screens::victory_status());
	if (!civ3::the_scenario().game_setup().unknown_1a72().get()) show_rank_view();

	if (!civ3::game::has_setup_kind(civ3::the_game(), setup_own_rules)) {
		const bool won = game.winner() == screen_player() && game.end_kind() != Game::end_retirement;
		const civ3::HallOfFame hall = high_scores();
		civ3::hall_of_fame::scores_write(hall, int32_t{game.end_kind()}, int32_t{won});
		civ3::hall_of_fame::hall_show(hall);
	}
	add_campaign_win(game);
	if (civ3::the_new_game().preferences() & prefs_fade_music) {
		civ3::engine::sound_fade_out(menu_playlist(), fade_ms);
		civ3::engine::sound_fade_out(credits_playlist(), fade_ms);
	}

	destruct_victory_screen(screen);
}

void stop_map_music() {
	if (const civ3::SoundProxy music = *civ3::map_music()) music.stop();
}

bool in_close_box(civ3::VictoryScreen self, civ3::UiRect rect, int32_t x, int32_t y) {
	const int32_t top = (civ3::the_scenario().screen_height() - self.picture().height()) / 2 + 0xf;
	const int32_t left = (civ3::the_scenario().screen_width() - self.picture().width()) / 2 + 0x3cc;
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + 0x2a;
	rect.bottom() = top + 0x2a;
	return platform::rect::contains(civ3::rect_storage(rect), u32(x), u32(y)) != 0;
}

} // namespace

namespace civ3::victory {

void end(int32_t kind, int32_t winner) {
	const Game game = the_game();
	civ3::storage_t<Date> date_storage{};
	const Date date = civ3::local_view<Date>(date_storage);
	civ3::engine::dataio_construct(date.as<civ3::DataIO>());
	date.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(date);
	Field<uint8_t> running = the_mp_object().game_end_running();
	if (multiplayer()) {
		if (running) {
			civ3::engine::dataio_destruct(date.as<civ3::DataIO>());
			return;
		}
		running = 1;
	}
	ui::close_popups(true);
	const civ3::Popup form(civ3::ui::get_popup_form());
	if (game.is_offline_mp() && kind != Game::end_retirement && human(id_of(winner)) && winner != screen_player())
		civ3::the_main_screen().screen_player() = winner;
	const uint32_t counted = the_history().players();
	if (counted & (counted - 1)) {
		civ3::engine::timer_stop(civ3::the_main_screen().turn_timer());
		stop_map_music();
		if (the_new_game().preferences() & prefs_credits_music) civ3::engine::sound_play(credits_playlist());
		show_end_popup(game, date, form, kind, winner);
		show_end_screens(game, kind, winner);
	}
	if (multiplayer()) running = 0;
	civ3::engine::dataio_destruct(date.as<civ3::DataIO>());
}

void screen_mouse_move(VictoryScreen self, int32_t x, int32_t y) {
	civ3::storage_t<UiRect> ui_rect_storage{};
	if (in_close_box(self, civ3::local_view<UiRect>(ui_rect_storage), x, y)) {
		if (self.hovered() == VictoryScreen::close_box) return;
		if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
		self.hovered() = VictoryScreen::close_box;
	} else {
		if (self.hovered() == -1) return;
		self.hovered() = -1;
	}
	self.form().window().refresh();
}

void screen_click(VictoryScreen self, int32_t x, int32_t y) {
	civ3::storage_t<UiRect> ui_rect_storage{};
	if (!in_close_box(self, civ3::local_view<UiRect>(ui_rect_storage), x, y)) return;
	civ3::game::play_sound_effect(1);
	self.done() = 1;
}

int32_t screen_key_down(VictoryScreen self, uint32_t, uint32_t key) {
	if (key == 0xd) {
		self.next_change() = platform::timer::milliseconds();
	} else if (key == 0x1b) {
		civ3::game::play_sound_effect(1);
		self.done() = 1;
	}
	return 0;
}

} // namespace civ3::victory

namespace civ3::main_screen {

void victory_movie(MainScreen screen, uint8_t race) {
	MoviePlayer::Layout playback{};
	const MoviePlayer player = civ3::native_view<MoviePlayer>(playback);
	civ3::storage_t<char[0x104]> path_storage{};
	const Bytes path = civ3::bytes_of(civ3::local_view<char[0x104]>(path_storage));
	civ3::game::game_cleanup();
	civ3::engine::movie_player_construct(player);
	player.window() = civ3::jgl_object_ptr()->window_handle();
	civ3::install::min_install();
	const gaddr<const char> movie = race ? ::source_literals::str_race_movie.ptr() : ::source_literals::str_victory_movie_file.ptr();
	const gaddr<char> file = paths::scenario_resolve(the_scenario(), movie, false);
	path.strcpy(Bytes(file));
	const civ3::JglObject graphics = *civ3::jgl_object_ptr();
	const auto clear = [&](civ3::Form form) {
		civ3::engine::form_clear(form, 0x80000000u);
	};
	const auto fade = [&](uint32_t from, uint32_t to) {
		if (const civ3::SoundProxy music = *civ3::map_music()) music.set_fade_parameters(from, to, 0x7d0);
	};
	civ3::engine::pump_messages_idle();
	const civ3::Form form = screen.as<civ3::Form>();
	clear(form);
	form.window().present();
	fade(0, 0xffffffffu);
	civ3::engine::pump_messages_idle();
	const auto play = [&](int32_t x, int32_t y) {
		const gaddr<void> sound = civ3::engine::sound_wave_device_direct_sound(civ3::the_sound_wave_manager());
		civ3::engine::movie_player_play(player, path.ptr<const char>(), x, y, sound);
	};
	if (graphics.set_movie_mode(0x280, 0x1e0) == 0) {
		play(0, 0x3c);
		civ3::jgl_object_ptr()->restore_movie_mode();
	} else {
		const int32_t height = civ3::the_scenario().screen_height(), width = civ3::the_scenario().screen_width();
		play((width - 0x280) / 2, (height - 0x168) / 2);
	}
	fade(0xffffffffu, 0);
	clear(form);
	if (multiplayer()) clear(screen.turn_window());
	civ3::engine::pump_messages_idle();
	civ3::engine::movie_player_destruct(player);
}

void retire(MainScreen screen) {
	const Game game = the_game();
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	construct_popup(popup);
	// Explicitly calls the base Popup slot despite GamePopup's override.
	using ScriptText = uint32_t(civ3::Popup, gaddr<const char>, gaddr<const char>, int32_t, uint32_t, uint32_t, uint32_t);
	const auto base_text = civ3::class_method<ScriptText>(CIV3_VTABLE(popup_vtable), civ3::Popup::text_slot);
	base_text(popup.popup(), civ3::script_path().ptr(), ::source_literals::str_really_retire.ptr(), -1, 0u, 0u, 0u);
	if (show(popup.popup()) != 0) {
		Field<uint8_t> back = civ3::net::net_globals::back_to_menu();
		Field<int32_t> quit = civ3::quit_game();
		back = 1;
		quit = 1;
		if (game.is_offline_mp()) {
			for (int32_t k = 1; k < player_count; ++k) {
				const int32_t id = id_of(k);
				if (k != screen_player() && human(id) && in_game(id)) {
					quit = 0;
					back = 0;
				}
			}
		}
		int32_t winner = -1;
		double best = static_cast<double>(::civ3::source_literals::float_minus_1.get());
		for (int32_t k = player_count - 1; k >= 1; --k) {
			if (k > game.last_player()) continue;
			const double s = static_cast<double>(player_at(k).score().get());
			if (!(best < s)) continue;
			best = s;
			winner = k;
		}
		civ3::engine::timer_stop(screen.turn_timer());
		stop_map_music();
		const int32_t was = game.end_kind();
		game.end_kind() = Game::end_retirement;
		game.winner() = winner;
		if (was == Game::end_none) {
			if (multiplayer()) civ3::net::close();
			victory::end(int32_t{Game::end_retirement}, winner);
		}
		if (quit == 0) {
			screen.turn_waiting() = 0;
			players::check_elimination(player_at(screen_player()), -1, 0, true);
			game.end_kind() = Game::end_none;
		}
	}
	civ3::ui::game_popup_destruct(popup);
}

} // namespace civ3::main_screen

namespace civ3::game {

void victory_screen_destruct(VictoryScreen self) {
	destruct_victory_screen(self);
}
VictoryScreen victory_screen_delete(VictoryScreen self, uint32_t flags) {
	victory_screen_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}
VictoryScreen victory_screen_part_delete(Surface surface, uint32_t flags) {
	return victory_screen_delete(Form::from_surface(surface).as<VictoryScreen>(), flags);
}

// 0x00542e70
void victory_status_reset(VictoryStatus self) {
	const Picker picker = self.pickers()[0].picker();
	const ListBox list = picker.drop().box();
	ui::list_part_prepare(list.base());
	civ3::ui::picker_field_refresh(picker);
	engine::sprite_release(self.histograph_art());
	engine::sprite_release(self.status_art());
	self.scroll() = 0;
	int32_t listed = 0;
	for (uint32_t k = 1; k < Player::count; ++k) {
		if (!(the_history().players() & (1u << k))) continue;
		const bool all = !net::is_multiplayer() && game::has_debug_bit(the_game(), 4u);
		const uint32_t sp = u32(the_main_screen().screen_player());
		const uint32_t contact = player(sp).contact()[k];
		if (all || self.game_over() || k == sp || (contact & Player::has_contact)) ++listed;
	}
	if (listed > VictoryStatus::ranking_rows) ui::scroll_bar_reset(self.scroll_bar());
	engine::form_reset(self.form());
	self.game_over() = 0;
}

} // namespace civ3::game
