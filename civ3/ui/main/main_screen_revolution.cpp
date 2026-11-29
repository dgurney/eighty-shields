// The main screen's revolutions (civ3/include/civ3/ui/main_screen.h): the
// offer of each government a new tech allows, and the person's request of
// a revolution.

#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit_state.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/popup_text.h"
#include "civ3/net/senders.h"
#include "civ3/source_literals.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_already_revolting, "ALREADYREVOLTING");
CIV3_STRING(str_confirm_revolution, "CONFIRMREVOLUTION");
CIV3_STRING(str_revolution_not_available, "REVOLUTIONNOTAVAILABLE");

} // namespace source_literals
} // namespace

namespace {

constexpr uint32_t none = 0xFFFFFFFFu;
// The civilopedia's kind of a government's link.
constexpr uint32_t link_government = 4;
// The network's pending message (the mp object's 0x2064 on) of a new
// government.
constexpr uint32_t pending_government = 0x40;

void text_param(uint32_t i, civ3::gaddr<char> text) {
	civ3::engine::text_param_string(i, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
// The popup's picture: the government's tech's, kept in the popup unless
// it has one of its own.
void show_picture(civ3::Popup popup, civ3::Sprite picture, int32_t t) {
	const civ3::ChoiceGrid grid = popup.picture_grid();
	popup.unknown_13d8() = grid.pictures().count() == 0 ? picture.ptr() : civ3::gaddr<civ3::Sprite>(nullptr);
	civ3::ui::popup_picture_set(grid, picture.ptr(), nullptr, t);
}
// Not to be shown in a network game's AI turn.
uint32_t popup_flag() { return civ3::net::is_multiplayer() ? civ3::Popup::not_now : 0u; }

} // namespace

namespace civ3::ui {

// Outside a network game (where it is a pending message), for each
// government the tech allows: the offer of a revolution
// (NEW_GOVERNMENT_AVAILABLE) with its civilopedia entry, until it is
// answered; the second answer starts one.
void main_screen_new_government_available(gaddr<void> screen, int32_t t) {
	const auto who = [&] { return MainScreen(screen.as<MainScreen>()).screen_player().get(); };
	const Popup popup{civ3::ui::get_popup_form()};
	if (civ3::net::is_multiplayer()) {
		const civ3::MpObject deferred_owner = civ3::the_mp_object();
		deferred_owner.deferred_popup() = pending_government;
		deferred_owner.deferred_args()[0] = t;
		for (uint32_t k = 2; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
		return;
	}
	for (int32_t g = 0; g < the_scenario().government_count(); ++g) {
		if (civ3::net::is_multiplayer()) return;
		if (civ3::scenario::government(g).required_tech() != t) continue;
		const int32_t gov = player(who()).government();
		const uint32_t gender = static_cast<uint32_t>(civ3::players::leader_gender(player(who())));
		text_param(0, civ3::biq::government::leader_title(leader_titles().ptr(), gov, static_cast<int32_t>(gender)));
		text_param(2, civ3::scenario::government(player(who()).government()).name().ptr());
		const gaddr<char> name = civ3::scenario::government(g).name().ptr();
		engine::text_param_link(0, name, ui::civilopedia_link(the_civilopedia(), g, static_cast<int32_t>(link_government)));
		popup.set_script_text(script_path().ptr(), ::civ3::source_literals::str_new_government_available.ptr(), -1, 0, 0, 0);
		show_picture(popup, tech_icons()[t], t);
		int32_t answer;
		while ((answer = civ3::ui::popup_show(popup, 0, 0)) == 0)
			civ3::ui::civilopedia_open(civ3::the_civilopedia(), civ3::scenario::government(g).civilopedia().ptr(), 1);
		if (answer == 1) players::start_revolution(player(who()));
	}
}

// The screen player's request of a revolution: none in anarchy
// (ALREADYREVOLTING), none with no government but its own to go to
// (REVOLUTIONNOTAVAILABLE, counting the governments but anarchy whose tech
// it knows, its own among them), else confirmed on a popup on the stack,
// through the network in a network game. The popup's text is set through
// its vtable's slot, read from the vtable the original stores.
void main_screen_confirm_revolution(gaddr<void> screen) {
	civ3::storage_t<GamePopup> popup_local_storage{};
	const GamePopup popup_local = civ3::local_view<GamePopup>(popup_local_storage);
	const auto who = [&] { return MainScreen(screen.as<MainScreen>()).screen_player().get(); };
	const Popup popup{civ3::ui::get_popup_form()};
	const Scenario scenario = the_scenario();
	if (scenario.transition_government() == player(who()).government()) {
		engine::text_param_string(0, players::civ_noun(player(who())).as<const char>(), -1, -1);
		const uint32_t flag = popup_flag();
		civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), ::source_literals::str_already_revolting.ptr(), static_cast<int32_t>(none), nullptr, flag, nullptr);
		civ3::ui::popup_show(popup, 0, 0);
		return;
	}
	int32_t open = 0;
	for (int32_t g = 0; g < scenario.government_count(); ++g)
		if (g != scenario.transition_government() &&
		    players::has_tech(player(who()), civ3::scenario::government(g).required_tech()))
			++open;
	if (open <= 1) {
		const uint32_t flag = popup_flag();
		popup.set_script_text(civ3::script_path().ptr(), ::source_literals::str_revolution_not_available.ptr(), -1, 0, flag, 0);
		civ3::ui::popup_show(popup, 0, 0);
		return;
	}
	civ3::ui::construct_game_popup(popup_local);
	net::set_base_script_text(popup_local.popup(), ::source_literals::str_confirm_revolution.ptr());
	if (static_cast<uint32_t>(civ3::ui::popup_show(popup_local.popup(), 0, 0)) == 0) {
		if (civ3::net::is_multiplayer())
			net::start_revolution(the_mp_object(), who());
		else
			players::start_revolution(player(who()));
	}
	civ3::ui::game_popup_destruct(popup_local);
}

} // namespace civ3::ui
