// The popup that a network game shows once the screens are free
// (civ3/include/civ3/net/poll.h, show_deferred_popup).
//
// The original makes its game popup at 0x26c0 below its entry esp and its
// messages at 0x2700, with its calls below 0x272c.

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
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_param_link);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(popup_picture_set);
CIV3_RECOMPILED(screens_free);
CIV3_RECOMPILED(mp_un_election);

namespace civ3::net {

namespace {

using ui::Inline;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;
constexpr uint32_t depth = 0x272c, popup_at = 0x26c0, message_at = 0x2700;

int32_t screen_player(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }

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
constexpr uint32_t sprite_size = 0x2c;

struct Shower {
	rc::Cpu& c;
	MpObject self;
	GamePopup popup;

	Popup form() const { return Popup(c, popup.addr); }
	City city(int32_t id) const { return City(c, the_city_list(c).object(id)); }
	void param(uint32_t i, uint32_t text) { call_at(c, depth, civ3_text_param_string, {i, text, none, none}); }
	void link(uint32_t i, uint32_t text, int32_t link) { call_at(c, depth, civ3_text_param_link, {i, text, u32(link)}); }
	// The text of the script's key, through the popup's vtable's slot.
	void text(uint32_t key, uint32_t flags = 0) {
		virtual_at(c, depth, popup.addr, Popup::text_slot, {globals::script_path, key, none, 0, flags, 0});
	}
	int32_t show() { return direct_at<ui::popup_show>(c, depth, form(), 0, 0); }
	// The leader's title of a player's government.
	void title(uint32_t i, int32_t player_index) {
		const Player p = player(c, u32(player_index));
		const int32_t government = p.government();
		const int32_t gender = direct_at<players::leader_gender>(c, depth, p);
		param(i, direct_at<biq::government::leader_title>(c, depth, globals::leader_titles, government, gender).addr);
	}
	uint32_t building_name(int32_t b) const {
		return Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)].name().addr;
	}
	uint32_t unit_type_name(int32_t t) const {
		return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(t)].name().addr;
	}
	biq::Government government(int32_t g) const { return Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(g)]; }
	int32_t building_link(int32_t b) {
		const int32_t kind = static_cast<int32_t>(call_at(c, depth, civ3_building_civilopedia_kind, {u32(b)}));
		return direct_at<ui::civilopedia_link>(c, depth, Civilopedia(c, globals::civilopedia), b, kind);
	}
	template <class M> M message(MessageKind kind) {
		const M m(c, c.esp - message_at);
		direct_at<message_make>(c, depth, m.head(), kind, u32(sizeof(typename M::Layout)), 0u, int32_t{to_all});
		return m;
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
	direct_at<ui::popup_form_set_text>(c, depth, form(), gaddr<const char>(globals::script_path),
	                                   gaddr<const char>(globals::str_writing), -1, 0, 0u, 0);
	if (show() == 0) direct_at<ui::espionage_screen_open>(c, depth, globals::espionage_screen, -1);
}

void Shower::show_change_government() {
	direct_at<ui::popup_form_set_text>(c, depth, form(), gaddr<const char>(globals::script_path),
	                                   gaddr<const char>(globals::str_change_government), -1, 0, 0x40u, 0);
	const Scenario s = the_scenario(c);
	int32_t offered = 0;
	for (int32_t g = 0; g < s.government_count(); ++g) {
		if (g == s.transition_government()) continue;
		const Player p = player(c, u32(screen_player(c)));
		if (!direct_at<players::has_tech>(c, depth, p, government(g).required_tech().get())) continue;
		direct_at<ui::popup_add_choice>(c, depth, gaddr<void>(popup.addr + Popup::choices_at),
		                                gaddr<const char>(government(g).name().addr), g);
		++offered;
	}
	if (!offered) return;
	const int32_t chosen = show();
	if (chosen < 0) return;
	const TwoMessage m = message<TwoMessage>(MessageKind::government);
	m.first() = screen_player(c);
	m.second() = chosen;
	direct_at<send_message_to_all>(c, depth, self, m.head());
}

void Shower::show_meltdown(City city) {
	param(0, city.name().addr);
	text(globals::str_meltdown);
	if (show() == 1) direct_at<cities::zoom_to>(c, depth, city, 0);
}

void Shower::show_wonder_change() {
	const int32_t kind = self.deferred_args()[1], was = self.deferred_args()[0];
	const int32_t wonder = self.deferred_args()[2];
	const City city = this->city(self.deferred_args()[3]);
	if (!city) return;
	param(0, city.name().addr);
	link(0, building_name(wonder), building_link(wonder));
	if (kind == order_building)
		link(1, building_name(was), building_link(was));
	else if (kind == order_unit)
		link(1, unit_type_name(was),
		     direct_at<ui::civilopedia_link>(c, depth, Civilopedia(c, globals::civilopedia), was, link_unit_type));
	text(globals::str_wonderchange);
	if (show() == 0) direct_at<cities::zoom_to>(c, depth, city, 0);
}

