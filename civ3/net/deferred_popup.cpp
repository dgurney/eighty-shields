// The popup that a network game shows once the screens are free
// (civ3/include/civ3/net/poll.h, show_deferred_popup).
//
// The original makes its game popup at 0x26c0 below its entry esp and its
// messages at 0x2700, with its calls below 0x272c.

#include "civ3/game/unit_state.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/net/screens.h"
#include "civ3/engine/snippets.h"
#include "civ3/net/popup_text.h"
#include "civ3/engine/files.h"
#include "civ3/globals.h"
#include "civ3/text.h"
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
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"
#include "civ3/net/mp_screens.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::net {

namespace {

constexpr uint32_t none = 0xffffffffu;

// How the function's end inlines the game popup's destructor
// (0x0046de6c..0x0046e24e): the choices' members whole and both name lists with their bases (four clears),
// the buttons a level.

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
	disorder = 0x80,           // a city's disorder (MainScreen::disorder_report)
	population_limit = 0x100,  // a city's growth that needs a building (MainScreen::needs_improvement)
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
		MpObject* self;
	GamePopup* popup;

	Popup* form() const { return static_cast<Popup*>(popup); }
	City* city(int32_t id) const { return static_cast<City*>(the_city_list().object(id)); }
	void param(uint32_t i, char* text) { civ3::engine::text_param_string(i, text, static_cast<int32_t>(none), static_cast<int32_t>(none)); }
	void link(uint32_t i, char* text, int32_t link) { civ3::engine::text_param_link(i, text, link); }
	// The text of the script's key, through the popup's vtable's slot.
	void text(const char* key, uint32_t flags = 0) {
		static_cast<::civ3::Popup*>(popup)->set_script_text(civ3::script_path().ptr(), key, static_cast<int32_t>(none), 0, flags, 0);
	}
	int32_t show() { return form()->show(0, 0); }
	// The leader's title of a player's government.
	void title(uint32_t i, int32_t player_index) {
		Player* p = player(civ3::game_state, player_index);
		const int32_t government = p->government;
		const int32_t gender = p->leader_gender(civ3::game_state);
		param(i, biq::government::leader_title(civ3::game_state, &civ3::leader_titles(), government, gender));
	}
	char* building_name(int32_t b) const {
		return civ3::the_scenario().buildings[b].name.ptr();
	}
	char* unit_type_name(int32_t t) const {
		return civ3::the_scenario().unit_types[t].name.ptr();
	}
	biq::Government* government(int32_t g) const { return &civ3::the_scenario().governments[g]; }
	int32_t building_link(int32_t b) {
		const int32_t kind = static_cast<int32_t>(biq::building::civilopedia_kind(civ3::game_state, static_cast<uint32_t>(b)));
		return the_civilopedia().linked_entry(b, kind);
	}
	// Sent through mp_send_to_all of the network object, or with its test
	// inlined.
	void send(MessageHead* m) { the_mp_object().MpObject::send_message_to_all(m); }
	void send_inlined(MessageHead* m) { send_to_all(&the_mp_object(), m); }

	void show_espionage();
	void show_change_government();
	void show_meltdown(City* city);
	void show_wonder_change();
	void show_maintenance_short();
	void show_new_governments();
	void show_disorder();
	void show_population_limit();
	void show_un_vote();
	void show_diplomacy();
	void show_convert_city(bool wonder, City* city);
};

// A message of a player's dword (kinds 0x2a, 0x2b, 0x2c) and of four dwords
// (0x0f, 0x36, 0x4e), and a city's capture (0x6c): the layouts that their
// handlers read.
struct OneMessage {
	MessageHead head;           // 0x00
	int32_t value;                     // 0x30
	CIV3_FIELDS(head, value)
};
static_assert(sizeof(OneMessage) == 0x34);

