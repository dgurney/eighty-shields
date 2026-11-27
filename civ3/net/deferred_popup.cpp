// The popup that a network game shows once the screens are free
// (civ3/include/civ3/net/poll.h, show_deferred_popup).
//
// The original makes its game popup at 0x26c0 below its entry esp and its
// messages at 0x2700, with its calls below 0x272c.

#include "civ3/game/unit_state.h"
#include "civ3/net/screen_views.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/net/popup_text.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/net/poll.h"

#include <string_view>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/net/senders.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"
#include "civ3/net/mp_screens.h"

namespace civ3::net {

namespace {

using ui::Inline;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;
constexpr uint32_t depth = 0x272c;


// How the function's end inlines the game popup's destructor
// (0x0046de6c..0x0046e24e): the choices' members whole and both name lists with their bases (four clears),
// the buttons a level.
constexpr ui::GamePopupInlines end_inlines{Inline::whole, Inline::all, Inline::all, Inline::once, Inline::once};

// The deferred popup's kinds (MpObject::deferred_popup), by bit, as their
// requesters set them, in the order the original tests them.
enum Deferred : uint32_t {
	espionage = 0x1,           // a spy's report written [what: the requester]
	change_government = 0x2,   // the revolution's choice of government
	city_flag = 0x4,           // the screen player's flag 0x10, for a city of the list [what]
	meltdown = 0x8,            // a city's meltdown (city_disasters.cpp)
	wonder_change = 0x10,      // a city's wonder built elsewhere
	maintenance_short = 0x20,  // a building sold for want of gold (city_raze.cpp)
	new_government = 0x40,     // a government that a tech makes available
	disorder = 0x80,           // a city's disorder (main_screen_disorder_report)
	population_limit = 0x100,  // a city's growth that needs a building (city_growth.cpp)
	un_vote = 0x200,           // the United Nations' vote
	diplomacy = 0x400,         // an AI's pending deal (mp_open_pending_diplomacy)
	convert_city = 0x800,      // a city that converts to the screen player
	convert_city_wonder = 0x1000,
};

// The production order's kinds (City::OrderType): an improvement's and a
// unit's.
constexpr int32_t order_building = 1, order_unit = 2;
// The civilopedia's kinds of a government and a unit type.
constexpr int32_t link_government = 4, link_unit_type = 9;
// The relation that a converted city's message raises [what: 15].
constexpr int32_t converted_relation = 15;
// The preferences' bit that the population limit's "never again" sets [what].
constexpr uint32_t population_limit_off = 0x400000;
// The size of a sprite of the tech icons' array (Sprite).

struct Shower {
	rc::Cpu& c;
	MpObject self;
	GamePopup popup;

	Popup form() const { return popup.as<Popup>(); }
	City city(int32_t id) const { return City(c, the_city_list(c).object(id).as<City>()); }
	void param(uint32_t i, gaddr<char> text) { civ3::direct_at<civ3::engine::text_param_string>(c, depth, i, text,
		static_cast<int32_t>(none), static_cast<int32_t>(none)); }
	void link(uint32_t i, gaddr<char> text, int32_t link) { civ3::direct_at<civ3::engine::text_param_link>(c, depth, i,
		text, link); }
	// The text of the script's key, through the popup's vtable's slot.
	void text(gaddr<const char> key, uint32_t flags = 0) {
		popup.as<::civ3::Popup>().set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, static_cast<int32_t>(none), 0, flags, 0);
	}
	int32_t show() { return direct_at<ui::popup_show>(c, depth, form(), 0, 0); }
	// The leader's title of a player's government.
	void title(uint32_t i, int32_t player_index) {
		const Player p = player(c, u32(player_index));
		const int32_t government = p.government();
		const int32_t gender = direct_at<players::leader_gender>(c, depth, p);
		param(i, direct_at<biq::government::leader_title>(c, depth, civ3::leader_titles(c).ptr(), government, gender));
	}
	gaddr<char> building_name(int32_t b) const {
		return civ3::the_scenario(c).buildings()[u32(b)].name().ptr();
	}
	gaddr<char> unit_type_name(int32_t t) const {
		return civ3::the_scenario(c).unit_types()[u32(t)].name().ptr();
	}
	biq::Government government(int32_t g) const { return civ3::the_scenario(c).governments()[u32(g)]; }
	int32_t building_link(int32_t b) {
		const int32_t kind = static_cast<int32_t>(direct_at<biq::building::civilopedia_kind>(c, depth, u32(b)));
		return direct_at<ui::civilopedia_link>(c, depth, screens::civilopedia(c), b, kind);
	}
	// Sent through mp_send_to_all of the network object, or with its test
	// inlined.
	void send(MessageHead m) { direct_at<send_message_to_all>(c, depth, the_mp_object(c), m); }
	void send_inlined(MessageHead m) { send_to_all(c, depth, the_mp_object(c), m); }

