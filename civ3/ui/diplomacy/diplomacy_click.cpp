// The diplomacy screen's clicks (civ3/include/civ3/ui/diplomacy_click.h).

#include "civ3/guest/bytes.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/files.h"
#include "civ3/game/audio.h"
#include "civ3/ui/game_popup.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/game/player.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/diplomacy_window.h"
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
#include "civ3/engine/snippets.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/territory.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_deal.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/regions.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// The original's frame, which the calls go below: three game popups, the
// box found and the digits of a number, whose addresses it passes on.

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

// The original's idiv, which traps on a zero divisor.

// A click on the screen.
struct Click {
		const DiplomacyForm self;
	const int32_t x, y;
	// The popup of most questions, the one a deal in force is ended on, and
	// the war's question while that one lives.
	civ3::storage_t<GamePopup> popup_storage{};
	civ3::storage_t<GamePopup> popup_value{};
	civ3::storage_t<GamePopup> popup_value_2{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage), deals_popup = civ3::local_view<GamePopup>(popup_value), war_popup = civ3::local_view<GamePopup>(popup_value_2);

	// The two parties.
	int32_t me() const { return civ3::the_main_screen().screen_player(); }
	int32_t other() const { return self.other(); }
	Player mine() const { return player(me()); }
	Player theirs() const { return player(other()); }
	bool person() const { return (the_game().human_players() & (1u << (theirs().id() & 31))) != 0; }
	bool multiplayer() const { return civ3::net::is_multiplayer(); }
	int32_t screen_player() const { return main_screen_player(civ3::the_main_screen()); }

	// The offers on the table.
	TripleList their_offers() const { return self.their_offers()[other()]; }
	TripleList our_offers() const { return self.our_offers()[other()]; }

	Surface surface() const { return self.form().surface(); }
	int32_t line_height() const { return static_cast<int32_t>(civ3::engine::surface_line_height(surface())); }
	void sound(uint32_t effect) const { civ3::game::play_sound_effect(effect); }

	// The screen's parts.
	void assemble() const { diplomacy_form_assemble_tradable_items(self); }
	void reset_choices() const { diplomacy_form_reset_our_message_choices(self); }
	void close() const { diplomacy_form_close(self); }
	// The leader's art, a step toward its pleased or its angry end [guess].
	void brighten() const { leader_art_mood_up(self.leader()); }
	void darken() const { leader_art_mood_down(self.leader()); }
	// The deal on the table made, `counted` among the two's trades.
	void make_deal(bool counted) const { diplomacy_form_accept_deal(self, counted); }
	// The table put to the other: as a demand (0), a trade (1) or a gift (2).
	void offer_deal(int32_t how) const { diplomacy_form_propose_deal(self, how); }
	void ask_peace() const { diplomacy_form_ask_peace(self); }

	// A network game's draws of the AI's answers are marked [guess].
	void noise(uint8_t on) const {
		if (multiplayer()) the_mp_object().online_rand_noise() = on;
	}

	void set_their_message(int32_t message, int32_t arg, int32_t lines) const {
		self.their_message() = message;
		self.their_message_arg() = arg;
		self.their_message_lines() = lines;
	}

	// The other's words, one more of them.
	void say(int32_t message, int32_t arg) const {
		self.messages_said() += 1;
		set_their_message(message, arg, diplomacy_form_set_their_message(self, message, arg, 0x1a8));
	}

