// The diplomacy screen's clicks (civ3/include/civ3/ui/diplomacy_click.h).

#include "civ3/guest/bytes.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/files.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/game_popup.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/game/player.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_confirm_renegotiate_peace, "CONFIRMRENEGOTIATEPEACE");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/net/senders.h"
#include "civ3/ui/diplomacy_click.h"

#include <climits>
#include <cstring>
#include <optional>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/territory.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_deal.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/regions.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_prepare);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(advisors_open);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(surface_wrap_line);
CIV3_HAND_WRITTEN(game_popup_construct);
CIV3_HAND_WRITTEN(game_popup_destruct);
CIV3_HAND_WRITTEN(player_has_treaty);
CIV3_HAND_WRITTEN(player_total_income);
CIV3_HAND_WRITTEN(player_in_game);
CIV3_HAND_WRITTEN(triple_list_count);
CIV3_HAND_WRITTEN(advisor_say);
CIV3_HAND_WRITTEN(diplomacy_form_print_any_message);
CIV3_HAND_WRITTEN(diplomacy_form_end_meeting);

namespace civ3::ui {

namespace {

// The original's frame, which the calls go below: three game popups, the
// box found and the digits of a number, whose addresses it passes on.
constexpr uint32_t depth = 0x74a8;
constexpr uint32_t popup_at = 0x7428, war_popup_at = 0x4d74, deals_popup_at = 0x26c0;
constexpr uint32_t box_at = 0x747c, digits_at = 0x7478;

// The other party's words that the player's choices bring (the messages
// below 0x35, by their sections of Text\diplomacy.txt).
enum Reply : int32_t {
	accepts_tribute = 0x03,
	calls_bluff = 0x04,
	warned_off = 0x09,
	overlooks = 0x0a,
	would_accept = 0x0b,
	counters = 0x0c,
	has_no_counter = 0x0d,
	offers_loan = 0x10,
	refuses_loan = 0x11,
	offers_maps = 0x12,
	refuses_maps = 0x13,
	yields_peace = 0x16,
	defies_threat = 0x17,
	refuses_passage = 0x1c,
	refuses_over_third = 0x2b,
	thanks = 0x2d,
	shrugs = 0x2e,
	asks_for_proposal = 0x2f,
	asks_for_counter = 0x30,
	takes_refusal = 0x31,
	understands = 0x32,
	will_retreat = 0x33,
	will_go_home = 0x34,
};

// What the player can say (the messages from 0x35).
enum Choice : int32_t {
	accept = 0x35,
	refuse = 0x36,
	counter = 0x37,
	threaten = 0x38,
	ask_for_counter = 0x39,
	offer = 0x3a,
	ask_about_deal = 0x3b,
	give = 0x3c,
	ask_for_exchange = 0x3d,
	never_mind = 0x3e,
	propose = 0x3f,
	understand = 0x40,
	ask_for_loan = 0x41,
	ask_for_maps = 0x42,
	demand_peace = 0x43,
	ask_for_peace = 0x44,
	ask_for_passage = 0x45,
	warn_off = 0x46,
	threaten_trespassers = 0x47,
	pay_tribute = 0x48,
	refuse_tribute = 0x49,
	promise_retreat = 0x4a,
	promise_to_go_home = 0x4b,
	declare_war = 0x4c,
	leave = 0x4d,
};

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(uint32_t v) { return static_cast<int32_t>(v); }

// The original's idiv, which traps on a zero divisor.
int32_t divide(rc::Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT_MIN && b == -1)) divide_error(c, "diplomacy_form_handle_left_click");
	return a / b;
}

// A click on the screen.
struct Click {
	rc::Cpu& c;
	const DiplomacyForm self;
	const int32_t x, y;
	// The popup of most questions, the one a deal in force is ended on, and
	// the war's question while that one lives.
	const GamePopup popup = civ3::Frame(c).local<GamePopup>(popup_at), deals_popup = civ3::Frame(c).local<GamePopup>(deals_popup_at), war_popup = civ3::Frame(c).local<GamePopup>(war_popup_at);

	// The two parties.
	int32_t me() const { return civ3::the_main_screen(c).screen_player(); }
	int32_t other() const { return self.other(); }
	Player mine() const { return player(c, u32(me())); }
	Player theirs() const { return player(c, u32(other())); }
	bool person() const { return (the_game(c).human_players() & (1u << (theirs().id() & 31))) != 0; }
	bool multiplayer() const { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; }
	int32_t screen_player() const { return direct_at<main_screen_player>(c, depth, civ3::the_main_screen(c)); }

	// The offers on the table.
	TripleList their_offers() const { return self.their_offers()[u32(other())]; }
	TripleList our_offers() const { return self.our_offers()[u32(other())]; }

	uint32_t surface() const { return self.form().surface().addr; }
	int32_t line_height() const { return i32(civ3::direct_at<civ3::engine::surface_line_height>(c, depth,
		civ3::Surface(c, surface()))); }
	void sound(uint32_t effect) const { civ3::direct_at<civ3::game::play_sound_effect>(c, depth, effect); }