struct TwoMessage {
	MessageHead head;           // 0x00
	int32_t first;                     // 0x30
	int32_t second;                    // 0x34
	CIV3_FIELDS(head, first, second)
};
static_assert(sizeof(TwoMessage) == 0x38);

struct FourMessage {
	MessageHead head;           // 0x00
	int32_t values[4];                 // 0x30
	CIV3_FIELDS(head, values)
};
static_assert(sizeof(FourMessage) == 0x40);

void Shower::show_espionage() {
	form()->form_set_text(static_cast<const char*>(civ3::script_path().ptr()), ::civ3::source_literals::str_writing.ptr(), -1, nullptr, 0u, nullptr);
	if (show() == 0) the_espionage_screen().open_on(-1);
}

void Shower::show_change_government() {
	form()->form_set_text(static_cast<const char*>(civ3::script_path().ptr()), ::civ3::source_literals::str_change_government.ptr(), -1, nullptr, 0x40u, nullptr);
	Scenario* s = &the_scenario();
	int32_t offered = 0;
	for (int32_t g = 0; g < s->government_count; ++g) {
		if (g == s->transition_government) continue;
		Player* p = player(civ3::game_state, civ3::screen_player());
		if (!p->has_tech(civ3::game_state, government(g)->required_tech)) continue;
		popup->choices()->add_choice(static_cast<const char*>(government(g)->name.ptr()), g);
		++offered;
	}
	if (!offered) return;
	const int32_t chosen = show();
	if (chosen < 0) return;
	TwoMessage storage{};
	TwoMessage* m = make_message<TwoMessage>(storage, MessageKind::government);
	m->first = civ3::screen_player();
	m->second = chosen;
	self->MpObject::send_message_to_all(&m->head);
}

void Shower::show_meltdown(City* city) {
	param(0, city->name.ptr());
	text(::civ3::source_literals::str_meltdown.ptr());
	if (show() == 1) city->zoom_to(0);
}

void Shower::show_wonder_change() {
	const int32_t kind = self->deferred_args[1], was = self->deferred_args[0];
	const int32_t wonder = self->deferred_args[2];
	City* city = this->city(self->deferred_args[3]);
	if (!city) return;
	param(0, city->name.ptr());
	link(0, building_name(wonder), building_link(wonder));
	if (kind == order_building)
		link(1, building_name(was), building_link(was));
	else if (kind == order_unit)
		link(1, unit_type_name(was),
		     the_civilopedia().linked_entry(was, link_unit_type));
	text(::civ3::source_literals::str_wonderchange.ptr());
	if (show() == 0) city->zoom_to(0);
}

void Shower::show_maintenance_short() {
	const int32_t building = self->deferred_args[0];
	City* city = this->city(self->deferred_args[1]);
	if (!city) return;
	param(0, building_name(building));
	param(1, city->name.ptr());
	text(::civ3::source_literals::str_maintshort.ptr());
	if (show() == 1)
		the_civilopedia().open_entry(::civ3::source_literals::str_gcon_treasury.ptr(), uint8_t{1});
}

// Each government that the tech makes available, a popup of its own.
void Shower::show_new_governments() {
	const int32_t tech = self->deferred_args[0];
	Scenario* s = &the_scenario();
	for (int32_t g = 0; g < s->government_count; ++g) {
		if (government(g)->required_tech != tech) continue;
		title(0, civ3::screen_player());
		const int32_t current = player(civ3::game_state, civ3::screen_player())->government;
		param(2, government(current)->name.ptr());
		link(0, government(g)->name.ptr(),
		     the_civilopedia().linked_entry(g, link_government));
		text(::civ3::source_literals::str_new_government_available.ptr());
		// The popup's picture: the tech's icon, kept unless it has one of
		// its own.
		Sprite* icon = &civ3::tech_icons()[tech];
		ChoiceGridState* grid = form()->picture_grid();
		form()->unknown_13d8 = grid->pictures.count == 0 ? icon : static_cast<Sprite*>(nullptr);
		ui::popup_picture_set(grid, icon, static_cast<const char*>(nullptr), tech);
		const int32_t answer = show();
		if (answer == 0) {
			the_civilopedia().open_entry(government(g)->civilopedia.ptr(), uint8_t{1});
		} else if (answer == 1) {
			const int32_t screen = civ3::screen_player();
			OneMessage storage{};
			OneMessage* m = make_message<OneMessage>(storage, MessageKind::start_revolution);
			m->value = screen;
			send(&m->head);
		}
	}
}