	// The same for words the screen prints itself and counts the lines of.
	void say_counted(int32_t message) const {
		self.messages_said() += 1;
		civ3::engine::surface_set_font(surface(), civ3::ui::font_get(0xe, 0), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
		civ3::ui::diplomacy_form_print_any_message(self, message, 0);
		int32_t lines = 0;
		for (gaddr<const char> text = civ3::temp_str().ptr(); text; ++lines)
			text = civ3::ui::surface_wrap_line(surface(), text, 0x1a8);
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
	void clear(TripleList list) const { triple_list::clear(list); }
	void empty(TripleList list) const {
		for (TripleNode at = *list.head(); at;) {
			const TripleNode next = *at.next();
			at.delete_with(1);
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
		if (self.meeting()) civ3::ui::diplomacy_form_end_meeting(self);
		self.first_their_offer() = 0;
		self.first_our_offer() = 0;
	}

	// An offer made, and put first or last on a list.
	TripleNode new_offer(int32_t kind, int32_t id, int32_t amount) const {
		const TripleNode node = TripleNode(crt::operator_new(sizeof(civ3::storage_t<TripleNode>)).as<TripleNode>());
		if (node) {
			node.vtable() = CIV3_VTABLE(triple_node_vtable);
			node.item()[0] = kind;
			node.item()[1] = id;
			node.item()[2] = amount;
			node.next().set(nullptr);
			node.prev().set(nullptr);
		}
		return node;
	}
	void put_first(TripleList list, TripleNode node) const {
		if (const TripleNode head = *list.head()) {
			head.prev().set(node);
			node.next().set(list.head().get());
		} else {
			list.tail().set(node);
		}
		list.head().set(node);
		list.count() += 1;
	}
	void put_last(TripleList list, TripleNode node) const {
		if (const TripleNode tail = TripleNode(list.tail().get())) {
			tail.next().set(node);
			node.prev().set(list.tail().get());
		} else {
			list.head().set(node);
		}
		list.tail().set(node);
		list.count() += 1;
	}
	// An offer taken off its list and deleted.
	void take(TripleList list, TripleNode node) const {
		triple_list::unlink(list, node);
		node.delete_with(1);
		list.count() -= 1;
	}
	// Every offer of a kind and item taken off a list.
	void take_all(TripleList list, int32_t kind, int32_t id) const {
		for (TripleNode at = *list.head(); at;) {
			const TripleNode node = at;
			at = *node.next();
			if (node.item()[0] == kind && node.item()[1] == id) take(list, node);
		}
	}
	// The offer of a row of a list: the row's node, or the last where the
	// list ends before it.
	TripleNode offer_at(TripleList list, int32_t row) const {
		TripleNode at = *list.head();
		for (; row > 0; --row)
			if (at) at = *at.next();
		return at;
	}

	// One of the other's counts about the player raised, through the network
	// in a network game.
	void raise_relation(uint32_t which) const {
		if (multiplayer()) {
			const int32_t count = theirs().relations()[me()][which];
			net::send_relation(the_mp_object(), other(), me(), which, count + 1);
		} else {
			theirs().relations()[me()][which] += 1;
		}
	}

	// The other declares war on the player, and the screen closes.
	void war_by_them() const {
		if (multiplayer())
			net::send_war(the_mp_object(), other(), me());
		else
			players::declare_war(theirs(), me(), 0);
		close();
		noise(0);
	}

	// A player's units sent out of another's territory; whether by this
	// machine rather than through the network.
	bool bounce(int32_t whose, int32_t from) const {
		if (multiplayer()) {
			mp_send_bounce_trespassers(civ3::the_mp_object(), whose, from);
			return false;
		}
		players::bounce_trespassers(player(whose), from);
		return true;
	}

	// Whether a treaty with the other forbids a war [guess], asked of the
	// player's treaties or by their method, as each place of the original
	// does.
	bool bound_by_treaty() const { return (mine().treaties()[other()] & 4) != 0; }
	bool has_treaty() const {
		return civ3::players::has_treaty(mine(), other(), 4) != 0;
	}

	// The question before a war on a popup: where a treaty forbids it, that
	// it cannot be; else whether to go to war.
	enum class War : uint8_t { forbidden, refused, confirmed };
	War ask_war(GamePopup on, bool forbidden) const {
		const gaddr<const char> key = forbidden ? ::civ3::source_literals::str_cant_confirm_war.ptr() : ::civ3::source_literals::str_confirm_war.ptr();
		civ3::ui::popup_form_set_text(on.as<civ3::Popup>(), civ3::script_path().ptr(), key, -1, nullptr, 0, nullptr);
		const uint32_t answer = static_cast<uint32_t>(civ3::ui::popup_show(on.as<civ3::Popup>(), 0, 0));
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
			civ3::ui::game_popup_construct(popup);
			forbidden = bound_by_treaty();
		} else {
			construct_game_popup(popup);
			forbidden = has_treaty();
		}
		const War answer = ask_war(popup, forbidden);
		if (answer == War::forbidden && forbidden_end == By::inline_code) {
			destroy_game_popup(popup);
			return;
		}
		civ3::ui::game_popup_destruct(popup);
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
		return players::make_up_deal(asked, first, second, asker, 0u, 1u, demanding);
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
		const int32_t answer = players::consider_trade(theirs(), our_offers(), their_offers(), me(), 0u, 1u, false, false, gaddr<int32_t>(nullptr), gaddr<int32_t>(nullptr), gaddr<int32_t>(nullptr));
		if (answer == 0x24) {
			say(would_accept, 0);
			brighten();
		} else if (mine().at_war()[other()] && self.items()[DiplomacyForm::treaties][0].offered() != 0 &&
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
		self.can_say()[choice - ask_for_loan] = 0;
		say(message, 0);
		reset_choices();
		darken();
	}

	void say_ask_for_loan() const {
		noise(1);
		sound(0x15);
		const bool lends = players::propose_loan(theirs(), our_offers(), their_offers(), me(), false, true);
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
		const bool trades = players::propose_map_0(theirs(), our_offers(), their_offers(), me(), false, true);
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
		    players::crowded_by(theirs(), me()) &&
		    players::ai_offer_peace(mine(), their_offers(), our_offers(), other(), false);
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
		    players::propose_passage(theirs(), our_offers(), their_offers(), me(), false, true);
		if (grants) {
			self.mode() = 1;
			self.outcome() = 0;
			say(thanks, 0);
			make_deal(true);
		} else {
			self.can_say()[ask_for_passage - ask_for_loan] = 0;
			// A third party whose regard of the other stands in the way.
			const int32_t third = players::third_of_relation_3(mine(), other());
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
		const bool provoked = players::roll_to_declare_war(theirs(), me());
		if ((provoked || (theirs().contact()[me()] & 0x20)) && !(theirs().treaties()[me()] & 4)) {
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
		if (players::roll_to_declare_war(theirs(), me()) && !(theirs().treaties()[me()] & 4)) {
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
		if (bounce(me(), other())) theirs().unknown_db0()[me()] = 0;
		self.mode() = 1;
		self.outcome() = 0;
		say(overlooks, 0);
		assemble();
		reset_choices();
		brighten();
	}

	void say_declare_war() const {
		construct_game_popup(popup);
		const War answer = ask_war(popup, has_treaty());
		civ3::ui::game_popup_destruct(popup);
		if (answer != War::confirmed || (theirs().treaties()[me()] & 4)) return;
		if (multiplayer())
			net::send_war(the_mp_object(), me(), other());
		else
			players::declare_war(mine(), other(), int32_t{self.outcome() == 1});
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
		const uint32_t top = static_cast<uint32_t>(choices_top());
		const uint32_t first = top + 3 * static_cast<uint32_t>(line_height()) + 0x15e;
		if (y < static_cast<int32_t>(first)) return false;
		const uint32_t rows = 3 * static_cast<uint32_t>(line_height());
		const uint32_t height = rows + static_cast<uint32_t>(line_height());
		return y <= static_cast<int32_t>(top + 3 * height + 0x15e);
	}

	// A click among the choices: what the row's choice does.
	void click_choice() const {
		if (self.mode() == 2 && self.trade_state() != DiplomacyForm::new_deal) return;
		const TripleList choices = self.our_choices();
		int32_t lines = 0;
		for (TripleNode at = *choices.head(); at; at = *at.next())
			lines += at.item()[2];
		const uint32_t above = 3 * static_cast<uint32_t>(line_height()) + static_cast<uint32_t>(choices_top()) + 0x15e;
		const int32_t row = civ3::checked_div(static_cast<int32_t>(static_cast<uint32_t>(y) - above), line_height(), "diplomacy_form_handle_left_click");
		// The choices end at the ninth row.
		const uint32_t three = 3 * static_cast<uint32_t>(line_height());
		const uint32_t two = three - static_cast<uint32_t>(line_height());
		const uint32_t room = 3 * (two + static_cast<uint32_t>(line_height()));
		int32_t end = civ3::checked_div(static_cast<int32_t>(room), line_height(), "diplomacy_form_handle_left_click") - lines;
		for (TripleNode at = *choices.head(); at; at = *at.next()) {
			const TripleNode choice = at;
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

	bool is_open(bool ours, int32_t k) const { return (ours ? self.our_open() : self.their_open())[k] != 0; }
	Field<int32_t> count(bool ours, int32_t k) const { return (ours ? self.our_counts() : self.their_counts())[k]; }
	// A side's list's rows: its open categories, and the items of those
	// expanded.
	int32_t rows(bool ours) const {
		int32_t n = 0;
		for (int32_t k = 0; k < DiplomacyForm::category_count; ++k) {
			if (!is_open(ours, k)) continue;
			++n;
			if (self.expanded()[k]) n += count(ours, k);
		}
		return n;
	}
	// The lists' room in pixels, less where a network game with a person
	// shows the expressions' buttons.
	int32_t room(int32_t whole, int32_t with_expressions) const {
		if (multiplayer() && person())
			return static_cast<int32_t>(static_cast<uint32_t>(with_expressions) - 4 * static_cast<uint32_t>(radio_button_sprites()[0].height().get()));
		return whole;
	}

	// A click on a side's list, while a deal is being made: on a category,
	// or on one of an expanded category's items.
	void click_list(bool ours) const {
		if (self.mode() != 2 || self.trade_state() != DiplomacyForm::new_deal) return;
		// A person's own list is theirs to offer from.
		if (person() && !ours) return;
		const int32_t first = ours ? self.first_ours() : self.first_theirs();
		int32_t row = civ3::checked_div(y - 0xe4, line_height(), "diplomacy_form_handle_left_click") + first;
		for (int32_t k = 0; k < DiplomacyForm::category_count; ++k) {
			if (!is_open(ours, k)) continue;
			if (row == 0) return click_category(ours, k);
			if (!self.expanded()[k]) {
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
		if (!self.expanded()[k]) {
			self.expanded()[k] = 1;
			return;
		}
		self.expanded()[k] = 0;
		if (const int32_t n = rows(true); self.first_ours() > n) self.first_ours() = n - 1;
		if (const int32_t n = rows(false); self.first_theirs() > n) self.first_theirs() = n - 1;
	}

	// The amount of gold for an offer of `side`'s, asked on a popup: none
	// where the player cancels, enters none, or enters a sum beyond the
	// side's treasury (and is told so); gold per turn is at most the side's
	// income.
	std::optional<int32_t> ask_gold(Player side, int32_t item) const {
		constexpr int32_t per_turn = 0, sum = 1;
		civ3::storage_t<char[16]> digits_storage{};
		const auto digits = civ3::local_view<char[16]>(digits_storage);
		const gaddr<char> text = civ3::temp_str().ptr(), entered = snippet_state::entered_text()[0].ptr();
		construct_game_popup(popup);
		civ3::temp_str().bytes()[0] = 0;
		crt::write_decimal(digits.ptr().as<char>(), 0);
		Bytes(text).strcat(civ3::bytes_of(digits));
		popup.as<Popup>().set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_askgold.ptr(), 6, text, 0x44, 0);
		const Popup p = popup.as<Popup>();
		civ3::ui::popup_prepare(popup.as<civ3::Popup>());
		// In the middle of the 1024 by 768 screen.
		const int32_t top = static_cast<int32_t>(0x300 - static_cast<uint32_t>(p.height())) / 2, left = static_cast<int32_t>(0x400 - static_cast<uint32_t>(p.width())) / 2;
		civ3::ui::popup_set_position(popup.as<civ3::Popup>(), left, top);
		std::optional<int32_t> amount;
		if (static_cast<uint32_t>(civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0)) == 0 && crt::read_decimal(entered) >= 1) {
			amount = crt::read_decimal(entered);
			if (item == sum) {
				if (*amount > static_cast<int32_t>(static_cast<uint32_t>(side.gold_rest()) + static_cast<uint32_t>(side.gold_key()))) {
					const uint32_t flags = multiplayer() ? 0x4000 : 0;
					popup.as<Popup>().set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_notenoughgold.ptr(), -1, 0, flags, 0);
					civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0);
					amount.reset();
				}
			} else if (item == per_turn) {
				const int32_t income = static_cast<int32_t>(static_cast<uint32_t>(civ3::players::total_income(side)));
				if (*amount > income) amount = static_cast<int32_t>(static_cast<uint32_t>(civ3::players::total_income(side)));
			}
		}
		destroy_game_popup(popup);
		return amount;
	}

	// An item of a list offered: the row's, of those the side has and has
	// not offered.
	void click_item(bool ours, int32_t k, int32_t row) const {
		const civ3::gaddr<TradableItem> items = self.items()[k].get();
		uint32_t j = 0;
		for (int32_t shown = 0;; ++j) {
			const TradableItem item = TradableItem(items.plus(static_cast<int32_t>(j)));
			const bool listed = ours ? item.ours() && !(item.offered() & DiplomacyForm::by_us)
			                         : item.theirs() && !(item.offered() & DiplomacyForm::by_them);
			if (!listed) continue;
			if (shown == row - 1) break;
			++shown;
		}
		const TradableItem item = TradableItem(items.plus(static_cast<int32_t>(j)));
		if (!(ours ? item.ours_tradable() : item.theirs_tradable())) {
			// Why a resource cannot be traded.
			if (k == DiplomacyForm::strategic_resources || k == DiplomacyForm::luxuries)
				diplomacy_form_advise_trade(self);
			return;
		}
		const int32_t id = static_cast<int32_t>(j);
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
				mp_send_offer(civ3::the_mp_object(), other(), k, id, 0, 0, -1);
				return table_changed();
			}
			players::hotseat_offer_first(mine(), k, id, 0, other());
			players::hotseat_offer_first(theirs(), k, id, 0, me());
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
				mp_send_offer(civ3::the_mp_object(), other(), k, id, amount, 0, -1);
				return table_changed();
			}
			players::hotseat_offer(mine(), k, id, amount, other());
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
		const int32_t row = civ3::checked_div(y - 0x1cc, line_height(), "diplomacy_form_handle_left_click") + self.first_their_offer();
		if (row >= their_offers().count()) return;
		const TripleNode offer = offer_at(their_offers(), row);
		const int32_t kind = offer.item()[0], id = offer.item()[1];
		const TradableItem item = self.items()[kind][id];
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
		const int32_t row = civ3::checked_div(y - 0x1cc, line_height(), "diplomacy_form_handle_left_click") + self.first_our_offer();
		if (row >= our_offers().count()) return;
		const TripleNode offer = offer_at(our_offers(), row);
		const int32_t kind = offer.item()[0], id = offer.item()[1];
		const TradableItem item = self.items()[kind][id];
		if (person() && !the_game().is_offline_mp()) {
			mp_send_offer(civ3::the_mp_object(), other(), kind, id, offer.item()[2].get(), 1, row);
			return;
		}
		const bool peace = kind == DiplomacyForm::treaties && id == 0;
		if (peace && self.meeting()) return leave_meeting(By::inline_code, By::inline_code);
		const auto withdraw = [&](Player from, int32_t to) {
			players::hotseat_withdraw(from, offer.item()[0].get(), offer.item()[1].get(), offer.item()[2].get(), to);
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
			if (the_game().is_offline_mp()) {
				withdraw(mine(), other());
				withdraw(theirs(), me());
			}
		} else {
			item.offered() &= ~uint32_t{DiplomacyForm::by_us};
			count(true, kind) += 1;
			if (the_game().is_offline_mp()) withdraw(mine(), other());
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
		const uint32_t kind = static_cast<uint32_t>(item.item()[0]), id = static_cast<uint32_t>(item.item()[1]), amount = static_cast<uint32_t>(item.item()[2]);
		if (network)
			net::send_end_deal_item(the_mp_object(), by, with, kind, id, amount);
		else
			players::end_deal_item(player(by), with, static_cast<int32_t>(kind), static_cast<int32_t>(id), static_cast<int32_t>(amount));
	}

	// A deal in force ended, to make it anew: its items, the other's after
	// its head `theirs_head` and the player's after `ours_head`, go back on
	// the table. Not before the deal's end (its head's turn), nor in a meeting
	// without the war that leaving it is; peace asks first.
	void renegotiate(TripleNode theirs_head, TripleNode ours_head) const {
		const int32_t theirs_items = theirs_head.item()[1], ours_items = ours_head.item()[1];
		if (ours_head.item()[2] > the_game().turn()) return;
		if (self.meeting()) {
			construct_game_popup(war_popup);
			const War answer = ask_war(war_popup, bound_by_treaty());
			civ3::ui::game_popup_destruct(war_popup);
			if (answer == War::confirmed) close();
			return;
		}
		TripleNode at = theirs_head;
		for (int32_t k = 0; k < theirs_items; ++k) {
			if (at) at = *at.next();
			const TripleNode item = at;
			if (item.item()[0] != DiplomacyForm::treaties || item.item()[1] != 0) continue;
			deals_popup.as<Popup>().set_script_text(civ3::script_path().ptr(), ::source_literals::str_confirm_renegotiate_peace.ptr(), -1, 0, 0, 0);
			if (static_cast<uint32_t>(civ3::ui::popup_show(deals_popup.as<civ3::Popup>(), 0, 0)) != 0) return;
			break;
		}
		if (multiplayer()) {
			net::send_end_deals(the_mp_object(), me(), other());
			return;
		}
		TripleNode theirs_item = triple_list::remove(theirs().lists()[me()], theirs_head);
		TripleNode ours_item = triple_list::remove(mine().lists()[other()], ours_head);
		clear_table(By::inline_code, By::inline_code);
		for (int32_t k = theirs_items; k > 0; --k) {
			end_item(theirs_item, me(), other());
			// A person's items stay in its deals, and each pass ends the same
			// one.
			if (person()) continue;
			put_last(their_offers(),
			         new_offer(theirs_item.item()[0], theirs_item.item()[1], theirs_item.item()[2]));
			const TripleList deals = theirs().lists()[me()];
			const TripleNode next(theirs_item.next().get());
			take(deals, theirs_item);
			theirs_item = next;
		}
		for (int32_t k = ours_items; k > 0; --k) {
			end_item(ours_item, other(), me());
			const uint32_t kind = static_cast<uint32_t>(ours_item.item()[0]), id = static_cast<uint32_t>(ours_item.item()[1]), amount = static_cast<uint32_t>(ours_item.item()[2]);
			TripleNode offer = TripleNode(crt::operator_new(sizeof(civ3::storage_t<TripleNode>)).as<TripleNode>());
			if (offer) offer = triple_list::construct_node(offer, static_cast<int32_t>(kind), static_cast<int32_t>(id), static_cast<int32_t>(amount));
			put_last(our_offers(), offer);
			ours_item = players::remove_deal_node(player(civ3::screen_player()), other(), ours_item);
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
		construct_game_popup(deals_popup);
		int32_t row = civ3::checked_div(y - 0x1cc, line_height(), "diplomacy_form_handle_left_click") + self.first_deal();
		TripleNode theirs_head(theirs().lists()[me()].head().get());
		TripleNode ours_head(mine().lists()[other()].head().get());
		while (theirs_head && ours_head) {
			const int32_t theirs_items = theirs_head.item()[1], ours_items = ours_head.item()[1];
			const int32_t deal_rows = theirs_items > ours_items ? theirs_items : ours_items;
			if (row < deal_rows) {
				renegotiate(theirs_head, ours_head);
				break;
			}
			row -= deal_rows;
			for (int32_t k = static_cast<int32_t>(static_cast<uint32_t>(theirs_items) + 1); k > 0; --k)
				theirs_head = players::next_deal_node(theirs(), civ3::screen_player(), theirs_head);
			for (int32_t k = static_cast<int32_t>(static_cast<uint32_t>(ours_items) + 1); k > 0; --k)
				ours_head = players::next_deal_node(player(civ3::screen_player()), other(), ours_head);
		}
		civ3::ui::game_popup_destruct(deals_popup);
	}

	// The rows of all the deals in force.
	int32_t deals_rows() const {
		int32_t total = 0;
		TripleNode theirs_head = players::first_deal_node(theirs(), civ3::screen_player());
		TripleNode ours_head = players::first_deal_node(player(civ3::screen_player()), other());
		while (theirs_head && ours_head) {
			const int32_t theirs_items = theirs_head.item()[1], ours_items = ours_head.item()[1];
			total += theirs_items > ours_items ? theirs_items : ours_items;
			for (int32_t k = static_cast<int32_t>(static_cast<uint32_t>(theirs_items) + 1); k > 0; --k)
				theirs_head = players::next_deal_node(theirs(), civ3::screen_player(), theirs_head);
			for (int32_t k = static_cast<int32_t>(static_cast<uint32_t>(ours_items) + 1); k > 0; --k)
				ours_head = players::next_deal_node(player(civ3::screen_player()), other(), ours_head);
		}
		return total;
	}

	// The boxes.

	// The table cleared.
	void box_clear() const {
		if (self.mode() != 2 || self.trade_state() != DiplomacyForm::new_deal) return;
		if (person()) {
			if (multiplayer()) {
				mp_send_offer(civ3::the_mp_object(), other(), 0, 0, 0, 2, -1);
				return;
			}
			empty(mine().hotseat_offers()[other()]);
			empty(theirs().hotseat_offers()[me()]);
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
		return mine().lists()[other()].head().get() != 0 || theirs().lists()[me()].head().get() != 0;
	}

	// A list scrolled down while rows are left below its room.
	void scroll_list_down(bool ours) const {
		int32_t below = rows(ours);
		const int32_t pixels = room(0x182, 0x193);
		Field<int32_t> first = ours ? self.first_ours() : self.first_theirs();
		const int32_t now = first;
		below -= civ3::checked_div(pixels, line_height(), "diplomacy_form_handle_left_click");
		if (now < below) first = now + 1;
	}

	// The table's rows scrolled down while offers are left below its room.
	void scroll_offers_down(Field<int32_t> first, TripleList offers) const {
		const int32_t now = first;
		const int32_t shown = civ3::checked_div(0x50, line_height(), "diplomacy_form_handle_left_click");
		const int32_t below = static_cast<int32_t>(static_cast<uint32_t>(civ3::triple_list::count(offers))) - shown;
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
		if (diplomacy_form_other_is_person(self) || multiplayer()) return;
		self.leave(1);
		self.open() = 1;
		civ3::ui::advisors_open(the_advisors(), 3);
		diplomacy_form_run(the_diplomacy_form(), 2u, 0u);
		civ3::ui::window_open(the_diplomacy_form().form().window(), 0);
		civ3::ui::window_open(self.as<civ3::Window>(), 0);
	}

	// A person accepts the deal: sent in a network game; in a hotseat game
	// the player's acceptance turned over, and with both players' the deal
	// made.
	void box_accept() const {
		if (!diplomacy_form_other_is_person(self)) return;
		if (!game_is_offline_mp(the_game())) {
			mp_send_accept_deal(civ3::the_mp_object(), other());
			sound(0xb);
			return;
		}
		const auto screen = [&] { return player(civ3::screen_player()); };
		const auto in_game = [&](Player p) { return static_cast<uint8_t>(civ3::players::in_game(p)) != 0; };
		players::toggle_hotseat_accepted(screen(), other());
		if (players::hotseat_accepted(screen(), other()) &&
		    players::hotseat_accepted(theirs(), civ3::screen_player()) && in_game(screen()) && in_game(theirs())) {
			players::toggle_hotseat_accepted(screen(), other());
			players::toggle_hotseat_accepted(theirs(), civ3::screen_player());
			clear(players::hotseat_offers(screen(), other()));
			clear(players::hotseat_offers(theirs(), civ3::screen_player()));
			make_deal(true);
		}
		sound(0xb);
	}

	// A person leaves the screen; false, as nothing is left to paint.
	bool box_leave() const {
		if (!diplomacy_form_other_is_person(self)) return true;
		if (game_is_offline_mp(the_game()))
			close();
		else
			net::send_end_audience(the_mp_object(), other(), 1);
		return false;
	}

	// A click on one of the screen's boxes; false where the screen was left.
	bool click_box() const {
		civ3::storage_t<uint32_t> box_storage{};
		const auto box = civ3::local_view<uint32_t>(box_storage);
		if (region_map_at(self.boxes(), x, y, box.ptr(), gaddr<uint32_t>(nullptr)) == -1) return true;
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
				if (now < below - civ3::checked_div(0x50, line_height(), "diplomacy_form_handle_left_click")) self.first_deal() = now + 1;
			}
			break;
		case DiplomacyForm::advisor_head_box: box_advisors(); break;
		case DiplomacyForm::advisor_words_box:
			// The foreign advisor's word again.
			if (diplomacy_form_other_is_person(self)) break;
			self.advice_stays() = 0;
			civ3::ui::advisor_say(the_advisor_words(), other());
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
		if (!diplomacy_form_other_is_person(self)) return;
		if (game_is_offline_mp(the_game())) return;
		const Sprite radio = radio_button_sprites()[0];
		if (x < 0x31c || x >= static_cast<int32_t>(static_cast<uint32_t>(sprite_width(radio)) + 0x31c)) return;
		if (y >= 0x286 || y < static_cast<int32_t>(0x280 - 3 * static_cast<uint32_t>(sprite_height(radio)))) return;
		const uint32_t from_top = static_cast<uint32_t>(y) + 3 * static_cast<uint32_t>(sprite_height(radio)) - 0x280;
		const int32_t chosen = civ3::checked_div(static_cast<int32_t>(from_top), static_cast<int32_t>(static_cast<uint32_t>(sprite_height(radio)) + 2), "diplomacy_form_handle_left_click");
		self.hovered_expression() = chosen;
		self.expression() = chosen;
		net::send_expression(the_mp_object(), civ3::screen_player(), other(), chosen);
	}
};

} // namespace

void diplomacy_form_handle_left_click(DiplomacyForm self, int32_t x, int32_t y) {
	// The advisor's words stand anew.
	self.advice_shade() = 0;
	self.advice_fades() = 0;
	self.advice_time() = platform::timer::milliseconds();
	const Click click{self, x, y};
	if (!click.run()) return;
	click.click_expression();
	self.form().window().paint();
}

uint32_t diplomacy_form_run(DiplomacyForm self, uint32_t flags, uint32_t a) {
	return static_cast<uint32_t>(self.as<::civ3::Window>().run(flags, 0, a));
}

bool diplomacy_form_other_is_person(DiplomacyForm self) {
	return (the_game().human_players() & (1u << (player(self.other()).id() & 31))) != 0;
}

int32_t sprite_width(Sprite self) { return self.width(); }
int32_t sprite_height(Sprite self) { return self.height(); }

uint8_t game_is_offline_mp(Game self) { return self.is_offline_mp(); }

int32_t main_screen_player(MainScreen self) { return self.screen_player(); }

} // namespace civ3::ui