	// The screen's parts.
	void assemble() const { direct_at<diplomacy_form_assemble_tradable_items>(c, depth, self); }
	void reset_choices() const { direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self); }
	void close() const { direct_at<diplomacy_form_close>(c, depth, self); }
	// The leader's art, a step toward its pleased or its angry end [guess].
	void brighten() const { direct_at<leader_art_mood_up>(c, depth, self.leader()); }
	void darken() const { direct_at<leader_art_mood_down>(c, depth, self.leader()); }
	// The deal on the table made, `counted` among the two's trades.
	void make_deal(bool counted) const { direct_at<diplomacy_form_accept_deal>(c, depth, self, counted); }
	// The table put to the other: as a demand (0), a trade (1) or a gift (2).
	void offer_deal(int32_t how) const { direct_at<diplomacy_form_propose_deal>(c, depth, self, how); }
	void ask_peace() const { direct_at<diplomacy_form_ask_peace>(c, depth, self); }

	// A network game's draws of the AI's answers are marked [guess].
	void noise(uint8_t on) const {
		if (multiplayer()) the_mp_object(c).online_rand_noise() = on;
	}

	void set_their_message(int32_t message, int32_t arg, int32_t lines) const {
		self.their_message() = message;
		self.their_message_arg() = arg;
		self.their_message_lines() = lines;
	}

	// The other's words, one more of them.
	void say(int32_t message, int32_t arg) const {
		self.messages_said() += 1;
		set_their_message(message, arg, direct_at<diplomacy_form_set_their_message>(c, depth, self, message, arg, 0x1a8));
	}

	// The same for words the screen prints itself and counts the lines of.
	void say_counted(int32_t message) const {
		self.messages_said() += 1;
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface()),
			civ3::ui::font_get_at(c, depth, 0xe, 0, 0), civ3::DrawingFont(c, 0),
			civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		civ3::direct_at<civ3::ui::diplomacy_form_print_any_message>(c, depth, civ3::DiplomacyForm(c, self.addr),
			message, 0);
		int32_t lines = 0;
		for (uint32_t text = civ3::temp_str(c).addr; text; ++lines)
			text = civ3::direct_at<civ3::ui::surface_wrap_line>(c, depth, surface(), text, 0x1a8);
		set_their_message(message, 0, lines);
	}

	// The table changed by the player: no longer the other's deal, and the
	// choices anew.
	void table_changed() const {
		self.their_proposal() = 0;
		reset_choices();
	}

	// A list of offers emptied by its own method, or as the original does it
	// inline.
	void clear(TripleList list) const { direct_at<triple_list::clear>(c, depth, list); }
	void empty(TripleList list) const {
		for (uint32_t at = list.head().get(); at;) {
			const uint32_t next = TripleNode(c, at).next().get();
			TripleNode(c, at).delete_with_at(c, depth, 1);
			at = next;
		}
		list.head().set(0);
		list.tail().set(0);
		list.count() = 0;
	}

	// The table cleared: both sides' offers, the meeting ended [guess] and
	// the table's rows scrolled back.
	enum class By : uint8_t { method, inline_code };
	void clear_table(By theirs_by, By ours_by) const {
		self.their_proposal() = 0;
		theirs_by == By::method ? clear(their_offers()) : empty(their_offers());
		ours_by == By::method ? clear(our_offers()) : empty(our_offers());
		if (self.meeting()) civ3::direct_at<civ3::ui::diplomacy_form_end_meeting>(c, depth,
			civ3::DiplomacyForm(c, self.addr));
		self.first_their_offer() = 0;
		self.first_our_offer() = 0;
	}

	// An offer made, and put first or last on a list.
	TripleNode new_offer(int32_t kind, int32_t id, int32_t amount) const {
		const TripleNode node(c, direct_at<crt::operator_new>(c, depth, 0x18u).addr);
		if (node) {
			node.vtable() = CIV3_VTABLE(triple_node_vtable);
			node.item()[0] = kind;
			node.item()[1] = id;
			node.item()[2] = amount;
			node.next().set(0);
			node.prev().set(0);
		}
		return node;
	}
	void put_first(TripleList list, TripleNode node) const {
		if (const uint32_t head = list.head().get()) {
			TripleNode(c, head).prev().set(node.addr);
			node.next().set(list.head().get());
		} else {
			list.tail().set(node.addr);
		}
		list.head().set(node.addr);
		list.count() += 1;
	}
	void put_last(TripleList list, TripleNode node) const {
		if (const uint32_t tail = list.tail().get()) {
			TripleNode(c, tail).next().set(node.addr);
			node.prev().set(list.tail().get());
		} else {
			list.head().set(node.addr);
		}
		list.tail().set(node.addr);
		list.count() += 1;
	}
	// An offer taken off its list and deleted.
	void take(TripleList list, TripleNode node) const {
		unlink(list, node);
		TripleNode(c, node.addr).delete_with_at(c, depth, 1);
		list.count() -= 1;
	}
	// Every offer of a kind and item taken off a list.
	void take_all(TripleList list, int32_t kind, int32_t id) const {
		for (uint32_t at = list.head().get(); at;) {
			const TripleNode node(c, at);
			at = node.next().get();
			if (node.item()[0] == kind && node.item()[1] == id) take(list, node);
		}
	}
	// The offer of a row of a list: the row's node, or the last where the
	// list ends before it.
	TripleNode offer_at(TripleList list, int32_t row) const {
		uint32_t at = list.head().get();
		for (; row > 0; --row)
			if (at) at = TripleNode(c, at).next().get();
		return {c, at};
	}

	// One of the other's counts about the player raised, through the network
	// in a network game.
	void raise_relation(uint32_t which) const {
		if (multiplayer()) {
			const int32_t count = theirs().relations()[u32(me())][which];
			direct_at<net::send_relation>(c, depth, the_mp_object(c), other(), me(), which, count + 1);
		} else {
			theirs().relations()[u32(me())][which] += 1;
		}
	}

	// The other declares war on the player, and the screen closes.
	void war_by_them() const {
		if (multiplayer())
			direct_at<net::send_war>(c, depth, the_mp_object(c), other(), me());
		else
			direct_at<players::declare_war>(c, depth, theirs(), me(), 0);
		close();
		noise(0);
	}

	// A player's units sent out of another's territory; whether by this
	// machine rather than through the network.
	bool bounce(int32_t whose, int32_t from) const {
		if (multiplayer()) {
			direct_at<mp_send_bounce_trespassers>(c, depth, civ3::the_mp_object(c).addr, whose, from);
			return false;
		}
		direct_at<players::bounce_trespassers>(c, depth, player(c, u32(whose)), from);
		return true;
	}

	// Whether a treaty with the other forbids a war [guess], asked of the
	// player's treaties or by their method, as each place of the original
	// does.
	bool bound_by_treaty() const { return (mine().treaties()[u32(other())] & 4) != 0; }
	bool has_treaty() const {
		return civ3::direct_at<civ3::players::has_treaty>(c, depth, civ3::Player(c, mine().addr), other(), 4) != 0;
	}

	// The question before a war on a popup: where a treaty forbids it, that
	// it cannot be; else whether to go to war.
	enum class War : uint8_t { forbidden, refused, confirmed };
	War ask_war(GamePopup on, bool forbidden) const {
		const uint32_t key = forbidden ? ::civ3::source_literals::str_cant_confirm_war.ptr().addr : ::civ3::source_literals::str_confirm_war.ptr().addr;
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, on.addr), civ3::script_path(c).addr, key,
			-1, 0, 0, 0);
		const uint32_t answer = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, on.addr), 0, 0));
		if (forbidden) return War::forbidden;
		return answer == 1 ? War::refused : War::confirmed;
	}

	// Leaving a meeting [guess] is war: asked first, then the screen closes.
	// The popup is made by its constructor or with it inlined, and the
	// treaties asked accordingly; one place destroys it inline where the war
	// is forbidden.
	void leave_meeting(By popup_by, By forbidden_end) const {
		bool forbidden;
		if (popup_by == By::method) {
			civ3::direct_at<civ3::ui::game_popup_construct>(c, depth, popup.addr);
			forbidden = bound_by_treaty();
		} else {
			construct_game_popup(c, depth, popup);
			forbidden = has_treaty();
		}
		const War answer = ask_war(popup, forbidden);
		if (answer == War::forbidden && forbidden_end == By::inline_code) {
			destroy_game_popup(c, depth, popup);
			return;
		}
		civ3::direct_at<civ3::ui::game_popup_destruct>(c, depth, civ3::GamePopup(c, popup.addr));
		if (answer == War::confirmed) close();
	}

	// What the player says.

	void say_accept() const {
		self.mode() = 1;
		self.outcome() = 0;
		say(thanks, 0);
		make_deal(true);
	}

	void say_refuse() const {
		if (self.mode() == 2) {
			say(asks_for_counter, 0);
			table_changed();
		} else if (self.meeting()) {
			leave_meeting(By::method, By::method);
		} else {
			self.mode() = 1;
			self.outcome() = 0;
			say(takes_refusal, 0);
			clear_table(By::method, By::method);
			assemble();
			reset_choices();
			darken();
		}
	}

	void say_counter() const {
		self.mode() = 2;
		say(asks_for_counter, 0);
		table_changed();
	}

	void say_threaten() const {
		raise_relation(6);
		offer_deal(0);
	}

	// What makes up the deal for `asked`, added to the list `first` of the
	// two.
	bool counter_offer(Player asked, TripleList first, TripleList second, int32_t asker, bool demanding) const {
		return direct_at<players::make_up_deal>(c, depth, asked, first, second, asker, 0u, 1u, demanding);
	}
	void countered() const {
		say(counters, 0);
		self.their_proposal() = 1;
		assemble();
		reset_choices();
		brighten();
	}
	void not_countered() const {
		say(has_no_counter, 0);
		darken();
	}

	void say_ask_for_counter() const {
		if (counter_offer(theirs(), our_offers(), their_offers(), me(), true) && our_offers().count() != 0)
			countered();
		else
			not_countered();
	}

	void say_ask_about_deal() const {
		noise(1);
		const int32_t answer = direct_at<players::consider_trade>(
		    c, depth, theirs(), gaddr<TripleList>(our_offers().addr), gaddr<TripleList>(their_offers().addr), me(), 0u, 1u,
		    false, false, gaddr<int32_t>(0), gaddr<int32_t>(0), gaddr<int32_t>(0));
		if (answer == 0x24) {
			say(would_accept, 0);
			brighten();
		} else if (mine().at_war()[u32(other())] && self.items()[DiplomacyForm::treaties][0].offered() != 0 &&
		           their_offers().count() == 1 && our_offers().count() == 1) {
			// At war, with peace alone on the table.
			ask_peace();
		} else if (counter_offer(theirs(), our_offers(), their_offers(), me(), true)) {
			countered();
		} else {
			not_countered();
		}
		noise(0);
	}

	void say_ask_for_exchange() const {
		sound(0x15);
		noise(1);
		if (counter_offer(mine(), their_offers(), our_offers(), other(), false) && their_offers().count() != 0)
			countered();
		else
			not_countered();
		noise(0);
	}

	void say_never_mind() const {
		if (self.meeting()) {
			leave_meeting(By::method, By::method);
			return;
		}
		self.mode() = 1;
		say(shrugs, 0);
		clear_table(By::method, By::method);
		assemble();
		reset_choices();
	}

	void say_propose() const {
		sound(0x15);
		self.mode() = 2;
		say(asks_for_proposal, 0);
		reset_choices();
		brighten();
	}

	void say_understand() const {
		if (self.meeting()) {
			leave_meeting(By::method, By::method);
			return;
		}
		self.mode() = 1;
		say(understands, 0);
		clear_table(By::method, By::method);
		assemble();
		reset_choices();
		brighten();
	}

	// The other's proposal on the table, for the player to accept.
	void proposed(int32_t message) const {
		say(message, 0);
		assemble();
		reset_choices();
		brighten();
	}
	// Its refusal of what the player asked, which cannot be asked again.
	void refused(int32_t choice, int32_t message) const {
		self.can_say()[u32(choice - ask_for_loan)] = 0;
		say(message, 0);
		reset_choices();
		darken();
	}

	void say_ask_for_loan() const {
		noise(1);
		sound(0x15);
		const bool lends = direct_at<players::propose_loan>(c, depth, theirs(), our_offers(), their_offers(), me(), false, true);
		if (lends) {
			self.mode() = 3;
			self.their_proposal() = 1;
			self.outcome() = 2;
			proposed(offers_loan);
		} else {
			refused(ask_for_loan, refuses_loan);
		}
		noise(0);
	}

	void say_ask_for_maps() const {
		noise(1);
		sound(0x15);
		const bool trades = direct_at<players::propose_map_0>(c, depth, theirs(), our_offers(), their_offers(), me(), false, true);
		self.can_say()[ask_for_maps - ask_for_loan] = 0;
		if (trades) {
			self.mode() = 3;
			self.their_proposal() = 1;
			proposed(offers_maps);
		} else {
			say(refuses_maps, 0);
			reset_choices();
			darken();
		}
		noise(0);
	}

	void say_demand_peace() const {
		noise(1);
		const bool yields =
		    direct_at<players::crowded_by>(c, depth, theirs(), me()) &&
		    direct_at<players::ai_offer_peace>(c, depth, mine(), their_offers(), our_offers(), other(), false);
		if (yields) {
			self.mode() = 3;
			self.their_proposal() = 1;
			self.outcome() = 2;
			proposed(yields_peace);
		} else {
			refused(demand_peace, defies_threat);
		}
		noise(0);
	}

	void say_ask_for_passage() const {
		noise(1);
		const bool grants =
		    direct_at<players::propose_passage>(c, depth, theirs(), our_offers(), their_offers(), me(), false, true);
		if (grants) {
			self.mode() = 1;
			self.outcome() = 0;
			say(thanks, 0);
			make_deal(true);
		} else {
			self.can_say()[ask_for_passage - ask_for_loan] = 0;
			// A third party whose regard of the other stands in the way.
			const int32_t third = direct_at<players::third_of_relation_3>(c, depth, mine(), other());
			if (third != -1)
				say(refuses_over_third, third);
			else
				say(refuses_passage, 0);
			reset_choices();
			darken();
		}
		noise(0);
	}

	void say_warn_off() const {
		self.can_say()[warn_off - ask_for_loan] = 0;
		say(will_retreat, 0);
		reset_choices();
		brighten();
	}

	void say_threaten_trespassers() const {
		raise_relation(Player::threats);
		noise(1);
		const bool provoked = direct_at<players::roll_to_declare_war>(c, depth, theirs(), me());
		if ((provoked || (theirs().contact()[u32(me())] & 0x20)) && !(theirs().treaties()[u32(me())] & 4)) {
			war_by_them();
			return;
		}
		bounce(other(), me());
		self.can_say()[threaten_trespassers - ask_for_loan] = 0;
		say(will_go_home, 0);
		reset_choices();
		brighten();
		noise(0);
	}

	void say_pay_tribute() const {
		raise_relation(7);
		self.mode() = 1;
		self.outcome() = 0;
		say(accepts_tribute, 0);
		make_deal(false);
	}

	void say_refuse_tribute() const {
		raise_relation(8);
		noise(1);
		if (direct_at<players::roll_to_declare_war>(c, depth, theirs(), me()) && !(theirs().treaties()[u32(me())] & 4)) {
			war_by_them();
			return;
		}
		self.mode() = 1;
		self.outcome() = 0;
		say(calls_bluff, 0);
		clear_table(By::inline_code, By::method);
		assemble();
		reset_choices();
		brighten();
		noise(0);
	}

	void say_promise_retreat() const {
		self.mode() = 1;
		self.outcome() = 0;
		say(warned_off, 0);
		reset_choices();
		darken();
	}

	void say_promise_to_go_home() const {
		// Only this machine's doing clears the other's count [guess] of it.
		if (bounce(me(), other())) theirs().unknown_db0()[u32(me())] = 0;
		self.mode() = 1;
		self.outcome() = 0;
		say(overlooks, 0);
		assemble();
		reset_choices();
		brighten();
	}

	void say_declare_war() const {
		construct_game_popup(c, depth, popup);
		const War answer = ask_war(popup, has_treaty());
		civ3::direct_at<civ3::ui::game_popup_destruct>(c, depth, civ3::GamePopup(c, popup.addr));
		if (answer != War::confirmed || (theirs().treaties()[u32(me())] & 4)) return;
		if (multiplayer())
			direct_at<net::send_war>(c, depth, the_mp_object(c), me(), other());
		else
			direct_at<players::declare_war>(c, depth, mine(), other(), int32_t{self.outcome() == 1});
		close();
	}

	void say_leave() const {
		if (!self.meeting() && self.outcome() != 5)
			close();
		else
			leave_meeting(By::inline_code, By::method);
	}

	// Where the choices' rows start: lower while the table is shown.
	int32_t choices_top() const { return self.mode() == 2 || self.mode() == 3 ? 0x8a : 0; }

	// Whether the click is among the player's choices, the nine rows under
	// the other's words.
	bool in_choices() const {
		if (x < 0x130 || x > 0x2d8) return false;
		const uint32_t top = u32(choices_top());
		const uint32_t first = top + 3 * u32(line_height()) + 0x15e;
		if (y < i32(first)) return false;
		const uint32_t rows = 3 * u32(line_height());
		const uint32_t height = rows + u32(line_height());
		return y <= i32(top + 3 * height + 0x15e);
	}

	// A click among the choices: what the row's choice does.
	void click_choice() const {
		if (self.mode() == 2 && self.trade_state() != DiplomacyForm::new_deal) return;
		const TripleList choices = self.our_choices();
		int32_t lines = 0;
		for (uint32_t at = choices.head().get(); at; at = TripleNode(c, at).next().get())
			lines += TripleNode(c, at).item()[2];
		const uint32_t above = 3 * u32(line_height()) + u32(choices_top()) + 0x15e;
		const int32_t row = divide(c, i32(u32(y) - above), line_height());
		// The choices end at the ninth row.
		const uint32_t three = 3 * u32(line_height());
		const uint32_t two = three - u32(line_height());
		const uint32_t room = 3 * (two + u32(line_height()));
		int32_t end = divide(c, i32(room), line_height()) - lines;
		for (uint32_t at = choices.head().get(); at; at = TripleNode(c, at).next().get()) {
			const TripleNode choice(c, at);
			const int32_t start = end;
			end += choice.item()[2];
			if (row < start || row >= end) continue;
			sound(0x1b);
			say_choice(choice.item()[0]);
			return;
		}
	}

	void say_choice(int32_t choice) const {
		switch (choice) {
		case accept: return say_accept();
		case refuse: return say_refuse();
		case counter: return say_counter();
		case threaten: return say_threaten();
		case ask_for_counter: return say_ask_for_counter();
		case offer:
			sound(0x15);
			return offer_deal(1);
		case ask_about_deal: return say_ask_about_deal();
		case give: return offer_deal(2);
		case ask_for_exchange: return say_ask_for_exchange();
		case never_mind: return say_never_mind();
		case propose: return say_propose();
		case understand: return say_understand();
		case ask_for_loan: return say_ask_for_loan();
		case ask_for_maps: return say_ask_for_maps();
		case demand_peace: return say_demand_peace();
		case ask_for_peace: return ask_peace();
		case ask_for_passage: return say_ask_for_passage();
		case warn_off: return say_warn_off();
		case threaten_trespassers: return say_threaten_trespassers();
		case pay_tribute: return say_pay_tribute();
		case refuse_tribute: return say_refuse_tribute();
		case promise_retreat: return say_promise_retreat();
		case promise_to_go_home: return say_promise_to_go_home();
		case declare_war: return say_declare_war();
		case leave: return say_leave();
		default: return;
		}
	}

	// The lists of what can be traded.

	bool is_open(bool ours, int32_t k) const { return (ours ? self.our_open() : self.their_open())[u32(k)] != 0; }
	Field<int32_t> count(bool ours, int32_t k) const { return (ours ? self.our_counts() : self.their_counts())[u32(k)]; }
	// A side's list's rows: its open categories, and the items of those
	// expanded.
	int32_t rows(bool ours) const {
		int32_t n = 0;
		for (int32_t k = 0; k < DiplomacyForm::category_count; ++k) {
			if (!is_open(ours, k)) continue;
			++n;
			if (self.expanded()[u32(k)]) n += count(ours, k);
		}
		return n;
	}
	// The lists' room in pixels, less where a network game with a person
	// shows the expressions' buttons.
	int32_t room(int32_t whole, int32_t with_expressions) const {
		if (multiplayer() && person())
			return i32(u32(with_expressions) - 4 * u32(radio_button_sprites(c)[0].height().get()));
		return whole;
	}

	// A click on a side's list, while a deal is being made: on a category,
	// or on one of an expanded category's items.
	void click_list(bool ours) const {
		if (self.mode() != 2 || self.trade_state() != DiplomacyForm::new_deal) return;
		// A person's own list is theirs to offer from.
		if (person() && !ours) return;
		const int32_t first = ours ? self.first_ours() : self.first_theirs();
		int32_t row = divide(c, y - 0xe4, line_height()) + first;
		for (int32_t k = 0; k < DiplomacyForm::category_count; ++k) {
			if (!is_open(ours, k)) continue;
			if (row == 0) return click_category(ours, k);
			if (!self.expanded()[u32(k)]) {
				--row;
				continue;
			}
			const int32_t items = count(ours, k);
			if (row <= items) return click_item(ours, k, row);
			row -= items + 1;
		}
	}

	// A category with items expanded, or shut and both lists scrolled back to
	// their rows.
	void click_category(bool ours, int32_t k) const {
		if (count(ours, k) <= 0) return;
		if (!self.expanded()[u32(k)]) {
			self.expanded()[u32(k)] = 1;
			return;
		}
		self.expanded()[u32(k)] = 0;
		if (const int32_t n = rows(true); self.first_ours() > n) self.first_ours() = n - 1;
		if (const int32_t n = rows(false); self.first_theirs() > n) self.first_theirs() = n - 1;
	}

	// The amount of gold for an offer of `side`'s, asked on a popup: none
	// where the player cancels, enters none, or enters a sum beyond the
	// side's treasury (and is told so); gold per turn is at most the side's
	// income.
	std::optional<int32_t> ask_gold(Player side, int32_t item) const {
		constexpr int32_t per_turn = 0, sum = 1;
		const auto digits = Frame(c).local<char[16]>(digits_at);
		const uint32_t text = civ3::temp_str(c).addr, entered = civ3::entered_text(c).addr;
		construct_game_popup(c, depth, popup);
		civ3::temp_str(c).bytes()[0] = 0;
		crt::write_decimal(c, digits.addr, 0);
		Bytes(c, text).strcat(Bytes(c, digits.addr));
		Popup(c, popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_askgold.ptr().addr, 6, text, 0x44, 0);
		const Popup p(c, popup.addr);
		civ3::direct_at<civ3::ui::popup_prepare>(c, depth, civ3::Popup(c, popup.addr));
		// In the middle of the 1024 by 768 screen.
		const int32_t top = i32(0x300 - u32(p.height())) / 2, left = i32(0x400 - u32(p.width())) / 2;
		civ3::direct_at<civ3::ui::popup_set_position>(c, depth, civ3::Popup(c, popup.addr), left, top);
		std::optional<int32_t> amount;
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup.addr), 0, 0)) == 0 && crt::read_decimal(c, entered) >= 1) {
			amount = crt::read_decimal(c, entered);
			if (item == sum) {
				if (*amount > i32(u32(side.gold_rest()) + u32(side.gold_key()))) {
					const uint32_t flags = multiplayer() ? 0x4000 : 0;
					Popup(c, popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_notenoughgold.ptr().addr, -1, 0, flags, 0);
					civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup.addr), 0, 0);
					amount.reset();
				}
			} else if (item == per_turn) {
				const int32_t income = i32(static_cast<uint32_t>(civ3::direct_at<civ3::players::total_income>(c, depth,
					civ3::Player(c, side.addr))));
				if (*amount > income) amount = i32(static_cast<uint32_t>(civ3::direct_at<civ3::players::total_income>(c, depth,
					civ3::Player(c, side.addr))));
			}
		}
		destroy_game_popup(c, depth, popup);
		return amount;
	}

	// An item of a list offered: the row's, of those the side has and has
	// not offered.
	void click_item(bool ours, int32_t k, int32_t row) const {
		const Ptr<TradableItem> items = self.items()[u32(k)];
		uint32_t j = 0;
		for (int32_t shown = 0;; ++j) {
			const TradableItem item = items[j];
			const bool listed = ours ? item.ours() && !(item.offered() & DiplomacyForm::by_us)
			                         : item.theirs() && !(item.offered() & DiplomacyForm::by_them);
			if (!listed) continue;
			if (shown == row - 1) break;
			++shown;
		}
		const TradableItem item = items[j];
		if (!(ours ? item.ours_tradable() : item.theirs_tradable())) {
			// Why a resource cannot be traded.
			if (k == DiplomacyForm::strategic_resources || k == DiplomacyForm::luxuries)
				direct_at<diplomacy_form_advise_trade>(c, depth, self);
			return;
		}
		const int32_t id = i32(j);
		if (k == DiplomacyForm::treaties || k == DiplomacyForm::alliances || k == DiplomacyForm::embargoes)
			offer_both(item, k, id);
		else if (ours)
			offer_ours(item, k, id);
		else
			offer_theirs(item, k, id);
	}

	// A treaty, an alliance or an embargo, which both sides offer.
	void offer_both(TradableItem item, int32_t k, int32_t id) const {
		if (person()) {
			if (multiplayer()) {
				direct_at<mp_send_offer>(c, depth, civ3::the_mp_object(c).addr, other(), k, id, 0, 0, -1);
				return table_changed();
			}
			direct_at<players::hotseat_offer_first>(c, depth, mine(), k, id, 0, other());
			direct_at<players::hotseat_offer_first>(c, depth, theirs(), k, id, 0, me());
		}
		put_first(their_offers(), new_offer(k, id, 0));
		put_first(our_offers(), new_offer(k, id, 0));
		item.offered() |= DiplomacyForm::by_them | DiplomacyForm::by_us;
		count(true, k) -= 1;
		count(false, k) -= 1;
		// Peace, an alliance and a right of passage change what else can be
		// traded.
		if (k == DiplomacyForm::treaties) assemble();
		table_changed();
	}

	void offer_theirs(TradableItem item, int32_t k, int32_t id) const {
		int32_t amount = 0;
		if (k == DiplomacyForm::gold) {
			const std::optional<int32_t> asked = ask_gold(theirs(), id);
			if (!asked) return;
			amount = *asked;
		}
		put_last(their_offers(), new_offer(k, id, amount));
		item.offered() |= DiplomacyForm::by_them;
		count(false, k) -= 1;
		table_changed();
	}

	void offer_ours(TradableItem item, int32_t k, int32_t id) const {
		int32_t amount = 0;
		if (k == DiplomacyForm::gold) {
			const std::optional<int32_t> asked = ask_gold(mine(), id);
			if (!asked) return;
			amount = *asked;
		}
		if (person()) {
			if (multiplayer()) {
				direct_at<mp_send_offer>(c, depth, civ3::the_mp_object(c).addr, other(), k, id, amount, 0, -1);
				return table_changed();
			}
			direct_at<players::hotseat_offer>(c, depth, mine(), k, id, amount, other());
		}
		put_last(our_offers(), new_offer(k, id, amount));
		item.offered() |= DiplomacyForm::by_us;
		count(true, k) -= 1;
		table_changed();
	}

	// The table.

	bool on_table_rows() const { return y >= 0x1cc && y <= 0x21c; }

	// One of the other's offers taken off the table.
	void take_back_theirs() const {
		const int32_t row = divide(c, y - 0x1cc, line_height()) + self.first_their_offer();
		if (row >= their_offers().count()) return;
		const TripleNode offer = offer_at(their_offers(), row);
		const int32_t kind = offer.item()[0], id = offer.item()[1];
		const TradableItem item = self.items()[u32(kind)][u32(id)];
		const bool peace = kind == DiplomacyForm::treaties && id == 0;
		if (peace && self.meeting()) return leave_meeting(By::inline_code, By::method);
		if (kind == DiplomacyForm::treaties || kind == DiplomacyForm::alliances || kind == DiplomacyForm::embargoes) {
			item.offered() = 0;
			count(true, kind) += 1;
			count(false, kind) += 1;
			if (peace) {
				// Without peace nothing else stays on the table.
				clear_table(By::inline_code, By::method);
				assemble();
				return table_changed();
			}
			take_all(our_offers(), kind, id);
		} else {
			item.offered() &= ~uint32_t{DiplomacyForm::by_them};
			count(false, kind) += 1;
		}
		take(their_offers(), offer);
		table_changed();
	}

	// One of the player's.
	void take_back_ours() const {
		const int32_t row = divide(c, y - 0x1cc, line_height()) + self.first_our_offer();
		if (row >= our_offers().count()) return;
		const TripleNode offer = offer_at(our_offers(), row);
		const int32_t kind = offer.item()[0], id = offer.item()[1];
		const TradableItem item = self.items()[u32(kind)][u32(id)];
		if (person() && !the_game(c).is_offline_mp()) {
			direct_at<mp_send_offer>(c, depth, civ3::the_mp_object(c).addr, other(), kind, id, offer.item()[2].get(), 1, row);
			return;
		}
		const bool peace = kind == DiplomacyForm::treaties && id == 0;
		if (peace && self.meeting()) return leave_meeting(By::inline_code, By::inline_code);
		const auto withdraw = [&](Player from, int32_t to) {
			direct_at<players::hotseat_withdraw>(c, depth, from, offer.item()[0].get(), offer.item()[1].get(),
			                                     offer.item()[2].get(), to);
		};
		if (kind == DiplomacyForm::treaties || kind == DiplomacyForm::alliances || kind == DiplomacyForm::embargoes) {
			item.offered() = 0;
			count(true, kind) += 1;
			count(false, kind) += 1;
			if (peace) {
				clear_table(By::inline_code, By::method);
				assemble();
				return table_changed();
			}
			take_all(their_offers(), kind, id);
			if (the_game(c).is_offline_mp()) {
				withdraw(mine(), other());
				withdraw(theirs(), me());
			}
		} else {
			item.offered() &= ~uint32_t{DiplomacyForm::by_us};
			count(true, kind) += 1;
			if (the_game(c).is_offline_mp()) withdraw(mine(), other());
		}
		take(our_offers(), offer);
		table_changed();
	}

	// A click on the table while a deal is being made: on the other's
	// offers, its left half, with an AI, or on the player's.
	void click_table() const {
		if (x >= 0x13c && x <= 0x205 && on_table_rows()) {
			if (!person()) take_back_theirs();
		} else if (x > 0x205 && x <= 0x2ce && on_table_rows()) {
			take_back_ours();
		}
	}

	// The deals in force.

	// An item of a deal ended for the player `by` with `with`, through the
	// network in a network game; but peace, which the two meet again
	// [guess] to keep.
	void end_item(TripleNode item, int32_t by, int32_t with) const {
		if (item.item()[0] == DiplomacyForm::treaties && item.item()[1] == 0) {
			self.meeting() = 1;
			return;
		}
		const bool network = multiplayer();
		const uint32_t kind = u32(item.item()[0]), id = u32(item.item()[1]), amount = u32(item.item()[2]);
		if (network)
			direct_at<net::send_end_deal_item>(c, depth, the_mp_object(c), by, with, kind, id, amount);
		else
			direct_at<players::end_deal_item>(c, depth, player(c, u32(by)), with, i32(kind), i32(id), i32(amount));
	}

	// A deal in force ended, to make it anew: its items, the other's after
	// its head `theirs_head` and the player's after `ours_head`, go back on
	// the table. Not before the deal's end (its head's turn), nor in a meeting
	// without the war that leaving it is; peace asks first.
	void renegotiate(TripleNode theirs_head, TripleNode ours_head) const {
		const int32_t theirs_items = theirs_head.item()[1], ours_items = ours_head.item()[1];
		if (ours_head.item()[2] > the_game(c).turn()) return;
		if (self.meeting()) {
			construct_game_popup(c, depth, war_popup);
			const War answer = ask_war(war_popup, bound_by_treaty());
			civ3::direct_at<civ3::ui::game_popup_destruct>(c, depth, civ3::GamePopup(c, war_popup.addr));
			if (answer == War::confirmed) close();
			return;
		}
		uint32_t at = theirs_head.addr;
		for (int32_t k = 0; k < theirs_items; ++k) {
			if (at) at = TripleNode(c, at).next().get();
			const TripleNode item(c, at);
			if (item.item()[0] != DiplomacyForm::treaties || item.item()[1] != 0) continue;
			Popup(c, deals_popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_confirm_renegotiate_peace.ptr().addr, -1, 0, 0, 0);
			if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, deals_popup.addr), 0, 0)) != 0) return;
			break;
		}
		if (multiplayer()) {
			direct_at<net::send_end_deals>(c, depth, the_mp_object(c), me(), other());
			return;
		}
		TripleNode theirs_item = direct_at<triple_list::remove>(c, depth, theirs().lists()[u32(me())], theirs_head);
		TripleNode ours_item = direct_at<triple_list::remove>(c, depth, mine().lists()[u32(other())], ours_head);
		clear_table(By::inline_code, By::inline_code);
		for (int32_t k = theirs_items; k > 0; --k) {
			end_item(theirs_item, me(), other());
			// A person's items stay in its deals, and each pass ends the same
			// one.
			if (person()) continue;
			put_last(their_offers(),
			         new_offer(theirs_item.item()[0], theirs_item.item()[1], theirs_item.item()[2]));
			const TripleList deals = theirs().lists()[u32(me())];
			const TripleNode next(c, theirs_item.next().get());
			take(deals, theirs_item);
			theirs_item = next;
		}
		for (int32_t k = ours_items; k > 0; --k) {
			end_item(ours_item, other(), me());
			const uint32_t kind = u32(ours_item.item()[0]), id = u32(ours_item.item()[1]), amount = u32(ours_item.item()[2]);
			TripleNode offer(c, direct_at<crt::operator_new>(c, depth, 0x18u).addr);
			if (offer) offer = direct_at<triple_list::construct_node>(c, depth, offer, i32(kind), i32(id), i32(amount));
			put_last(our_offers(), offer);
			ours_item = direct_at<players::remove_deal_node>(c, depth, player(c, u32(screen_player())), other(), ours_item);
		}
		self.trade_state() = DiplomacyForm::new_deal;
		assemble();
		reset_choices();
	}

	// A click on the deals in force: the row's deal, each as many rows as
	// the longer of its two sides.
	void click_deals() const {
		sound(0x15);
		if (x < 0x13c || x > 0x2ce || !on_table_rows()) return;
		construct_game_popup(c, depth, deals_popup);
		int32_t row = divide(c, y - 0x1cc, line_height()) + self.first_deal();
		TripleNode theirs_head(c, theirs().lists()[u32(me())].head().get());
		TripleNode ours_head(c, mine().lists()[u32(other())].head().get());
		while (theirs_head && ours_head) {
			const int32_t theirs_items = theirs_head.item()[1], ours_items = ours_head.item()[1];
			const int32_t deal_rows = theirs_items > ours_items ? theirs_items : ours_items;
			if (row < deal_rows) {
				renegotiate(theirs_head, ours_head);
				break;
			}
			row -= deal_rows;
			for (int32_t k = i32(u32(theirs_items) + 1); k > 0; --k)
				theirs_head = direct_at<players::next_deal_node>(c, depth, theirs(), screen_player(), theirs_head);
			for (int32_t k = i32(u32(ours_items) + 1); k > 0; --k)
				ours_head = direct_at<players::next_deal_node>(c, depth, player(c, u32(screen_player())), other(), ours_head);
		}
		civ3::direct_at<civ3::ui::game_popup_destruct>(c, depth, civ3::GamePopup(c, deals_popup.addr));
	}

	// The rows of all the deals in force.
	int32_t deals_rows() const {
		int32_t total = 0;
		TripleNode theirs_head = direct_at<players::first_deal_node>(c, depth, theirs(), screen_player());
		TripleNode ours_head = direct_at<players::first_deal_node>(c, depth, player(c, u32(screen_player())), other());
		while (theirs_head && ours_head) {
			const int32_t theirs_items = theirs_head.item()[1], ours_items = ours_head.item()[1];
			total += theirs_items > ours_items ? theirs_items : ours_items;
			for (int32_t k = i32(u32(theirs_items) + 1); k > 0; --k)
				theirs_head = direct_at<players::next_deal_node>(c, depth, theirs(), screen_player(), theirs_head);
			for (int32_t k = i32(u32(ours_items) + 1); k > 0; --k)
				ours_head = direct_at<players::next_deal_node>(c, depth, player(c, u32(screen_player())), other(), ours_head);
		}
		return total;
	}

	// The boxes.

	// The table cleared.
	void box_clear() const {
		if (self.mode() != 2 || self.trade_state() != DiplomacyForm::new_deal) return;
		if (person()) {
			if (multiplayer()) {
				direct_at<mp_send_offer>(c, depth, civ3::the_mp_object(c).addr, other(), 0, 0, 0, 2, -1);
				return;
			}
			empty(mine().hotseat_offers()[u32(other())]);
			empty(theirs().hotseat_offers()[u32(me())]);
		} else if (self.meeting()) {
			return leave_meeting(By::inline_code, By::method);
		} else {
			say_counted(asks_for_proposal);
		}
		clear_table(By::inline_code, By::method);
		assemble();
		reset_choices();
	}

	bool has_deals() const {
		return mine().lists()[u32(other())].head().get() != 0 || theirs().lists()[u32(me())].head().get() != 0;
	}

	// A list scrolled down while rows are left below its room.
	void scroll_list_down(bool ours) const {
		int32_t below = rows(ours);
		const int32_t pixels = room(0x182, 0x193);
		Field<int32_t> first = ours ? self.first_ours() : self.first_theirs();
		const int32_t now = first;
		below -= divide(c, pixels, line_height());
		if (now < below) first = now + 1;
	}

	// The table's rows scrolled down while offers are left below its room.
	void scroll_offers_down(Field<int32_t> first, TripleList offers) const {
		const int32_t now = first;
		const int32_t shown = divide(c, 0x50, line_height());
		const int32_t below = i32(static_cast<uint32_t>(civ3::direct_at<civ3::triple_list::count>(c, depth,
			civ3::TripleList(c, offers.addr)))) - shown;
		if (now < below) first = now + 1;
	}

	// The table itself.
	void box_table() const {
		if (self.mode() == 3) {
			// The other's proposal countered.
			if (x < 0x13c || x > 0x2ce || !on_table_rows() || self.outcome() != 0) return;
			self.mode() = 2;
			say_counted(asks_for_counter);
			reset_choices();
			if (!person()) darken();
		} else if (self.mode() == 2) {
			if (self.trade_state() == DiplomacyForm::new_deal)
				click_table();
			else if (self.trade_state() == DiplomacyForm::deals_in_force)
				click_deals();
		}
	}

	// The advisors' foreign screen over the diplomacy screen, which then
	// runs again.
	void box_advisors() const {
		if (direct_at<diplomacy_form_other_is_person>(c, depth, self) || multiplayer()) return;
		self.leave_at(c, depth, 1);
		self.open() = 1;
		civ3::direct_at<civ3::ui::advisors_open>(c, depth, civ3::the_advisors(c), 3);
		direct_at<diplomacy_form_run>(c, depth, the_diplomacy_form(c), 2u, 0u);
		civ3::direct_at<civ3::ui::window_open>(c, depth, the_diplomacy_form(c).form().window(), 0);
		civ3::direct_at<civ3::ui::window_open>(c, depth, civ3::Window(c, self.addr), 0);
	}

	// A person accepts the deal: sent in a network game; in a hotseat game
	// the player's acceptance turned over, and with both players' the deal
	// made.
	void box_accept() const {
		if (!direct_at<diplomacy_form_other_is_person>(c, depth, self)) return;
		if (!direct_at<game_is_offline_mp>(c, depth, the_game(c))) {
			direct_at<mp_send_accept_deal>(c, depth, civ3::the_mp_object(c).addr, other());
			sound(0xb);
			return;
		}
		const auto screen = [&] { return player(c, u32(screen_player())); };
		const auto in_game = [&](Player p) { return static_cast<uint8_t>(civ3::direct_at<civ3::players::in_game>(c,
			depth, civ3::Player(c, p.addr))) != 0; };
		direct_at<players::toggle_hotseat_accepted>(c, depth, screen(), other());
		if (direct_at<players::hotseat_accepted>(c, depth, screen(), other()) &&
		    direct_at<players::hotseat_accepted>(c, depth, theirs(), screen_player()) && in_game(screen()) && in_game(theirs())) {
			direct_at<players::toggle_hotseat_accepted>(c, depth, screen(), other());
			direct_at<players::toggle_hotseat_accepted>(c, depth, theirs(), screen_player());
			clear(direct_at<players::hotseat_offers>(c, depth, screen(), other()));
			clear(direct_at<players::hotseat_offers>(c, depth, theirs(), screen_player()));
			make_deal(true);
		}
		sound(0xb);
	}

	// A person leaves the screen; false, as nothing is left to paint.
	bool box_leave() const {
		if (!direct_at<diplomacy_form_other_is_person>(c, depth, self)) return true;
		if (direct_at<game_is_offline_mp>(c, depth, the_game(c)))
			close();
		else
			direct_at<net::send_end_audience>(c, depth, the_mp_object(c), other(), 1);
		return false;
	}

	// A click on one of the screen's boxes; false where the screen was left.
	bool click_box() const {
		const auto box = Frame(c).local<uint32_t>(box_at);
		if (direct_at<region_map_at>(c, depth, self.boxes(), x, y, box.ptr(), gaddr<uint32_t>(0)) == -1) return true;
		sound(0x1b);
		switch (box.get()) {
		case DiplomacyForm::clear_table_box: box_clear(); break;
		case DiplomacyForm::new_deal_box:
			if (self.mode() == 2 && self.trade_state() == DiplomacyForm::deals_in_force && has_deals())
				self.trade_state() = DiplomacyForm::new_deal;
			break;
		case DiplomacyForm::active_deals_box:
			if (self.mode() == 2 && self.trade_state() == DiplomacyForm::new_deal && has_deals())
				self.trade_state() = DiplomacyForm::deals_in_force;
			break;
		case DiplomacyForm::ours_up_box:
			if (self.first_ours() > 0) self.first_ours() -= 1;
			break;
		case DiplomacyForm::ours_down_box: scroll_list_down(true); break;
		case DiplomacyForm::theirs_up_box:
			if (!person() && self.first_theirs() > 0) self.first_theirs() -= 1;
			break;
		case DiplomacyForm::theirs_down_box:
			if (!person()) scroll_list_down(false);
			break;
		case DiplomacyForm::table_box: box_table(); break;
		case DiplomacyForm::their_offers_up_box:
			if (self.first_their_offer() > 0) self.first_their_offer() -= 1;
			break;
		case DiplomacyForm::their_offers_down_box: scroll_offers_down(self.first_their_offer(), their_offers()); break;
		case DiplomacyForm::our_offers_up_box:
			if (self.trade_state() == DiplomacyForm::new_deal) {
				if (self.first_our_offer() > 0) self.first_our_offer() -= 1;
			} else if (self.first_deal() > 0) {
				self.first_deal() -= 1;
			}
			break;
		case DiplomacyForm::our_offers_down_box:
			if (self.trade_state() == DiplomacyForm::new_deal) {
				scroll_offers_down(self.first_our_offer(), our_offers());
			} else {
				const int32_t below = deals_rows();
				const int32_t now = self.first_deal();
				if (now < below - divide(c, 0x50, line_height())) self.first_deal() = now + 1;
			}
			break;
		case DiplomacyForm::advisor_head_box: box_advisors(); break;
		case DiplomacyForm::advisor_words_box:
			// The foreign advisor's word again.
			if (direct_at<diplomacy_form_other_is_person>(c, depth, self)) break;
			self.advice_stays() = 0;
			civ3::direct_at<civ3::ui::advisor_say>(c, depth, civ3::the_advisor_words(c), other());
			sound(0x13);
			break;
		case DiplomacyForm::accept_box: box_accept(); break;
		case DiplomacyForm::send_box: return box_leave();
		default: break;
		}
		return true;
	}

	// The click; false where the screen was left.
	bool run() const {
		if (in_choices() && !person()) {
			click_choice();
			return true;
		}
		const bool ours = x >= 0x319 && x <= 0x3de, theirs_list = x >= 0x2c && x <= 0xf1;
		if ((ours || theirs_list) && y >= 0xe4 && y <= room(0x266, 0x277)) {
			click_list(ours);
			return true;
		}
		return click_box();
	}

	// In a network game with a person, a click on one of the three radio
	// buttons under the player's list: the leader's expression [guess]
	// chosen and sent.
	void click_expression() const {
		if (!direct_at<diplomacy_form_other_is_person>(c, depth, self)) return;
		if (direct_at<game_is_offline_mp>(c, depth, the_game(c))) return;
		const Sprite radio = radio_button_sprites(c)[0];
		if (x < 0x31c || x >= i32(u32(direct_at<sprite_width>(c, depth, radio)) + 0x31c)) return;
		if (y >= 0x286 || y < i32(0x280 - 3 * u32(direct_at<sprite_height>(c, depth, radio)))) return;
		const uint32_t from_top = u32(y) + 3 * u32(direct_at<sprite_height>(c, depth, radio)) - 0x280;
		const int32_t chosen = divide(c, i32(from_top), i32(u32(direct_at<sprite_height>(c, depth, radio)) + 2));
		self.hovered_expression() = chosen;
		self.expression() = chosen;
		direct_at<net::send_expression>(c, depth, the_mp_object(c), screen_player(), other(), chosen);
	}
};

} // namespace