	void show_espionage();
	void show_change_government();
	void show_meltdown(City city);
	void show_wonder_change();
	void show_maintenance_short();
	void show_new_governments();
	void show_disorder();
	void show_population_limit();
	void show_un_vote();
	void show_diplomacy();
	void show_convert_city(bool wonder, City city);
};

// A message of a player's dword (kinds 0x2a, 0x2b, 0x2c) and of four dwords
// (0x0f, 0x36, 0x4e), and a city's capture (0x6c): the layouts that their
// handlers read.
struct OneMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t value;                     // 0x30
};
static_assert(sizeof(OneMessageLayout) == 0x34);
struct OneMessage : View<OneMessage, OneMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, value)
};
struct TwoMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t first;                     // 0x30
	int32_t second;                    // 0x34
};
static_assert(sizeof(TwoMessageLayout) == 0x38);
struct TwoMessage : View<TwoMessage, TwoMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, first, second)
};
struct FourMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t values[4];                 // 0x30
};
static_assert(sizeof(FourMessageLayout) == 0x40);
struct FourMessage : View<FourMessage, FourMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, values)
};

void Shower::show_espionage() {
	direct_at<ui::popup_form_set_text>(c, depth, form(), civ3::script_path(c).ptr().as<const char>(),
	                                   ::civ3::source_literals::str_writing.ptr().as<const char>(), -1, nullptr, 0u, nullptr);
	if (show() == 0) direct_at<ui::espionage_screen_open>(c, depth, screens::espionage_screen(c), -1);
}

void Shower::show_change_government() {
	direct_at<ui::popup_form_set_text>(c, depth, form(), civ3::script_path(c).ptr().as<const char>(),
	                                   ::civ3::source_literals::str_change_government.ptr().as<const char>(), -1, nullptr, 0x40u, nullptr);
	const Scenario s = the_scenario(c);
	int32_t offered = 0;
	for (int32_t g = 0; g < s.government_count(); ++g) {
		if (g == s.transition_government()) continue;
		const Player p = player(c, u32(screen_player(c)));
		if (!direct_at<players::has_tech>(c, depth, p, government(g).required_tech().get())) continue;
		direct_at<ui::popup_add_choice>(c, depth, popup.popup().choices(),
		                                government(g).name().ptr().as<const char>(), g);
		++offered;
	}
	if (!offered) return;
	const int32_t chosen = show();
	if (chosen < 0) return;
	TwoMessage::Layout storage{};
	const TwoMessage m = make_message<TwoMessage>(c, storage, MessageKind::government);
	m.first() = screen_player(c);
	m.second() = chosen;
	direct_at<send_message_to_all>(c, depth, self, m.head());
}

void Shower::show_meltdown(City city) {
	param(0, city.name().ptr());
	text(::civ3::source_literals::str_meltdown.ptr());
	if (show() == 1) direct_at<cities::zoom_to>(c, depth, city, 0);
}

void Shower::show_wonder_change() {
	const int32_t kind = self.deferred_args()[1], was = self.deferred_args()[0];
	const int32_t wonder = self.deferred_args()[2];
	const City city = this->city(self.deferred_args()[3]);
	if (!city) return;
	param(0, city.name().ptr());
	link(0, building_name(wonder), building_link(wonder));
	if (kind == order_building)
		link(1, building_name(was), building_link(was));
	else if (kind == order_unit)
		link(1, unit_type_name(was),
		     direct_at<ui::civilopedia_link>(c, depth, screens::civilopedia(c), was, link_unit_type));
	text(::civ3::source_literals::str_wonderchange.ptr());
	if (show() == 0) direct_at<cities::zoom_to>(c, depth, city, 0);
}

void Shower::show_maintenance_short() {
	const int32_t building = self.deferred_args()[0];
	const City city = this->city(self.deferred_args()[1]);
	if (!city) return;
	param(0, building_name(building));
	param(1, city.name().ptr());
	text(::civ3::source_literals::str_maintshort.ptr());
	if (show() == 1)
		direct_at<ui::civilopedia_open>(c, depth, screens::civilopedia(c), ::civ3::source_literals::str_gcon_treasury.ptr(),
		                                uint8_t{1});
}