// The script's key of a disorder's report, as MainScreen::disorder_report
// builds it in temp_str.
void append(std::string_view s) {
	civ3::temp_str().append(s);
}

void Shower::show_disorder() {
	City* city = this->city(self->deferred_args[1]);
	if (!city) return;
	title(0, civ3::screen_player());
	param(1, city->name.ptr());
	const bool entertainers = city->can_add_specialist(civ3::game_state, false);
	civ3::temp_str()[0] = 0;
	append(entertainers ? "DISORDER_REPORT_ENTERTAINERS" : "DISORDER_REPORT");
	const int32_t war =
	    int32_t{city->unhappiness[City::unhappy_aggression]} + int32_t{city->unhappiness[City::unhappy_war_weariness]};
	if (war > 0 && war >= city->citizens_in_mood(2) / 2) append("_WAR");
	text(civ3::temp_str().ptr());
	switch (show()) {
	case 1: {
		const int32_t id = city->id;
		OneMessage storage{};
		OneMessage* m = make_message<OneMessage>(storage, MessageKind::city_restore_order);
		m->value = id;
		send(&m->head);
		break;
	}
	case 2: city->zoom_to(0); break;
	default: break;
	}
}

void Shower::show_population_limit() {
	const int32_t building = self->deferred_args[0];
	City* city = this->city(self->deferred_args[1]);
	if (!city || !city->can_build_improvement(civ3::game_state, building, 1u)) return;
	const int32_t order = city->order.id, kind = city->order.type;
	if (city->queue_has(order_building, building)) return;
	if (kind == order_building && order == building) return;
	title(0, civ3::screen_player());
	param(1, city->name.ptr());
	param(2, building_name(building));
	if (kind == order_building) param(3, building_name(order));
	else if (kind == order_unit) param(3, unit_type_name(order));
	text(::civ3::source_literals::str_population_limit.ptr());
	switch (show()) {
	case 0:
		if (city->confirm_production_switch(civ3::game_state, order_building, building)) {
			const uint8_t owner = city->owner;
			const int32_t id = city->id;
			FourMessage storage{};
			FourMessage* m = make_message<FourMessage>(storage, MessageKind::production);
			m->values[0] = owner;
			m->values[3] = 1;
			m->values[1] = building;
			m->values[2] = id;
			send(&m->head);
		}
		break;
	case 1: {
		FourMessage storage{};
		FourMessage* m = make_message<FourMessage>(storage, MessageKind::queue_add);
		m->values[0] = city->id;
		m->values[3] = 1;
		m->values[2] = building;
		m->values[1] = 0;
		send(&m->head);
		break;
	}
	case 3:
		the_game().preferences |= population_limit_off;
		prefs::write_setup(civ3::game_state);
		break;
	default: break;
	}
}

void Shower::show_un_vote() {
	// The popup vtable's slot, called directly.
	set_base_script_text(popup, ::civ3::source_literals::str_diplo_victory_vote_option.ptr());
	if (show() == 0) self->MpObject::un_election();
	self->unknown_213f = 0;
}

void Shower::show_diplomacy() {
	const int32_t other = self->deferred_args[2];
	param(0, player(civ3::game_state, other)->civ_noun(civ3::game_state));
	param(1, player(civ3::game_state, civ3::screen_player())->civ_formal_name(civ3::game_state));
	civ3::engine::text_param_int(0, civ3::screen_player());
	text(::civ3::source_literals::str_confirm_diplomacy.ptr());
	if (show() == 0) self->MpObject::open_pending_diplomacy();
}

