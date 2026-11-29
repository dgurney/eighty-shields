// The end of a game's screens (civ3/include/civ3/ui/end_screens.h), as the
// game's end shows them in turn: the victory screen, the replay, the
// demographics, the victory status and the Historical Ranking; the high
// scores and their Hall of Fame; a campaign's win and its screen. The
// victory screen and the ranking are the end's locals, ended inline, and
// the victory screen's run: its close box, its keys and its destructors.

#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/rectangle.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/game/game.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/screen_views.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/victory_status.h"
#include "platform/timer.h"

#include <string_view>

namespace {

using civ3::Bytes;
using civ3::Game;
constexpr uint32_t point_games = 0x26000;
constexpr uint32_t prefs_fade_music = 0x1;
constexpr uint32_t setup_own_rules = 2;
constexpr uint32_t fade_ms = 2000;

CIV3_GLOBAL(campaign_scenario_path, scenario_file, char[0x104]);
CIV3_GLOBAL(campaign_screen, campaign_screen, civ3::CampaignScreen);
CIV3_GLOBAL(replay_screen, replay_screen, civ3::ReplayScreen);
CIV3_GLOBAL(high_scores, hall_of_fame, civ3::HallOfFame);
CIV3_GLOBAL(credits_playlist, credits_music, civ3::SoundProxy);
CIV3_GLOBAL(menu_playlist, menu_music, civ3::SoundProxy);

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
	const int32_t screen = civ3::ui::screen_player().get();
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
		score = civ3::ftol(static_cast<double>(civ3::player(screen).score().get()));
	}
	const int32_t race = civ3::player(screen).race();
	const civ3::CampaignRecord record = civ3::the_campaign_record();
	if (!civ3::hall_of_fame::record_add(record, campaign, name.ptr<const char>(), race, score, int32_t{civ3::player(screen).difficulty()}, int32_t{game.end_kind()}, race))
		return;
	if (civ3::hall_of_fame::record_all_won(record))
		civ3::ui::main_screen_victory_movie(civ3::the_main_screen(), 0);
	civ3::hall_of_fame::screen_show(campaign_screen(), 0);
}

bool in_close_box(civ3::VictoryScreen self, civ3::UiRect rect, int32_t x, int32_t y) {
	const int32_t top = (civ3::the_scenario().screen_height() - self.picture().height()) / 2 + 0xf;
	const int32_t left = (civ3::the_scenario().screen_width() - self.picture().width()) / 2 + 0x3cc;
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + 0x2a;
	rect.bottom() = top + 0x2a;
	return civ3::get_rect(rect).contains(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
}

} // namespace

namespace civ3::ui {

void end_screens_show(int32_t kind, int32_t winner) {
	const Game game = civ3::the_game();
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
		const bool won = game.winner() == civ3::ui::screen_player().get() && game.end_kind() != Game::end_retirement;
		const civ3::HallOfFame hall = high_scores();
		civ3::hall_of_fame::scores_write(hall.ptr(), int32_t{game.end_kind()}, int32_t{won});
		civ3::hall_of_fame::hall_show(hall);
	}
	add_campaign_win(game);
	if (civ3::the_new_game().preferences() & prefs_fade_music) {
		civ3::engine::sound_fade_out(menu_playlist(), fade_ms);
		civ3::engine::sound_fade_out(credits_playlist(), fade_ms);
	}

	destruct_victory_screen(screen);
}


void victory_screen_mouse_move(VictoryScreen self, int32_t x, int32_t y) {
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

void victory_screen_click(VictoryScreen self, int32_t x, int32_t y) {
	civ3::storage_t<UiRect> ui_rect_storage{};
	if (!in_close_box(self, civ3::local_view<UiRect>(ui_rect_storage), x, y)) return;
	civ3::game::play_sound_effect(1);
	self.done() = 1;
}

int32_t victory_screen_key_down(VictoryScreen self, uint32_t, uint32_t key) {
	if (key == 0xd) {
		self.next_change() = platform::timer::milliseconds();
	} else if (key == 0x1b) {
		civ3::game::play_sound_effect(1);
		self.done() = 1;
	}
	return 0;
}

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

} // namespace civ3::ui