// Each government that the tech makes available, a popup of its own.
void Shower::show_new_governments() {
	const int32_t tech = self.deferred_args()[0];
	const Scenario s = the_scenario(c);
	for (int32_t g = 0; g < s.government_count(); ++g) {
		if (government(g).required_tech() != tech) continue;
		title(0, screen_player(c));
		const int32_t current = player(c, u32(screen_player(c))).government();
		param(2, government(current).name().ptr());
		link(0, government(g).name().ptr(),
		     direct_at<ui::civilopedia_link>(c, depth, screens::civilopedia(c), g, link_government));
		text(::civ3::source_literals::str_new_government_available.ptr());
		// The popup's picture: the tech's icon, kept unless it has one of
		// its own.
		const gaddr<Sprite> icon = civ3::tech_icons(c)[u32(tech)].ptr();
		const ChoiceGrid grid = form().picture_grid();
		form().unknown_13d8() = grid.pictures().count() == 0 ? icon : gaddr<Sprite>(nullptr);
		direct_at<ui::popup_picture_set>(c, depth, grid, icon, gaddr<const char>(nullptr), tech);
		const int32_t answer = show();
		if (answer == 0) {
			direct_at<ui::civilopedia_open>(c, depth, screens::civilopedia(c), government(g).civilopedia().ptr(),
			                                uint8_t{1});
		} else if (answer == 1) {
			const int32_t screen = screen_player(c);
			OneMessage::Layout storage{};
			const OneMessage m = make_message<OneMessage>(c, storage, MessageKind::start_revolution);
			m.value() = screen;
			send(m.head());
		}
	}
}

// The script's key of a disorder's report, as main_screen_disorder_report
// builds it in temp_str.
void append(rc::Cpu& c, std::string_view s) {
	const Bytes text = civ3::bytes_of(civ3::temp_str(c));
	const Bytes end = text + static_cast<uint32_t>(text.str().size());
	if (!s.empty()) end.copy(s.data(), s.size());
	end.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

void Shower::show_disorder() {
	const City city = this->city(self.deferred_args()[1]);
	if (!city) return;
	title(0, screen_player(c));
	param(1, city.name().ptr());
	const bool entertainers = direct_at<cities::can_add_specialist>(c, depth, city, false);
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, entertainers ? "DISORDER_REPORT_ENTERTAINERS" : "DISORDER_REPORT");
	const int32_t war =
	    int32_t{city.unhappiness()[City::unhappy_aggression]} + int32_t{city.unhappiness()[City::unhappy_war_weariness]};
	if (war > 0 && war >= direct_at<cities::citizens_in_mood>(c, depth, city, 2) / 2) append(c, "_WAR");
	text(civ3::temp_str(c).ptr());
	switch (show()) {
	case 1: {
		const int32_t id = city.id();
		OneMessage::Layout storage{};
		const OneMessage m = make_message<OneMessage>(c, storage, MessageKind::city_restore_order);
		m.value() = id;
		send(m.head());
		break;
	}
	case 2: direct_at<cities::zoom_to>(c, depth, city, 0); break;
	default: break;
	}
}

void Shower::show_population_limit() {
	const int32_t building = self.deferred_args()[0];
	const City city = this->city(self.deferred_args()[1]);
	if (!city || !direct_at<cities::can_build_improvement>(c, depth, city, building, 1u)) return;
	const int32_t order = city.order().id(), kind = city.order().type();
	if (direct_at<cities::queue_has>(c, depth, city, order_building, building)) return;
	if (kind == order_building && order == building) return;
	title(0, screen_player(c));
	param(1, city.name().ptr());
	param(2, building_name(building));
	if (kind == order_building) param(3, building_name(order));
	else if (kind == order_unit) param(3, unit_type_name(order));
	text(::civ3::source_literals::str_population_limit.ptr());
	switch (show()) {
	case 0:
		if (direct_at<cities::confirm_production_switch>(c, depth, city, order_building, building)) {
			const uint8_t owner = city.owner();
			const int32_t id = city.id();
			FourMessage::Layout storage{};
			const FourMessage m = make_message<FourMessage>(c, storage, MessageKind::production);
			m.values()[0] = owner;
			m.values()[3] = 1;
			m.values()[1] = building;
			m.values()[2] = id;
			send(m.head());
		}
		break;
	case 1: {
		FourMessage::Layout storage{};
		const FourMessage m = make_message<FourMessage>(c, storage, MessageKind::queue_add);
		m.values()[0] = city.id();
		m.values()[3] = 1;
		m.values()[2] = building;
		m.values()[1] = 0;
		send(m.head());
		break;
	}
	case 3:
		the_game(c).preferences() |= population_limit_off;
		direct_at<prefs::write_setup>(c, depth);
		break;
	default: break;
	}
}