void diplomacy_form_handle_left_click(rc::Cpu& c, DiplomacyForm self, int32_t x, int32_t y) {
	// The advisor's words stand anew.
	self.advice_shade() = 0;
	self.advice_fades() = 0;
	self.advice_time() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	const Click click{c, self, x, y};
	if (!click.run()) return;
	click.click_expression();
	self.form().window().paint_at(c, depth);
}

uint32_t diplomacy_form_run(rc::Cpu& c, DiplomacyForm self, uint32_t flags, uint32_t a) {
	return static_cast<uint32_t>(::civ3::Window(c, self.addr).run(c, flags, 0, a));
}

bool diplomacy_form_other_is_person(rc::Cpu& c, DiplomacyForm self) {
	return (the_game(c).human_players() & (1u << (player(c, u32(self.other())).id() & 31))) != 0;
}

int32_t sprite_width(rc::Cpu&, Sprite self) { return self.width(); }
int32_t sprite_height(rc::Cpu&, Sprite self) { return self.height(); }

uint8_t game_is_offline_mp(rc::Cpu&, Game self) { return self.is_offline_mp(); }

int32_t main_screen_player(rc::Cpu&, MainScreen self) { return self.screen_player(); }

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_handle_left_click, civ3::ui::diplomacy_form_handle_left_click);
CIV3_ADAPTER(diplomacy_form_run, civ3::ui::diplomacy_form_run);
CIV3_ADAPTER(diplomacy_form_other_is_person, civ3::ui::diplomacy_form_other_is_person);
CIV3_ADAPTER(sprite_width, civ3::ui::sprite_width);
CIV3_ADAPTER(sprite_height, civ3::ui::sprite_height);
CIV3_ADAPTER(game_is_offline_mp, civ3::ui::game_is_offline_mp);
CIV3_ADAPTER(main_screen_player, civ3::ui::main_screen_player);