void Shower::show_maintenance_short() {
	const int32_t building = self.deferred_args()[0];
	const City city = this->city(self.deferred_args()[1]);
	if (!city) return;
	param(0, building_name(building));
	param(1, city.name().addr);
	text(globals::str_maintshort);
	if (show() == 1)
		direct_at<ui::civilopedia_open>(c, depth, Civilopedia(c, globals::civilopedia), globals::str_gcon_treasury,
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
		param(2, government(current).name().addr);
		link(0, government(g).name().addr,
		     direct_at<ui::civilopedia_link>(c, depth, Civilopedia(c, globals::civilopedia), g, link_government));
		text(globals::str_new_government_available);
		// The popup's picture: the tech's icon, kept unless it has one of
		// its own.
		const uint32_t icon = Field<uint32_t>(c.mem, globals::tech_icons) + u32(tech) * sprite_size;
		form().unknown_13d8() = static_cast<int32_t>(Field<uint32_t>(c.mem, popup.addr + Popup::no_image_at) == 0 ? icon : 0);
		method_at(c, depth, civ3_popup_picture_set, popup.addr + Popup::image_at, {icon, 0, u32(tech)});
		const int32_t answer = show();
		if (answer == 0) {
			direct_at<ui::civilopedia_open>(c, depth, Civilopedia(c, globals::civilopedia), government(g).civilopedia().addr,
			                                uint8_t{1});
		} else if (answer == 1) {
			const int32_t screen = screen_player(c);
			const OneMessage m = message<OneMessage>(MessageKind::start_revolution);
			m.value() = screen;
			send(m.head());
		}
	}
}

// The script's key of a disorder's report, as main_screen_disorder_report
// builds it in temp_str.
void append(rc::Cpu& c, std::string_view s) {
	uint32_t at = globals::temp_str;
	while (rc::rd8(c.mem, at)) ++at;
	for (const char ch : s) rc::wr8(c.mem, at++, static_cast<uint8_t>(ch));
	rc::wr8(c.mem, at, 0);
}

void Shower::show_disorder() {
	const City city = this->city(self.deferred_args()[1]);
	if (!city) return;
	title(0, screen_player(c));
	param(1, city.name().addr);
	const bool entertainers = direct_at<cities::can_add_specialist>(c, depth, city, false);
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, entertainers ? "DISORDER_REPORT_ENTERTAINERS" : "DISORDER_REPORT");
	const int32_t war =
	    int32_t{city.unhappiness()[City::unhappy_aggression]} + int32_t{city.unhappiness()[City::unhappy_war_weariness]};
	if (war > 0 && war >= direct_at<cities::citizens_in_mood>(c, depth, city, 2) / 2) append(c, "_WAR");
	text(globals::temp_str);
	switch (show()) {
	case 1: {
		const int32_t id = city.id();
		const OneMessage m = message<OneMessage>(MessageKind::city_restore_order);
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
	param(1, city.name().addr);
	param(2, building_name(building));
	if (kind == order_building) param(3, building_name(order));
	else if (kind == order_unit) param(3, unit_type_name(order));
	text(globals::str_population_limit);
	switch (show()) {
	case 0:
		if (direct_at<cities::confirm_production_switch>(c, depth, city, order_building, building)) {
			const uint8_t owner = city.owner();
			const int32_t id = city.id();
			const FourMessage m = message<FourMessage>(MessageKind::production);
			m.values()[0] = owner;
			m.values()[3] = 1;
			m.values()[1] = building;
			m.values()[2] = id;
			send(m.head());
		}
		break;
	case 1: {
		const FourMessage m = message<FourMessage>(MessageKind::queue_add);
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
	c.ecx = popup.addr;
	call_indirect_at(c, depth, rc::rd32(c.mem, globals::popup_vtable + Popup::text_slot),
	                 {globals::script_path, globals::str_diplo_victory_vote_option, none, 0, 0, 0});
	if (show() == 0) method_at(c, depth, civ3_mp_un_election, self.addr);
	self.unknown_213f() = 0;
}

void Shower::show_diplomacy() {
	const int32_t other = self.deferred_args()[2];
	param(0, direct_at<players::civ_noun>(c, depth, player(c, u32(other))).addr);
	param(1, direct_at<players::civ_formal_name>(c, depth, player(c, u32(screen_player(c)))).addr);
	call_at(c, depth, civ3_text_param_int, {0, u32(screen_player(c))});
	text(globals::str_confirm_diplomacy);
	if (show() == 0) direct_at<open_pending_diplomacy>(c, depth, self);
}

// A city that converts to the screen player, with a wonder or not: its
// relation raised, or the city captured.
void Shower::show_convert_city(bool wonder, City city) {
	const int32_t from = self.deferred_args()[1], to = self.deferred_args()[2];
	title(0, from);
	param(1, city.name().addr);
	text(wonder ? globals::str_we_convert_city_with_wonder : globals::str_we_convert_city);
	if (show() == 1) {
		const int32_t relation = player(c, u32(to)).relations()[u32(from)][u32(converted_relation)];
		const FourMessage m = message<FourMessage>(MessageKind::relation);
		m.values()[0] = to;
		m.values()[1] = from;
		m.values()[2] = converted_relation;
		m.values()[3] = static_cast<int32_t>(u32(relation) + 1);
		send_inlined(m.head());
	} else {
		const int32_t id = city.id(), screen = screen_player(c);
		const TwoMessage m = message<TwoMessage>(MessageKind::capture_city);
		m.first() = screen;
		m.second() = id;
		send_inlined(m.head());
	}
}

} // namespace

void show_deferred_popup(rc::Cpu& c, MpObject self) {
	if (self.unknown_2128()) return;
	if (!(method_at(c, depth, civ3_screens_free, self.addr, {1, 1}) & 0xff)) return;
	self.unknown_2128() = 1;
	if (!self.deferred_popup()) {
		self.deferred_popup() = 0;
		return;
	}
	const GamePopup popup(c, c.esp - popup_at);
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