void Shower::show_un_vote() {
	// The popup vtable's slot, called directly.
	set_base_script_text(c, depth, popup.popup(), ::civ3::source_literals::str_diplo_victory_vote_option.ptr());
	if (show() == 0) direct_at<un_election>(c, depth, self);
	self.unknown_213f() = 0;
}

void Shower::show_diplomacy() {
	const int32_t other = self.deferred_args()[2];
	param(0, direct_at<players::civ_noun>(c, depth, player(c, u32(other))));
	param(1, direct_at<players::civ_formal_name>(c, depth, player(c, u32(screen_player(c)))));
	civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, screen_player(c));
	text(::civ3::source_literals::str_confirm_diplomacy.ptr());
	if (show() == 0) direct_at<open_pending_diplomacy>(c, depth, self);
}

// A city that converts to the screen player, with a wonder or not: its
// relation raised, or the city captured.
void Shower::show_convert_city(bool wonder, City city) {
	const int32_t from = self.deferred_args()[1], to = self.deferred_args()[2];
	title(0, from);
	param(1, city.name().ptr());
	text(wonder ? ::civ3::source_literals::str_we_convert_city_with_wonder.ptr() : ::civ3::source_literals::str_we_convert_city.ptr());
	if (show() == 1) {
		const int32_t relation = player(c, u32(to)).relations()[u32(from)][u32(converted_relation)];
		FourMessage::Layout storage{};
		const FourMessage m = make_message<FourMessage>(c, storage, MessageKind::relation);
		m.values()[0] = to;
		m.values()[1] = from;
		m.values()[2] = converted_relation;
		m.values()[3] = static_cast<int32_t>(u32(relation) + 1);
		send_inlined(m.head());
	} else {
		const int32_t id = city.id(), screen = screen_player(c);
		TwoMessage::Layout storage{};
		const TwoMessage m = make_message<TwoMessage>(c, storage, MessageKind::capture_city);
		m.first() = screen;
		m.second() = id;
		send_inlined(m.head());
	}
}

} // namespace

void show_deferred_popup(rc::Cpu& c, MpObject self) {
	if (self.unknown_2128()) return;
	if (!direct_at<screens_free>(c, depth, self, true, true)) return;
	self.unknown_2128() = 1;
	if (!self.deferred_popup()) {
		self.deferred_popup() = 0;
		return;
	}
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(c, depth, popup);
	Shower s{c, self, popup};
	const uint32_t kinds = self.deferred_popup();
	// The kinds whose city is gone end with the popup destroyed by its
	// destructor's call, as the original's early returns do.
	const auto gone = [&] {
		ui::destroy_game_popup(c, depth, popup);
		return;
	};
	if (kinds & espionage) {
		self.deferred_popup() = 0;
		s.show_espionage();
	} else if (kinds & change_government) {
		self.deferred_popup() = 0;
		s.show_change_government();
	} else if (kinds & city_flag) {
		self.deferred_popup() = 0;
		if (!s.city(self.deferred_args()[0])) return gone();
		const Player p = player(c, u32(screen_player(c)));
		p.flags() = p.flags() | 0x10;
	} else if (kinds & meltdown) {
		self.deferred_popup() = 0;
		const City city = s.city(self.deferred_args()[0]);
		if (!city) return gone();
		s.show_meltdown(city);
	} else if (kinds & wonder_change) {
		self.deferred_popup() = 0;
		s.show_wonder_change();
	} else if (kinds & maintenance_short) {
		self.deferred_popup() = 0;
		s.show_maintenance_short();
	} else if (kinds & new_government) {
		self.deferred_popup() = 0;
		s.show_new_governments();
	} else if (kinds & disorder) {
		self.deferred_popup() = 0;
		s.show_disorder();
	} else if (kinds & population_limit) {
		self.deferred_popup() = 0;
		s.show_population_limit();
	} else if (kinds & un_vote) {
		self.deferred_popup() = 0;
		s.show_un_vote();
	} else if (kinds & diplomacy) {
		self.deferred_popup() = 0;
		s.show_diplomacy();
	} else if (kinds & convert_city_wonder) {
		self.deferred_popup() = 0;
		const City city = s.city(self.deferred_args()[0]);
		if (city) s.show_convert_city(true, city);
	} else if (kinds & convert_city) {
		self.deferred_popup() = 0;
		const City city = s.city(self.deferred_args()[0]);
		if (city) s.show_convert_city(false, city);
	}
	ui::destruct_game_popup<end_inlines>(c, depth, popup);
	self.deferred_popup() = 0;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_show_deferred_popup, civ3::net::show_deferred_popup);