// A city that converts to the screen player, with a wonder or not: its
// relation raised, or the city captured.
void Shower::show_convert_city(bool wonder, City* city) {
	const int32_t from = self->deferred_args[1], to = self->deferred_args[2];
	title(0, from);
	param(1, city->name.ptr());
	text(wonder ? ::civ3::source_literals::str_we_convert_city_with_wonder.ptr() : ::civ3::source_literals::str_we_convert_city.ptr());
	if (show() == 1) {
		const int32_t relation = player(civ3::game_state, to)->relations[from][converted_relation];
		FourMessage storage{};
		FourMessage* m = make_message<FourMessage>(storage, MessageKind::relation);
		m->values[0] = to;
		m->values[1] = from;
		m->values[2] = converted_relation;
		m->values[3] = static_cast<int32_t>(static_cast<uint32_t>(relation) + 1);
		send_inlined(&m->head);
	} else {
		const int32_t id = city->id, screen = civ3::screen_player();
		TwoMessage storage{};
		TwoMessage* m = make_message<TwoMessage>(storage, MessageKind::capture_city);
		m->first = screen;
		m->second = id;
		send_inlined(&m->head);
	}
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::show_deferred_popup() {
	MpObject* self = this;
	if (self->unknown_2128) return;
	if (!self->MpObject::screens_free(true, true)) return;
	self->unknown_2128 = 1;
	if (!self->deferred_popup) {
		self->deferred_popup = 0;
		return;
	}
	{
		// The popup, made in the frame where the original has it, ends before
		// the deferred kinds are cleared; the kinds whose city is gone return
		// with it ended, as the original's early returns do.
		ZeroFilled<GamePopup> popup_storage;
		GamePopup* popup = popup_storage.get();
		net::Shower s{self, popup};
		const uint32_t kinds = self->deferred_popup;
		if (kinds & net::espionage) {
			self->deferred_popup = 0;
			s.show_espionage();
		} else if (kinds & net::change_government) {
			self->deferred_popup = 0;
			s.show_change_government();
		} else if (kinds & net::city_flag) {
			self->deferred_popup = 0;
			if (!s.city(self->deferred_args[0])) return;
			Player* p = player(civ3::game_state, civ3::screen_player());
			p->flags = p->flags | 0x10;
		} else if (kinds & net::meltdown) {
			self->deferred_popup = 0;
			City* city = s.city(self->deferred_args[0]);
			if (!city) return;
			s.show_meltdown(city);
		} else if (kinds & net::wonder_change) {
			self->deferred_popup = 0;
			s.show_wonder_change();
		} else if (kinds & net::maintenance_short) {
			self->deferred_popup = 0;
			s.show_maintenance_short();
		} else if (kinds & net::new_government) {
			self->deferred_popup = 0;
			s.show_new_governments();
		} else if (kinds & net::disorder) {
			self->deferred_popup = 0;
			s.show_disorder();
		} else if (kinds & net::population_limit) {
			self->deferred_popup = 0;
			s.show_population_limit();
		} else if (kinds & net::un_vote) {
			self->deferred_popup = 0;
			s.show_un_vote();
		} else if (kinds & net::diplomacy) {
			self->deferred_popup = 0;
			s.show_diplomacy();
		} else if (kinds & net::convert_city_wonder) {
			self->deferred_popup = 0;
			City* city = s.city(self->deferred_args[0]);
			if (city) s.show_convert_city(true, city);
		} else if (kinds & net::convert_city) {
			self->deferred_popup = 0;
			City* city = s.city(self->deferred_args[0]);
			if (city) s.show_convert_city(false, city);
		}
	}
	self->deferred_popup = 0;
}

