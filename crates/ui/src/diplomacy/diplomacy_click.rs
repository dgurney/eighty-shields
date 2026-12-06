//! The diplomacy screen's clicks: what the player says, offers, takes back
//! and scrolls on it, and the small functions that only its handler calls.
//!
//! The rules' calls that take the table's lists (the offers of each side)
//! take them out of the form for the call and put them back after it, as
//! nothing the rules reach reads the form's lists meanwhile.

use civ3_base::FixedString;
use civ3_base::crt::strings::{read_decimal, write_decimal};
use civ3_base::literals::source::str_notenoughgold;
use civ3_base::x86::checked_div;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::region_map_at;
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::game::Game;
use civ3_game::interface::Network;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::{Player, TripleList, TripleNode, TripleNodeRef, triple_list};

use crate::advisors::AdvisorWords;
use crate::advisors_form::AdvisorsForm;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::diplomacy::diplomacy_form::surface_wrap_line;
use crate::diplomacy_form::DiplomacyForm;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::main_screen::MainScreen;
use crate::net::diplomacy_senders::{
	mp_send_accept_deal, mp_send_bounce_trespassers, mp_send_offer,
};
use crate::popup::Popup;
use crate::source_literals::{str_askgold, str_cant_confirm_war, str_confirm_war};
use crate::state::UiCx;

civ3_base::string!(str_confirm_renegotiate_peace = b"CONFIRMRENEGOTIATEPEACE");

/// The other party's words that the player's choices bring (the messages
/// below 0x35, by their sections of Text\diplomacy.txt).
mod reply {
	pub const accepts_tribute: i32 = 0x03;
	pub const calls_bluff: i32 = 0x04;
	pub const warned_off: i32 = 0x09;
	pub const overlooks: i32 = 0x0a;
	pub const would_accept: i32 = 0x0b;
	pub const counters: i32 = 0x0c;
	pub const has_no_counter: i32 = 0x0d;
	pub const offers_loan: i32 = 0x10;
	pub const refuses_loan: i32 = 0x11;
	pub const offers_maps: i32 = 0x12;
	pub const refuses_maps: i32 = 0x13;
	pub const yields_peace: i32 = 0x16;
	pub const defies_threat: i32 = 0x17;
	pub const refuses_passage: i32 = 0x1c;
	pub const refuses_over_third: i32 = 0x2b;
	pub const thanks: i32 = 0x2d;
	pub const shrugs: i32 = 0x2e;
	pub const asks_for_proposal: i32 = 0x2f;
	pub const asks_for_counter: i32 = 0x30;
	pub const takes_refusal: i32 = 0x31;
	pub const understands: i32 = 0x32;
	pub const will_retreat: i32 = 0x33;
	pub const will_go_home: i32 = 0x34;
}

/// What the player can say (the messages from 0x35).
mod choice {
	pub const accept: i32 = 0x35;
	pub const refuse: i32 = 0x36;
	pub const counter: i32 = 0x37;
	pub const threaten: i32 = 0x38;
	pub const ask_for_counter: i32 = 0x39;
	pub const offer: i32 = 0x3a;
	pub const ask_about_deal: i32 = 0x3b;
	pub const give: i32 = 0x3c;
	pub const ask_for_exchange: i32 = 0x3d;
	pub const never_mind: i32 = 0x3e;
	pub const propose: i32 = 0x3f;
	pub const understand: i32 = 0x40;
	pub const ask_for_loan: i32 = 0x41;
	pub const ask_for_maps: i32 = 0x42;
	pub const demand_peace: i32 = 0x43;
	pub const ask_for_peace: i32 = 0x44;
	pub const ask_for_passage: i32 = 0x45;
	pub const warn_off: i32 = 0x46;
	pub const threaten_trespassers: i32 = 0x47;
	pub const pay_tribute: i32 = 0x48;
	pub const refuse_tribute: i32 = 0x49;
	pub const promise_retreat: i32 = 0x4a;
	pub const promise_to_go_home: i32 = 0x4b;
	pub const declare_war: i32 = 0x4c;
	pub const leave: i32 = 0x4d;
}

/// What the click's handler names the original's idiv after.
const function: &str = "DiplomacyForm::left_click";

/// How a list of offers is emptied: by its own method, or as the original
/// does it inline.
#[derive(Clone, Copy)]
enum By {
	Method,
	InlineCode,
}

/// The answer to the question before a war: that it cannot be, refused, or
/// confirmed.
#[derive(Clone, Copy, PartialEq, Eq)]
enum War {
	Forbidden,
	Refused,
	Confirmed,
}

/// Which side's offers on the table.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Side {
	Theirs,
	Ours,
}

/// A click on the screen.
struct Click {
	id: WindowId,
	x: i32,
	y: i32,
}

impl Click {
	fn form<'a>(&self, cx: &'a UiCx<'_>) -> &'a DiplomacyForm {
		cx.ui.windows.part::<DiplomacyForm>(self.id)
	}
	fn form_mut<'a>(&self, cx: &'a mut UiCx<'_>) -> &'a mut DiplomacyForm {
		cx.ui.windows.part_mut::<DiplomacyForm>(self.id)
	}

	// The two parties.
	fn me(&self, cx: &UiCx<'_>) -> i32 {
		cx.ui
			.windows
			.part::<MainScreen>(cx.ui.main_screen.id)
			.screen_player
	}
	fn other(&self, cx: &UiCx<'_>) -> i32 {
		self.form(cx).other
	}
	fn person(&self, cx: &UiCx<'_>) -> bool {
		let id = cx.gs.players[self.other(cx) as u32 as usize].id;
		cx.gs.game.human_players & 1u32.wrapping_shl((id & 31) as u32) != 0
	}
	fn multiplayer(&self, cx: &UiCx<'_>) -> bool {
		is_multiplayer(cx.gs)
	}
	/// The main screen's player (its shown_player).
	fn screen_player(&self, cx: &UiCx<'_>) -> i32 {
		cx.ui
			.windows
			.part::<MainScreen>(cx.ui.main_screen.id)
			.shown_player()
	}

	fn surface(&self) -> SurfaceAt {
		SurfaceAt::Form(self.id)
	}
	fn line_height(&self, cx: &mut UiCx<'_>) -> i32 {
		Surface::line_height(cx, self.surface()) as i32
	}
	fn sound(&self, cx: &mut UiCx<'_>, effect: u32) {
		play_sound_effect(&mut cx.rules(), effect);
	}

	// The screen's parts.
	fn assemble(&self, cx: &mut UiCx<'_>) {
		DiplomacyForm::assemble_tradable_items(cx, self.id);
	}
	fn reset_choices(&self, cx: &mut UiCx<'_>) {
		DiplomacyForm::reset_our_message_choices(cx, self.id);
	}
	fn close(&self, cx: &mut UiCx<'_>) {
		DiplomacyForm::close_form(cx, self.id);
	}
	/// The leader's art, a step toward its pleased or its angry end
	/// [guess].
	fn brighten(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).leader.mood_up();
	}
	fn darken(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).leader.mood_down();
	}
	/// The deal on the table made, `counted` among the two's trades.
	fn make_deal(&self, cx: &mut UiCx<'_>, counted: bool) {
		DiplomacyForm::accept_deal(cx, self.id, counted);
	}
	/// The table put to the other: as a demand (0), a trade (1) or a gift
	/// (2).
	fn offer_deal(&self, cx: &mut UiCx<'_>, how: i32) {
		DiplomacyForm::propose_deal(cx, self.id, how);
	}
	fn ask_peace(&self, cx: &mut UiCx<'_>) {
		DiplomacyForm::ask_peace(cx, self.id);
	}

	/// A network game's draws of the AI's answers are marked [guess].
	fn noise(&self, cx: &mut UiCx<'_>, on: u8) {
		if self.multiplayer(cx) {
			cx.gs.mp_object.online_rand_noise = on;
		}
	}

	fn set_their_message(&self, cx: &mut UiCx<'_>, message: i32, arg: i32, lines: i32) {
		let f = self.form_mut(cx);
		f.their_message = message;
		f.their_message_arg = arg;
		f.their_message_lines = lines;
	}

	/// The other's words, one more of them.
	fn say(&self, cx: &mut UiCx<'_>, message: i32, arg: i32) {
		self.form_mut(cx).messages_said += 1;
		let lines = DiplomacyForm::set_their_message(cx, self.id, message, arg, 0x1a8);
		self.set_their_message(cx, message, arg, lines);
	}

	/// The same for words the screen prints itself and counts the lines of.
	fn say_counted(&self, cx: &mut UiCx<'_>, message: i32) {
		self.form_mut(cx).messages_said += 1;
		let font = font_get(cx, 0xe, 0);
		{
			let es = &*cx.es;
			cx.ui
				.windows
				.part_mut::<Form>(self.id)
				.surface
				.set_font(es, font, None, None, None);
		}
		DiplomacyForm::print_any_message(cx, self.id, message, 0);
		let text = cx.es.temp_str.view().to_vec();
		let mut lines = 0;
		let mut at = Some(0);
		while let Some(offset) = at {
			lines += 1;
			at = surface_wrap_line(cx, self.surface(), Some(&text[offset..]), 0x1a8)
				.map(|n| offset + n);
		}
		self.set_their_message(cx, message, 0, lines);
	}

	/// The table changed by the player: no longer the other's deal, and the
	/// choices anew.
	fn table_changed(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).their_proposal = 0;
		self.reset_choices(cx);
	}

	/// A side's offers to the other.
	fn offers<'a>(&self, cx: &'a mut UiCx<'_>, side: Side) -> &'a mut TripleList {
		let other = self.other(cx) as u32 as usize;
		let f = self.form_mut(cx);
		match side {
			Side::Theirs => &mut f.their_offers[other],
			Side::Ours => &mut f.our_offers[other],
		}
	}

	/// A list of offers emptied by its own method, or as the original does
	/// it inline: each node deleted through its vtable.
	fn empty(list: &mut TripleList, by: By) {
		match by {
			By::Method => list.clear(),
			By::InlineCode => {
				let mut at = list.head;
				while let Some(node) = at {
					at = list.nodes[node].next;
					TripleNode::delete_with(&mut list.nodes, node, 1);
				}
				list.head = None;
				list.tail = None;
				list.count = 0;
			}
		}
	}

	/// The table cleared: both sides' offers, the meeting ended [guess] and
	/// the table's rows scrolled back.
	fn clear_table(&self, cx: &mut UiCx<'_>, theirs_by: By, ours_by: By) {
		self.form_mut(cx).their_proposal = 0;
		Click::empty(self.offers(cx, Side::Theirs), theirs_by);
		Click::empty(self.offers(cx, Side::Ours), ours_by);
		if self.form(cx).meeting != 0 {
			DiplomacyForm::end_meeting(cx, self.id);
		}
		let f = self.form_mut(cx);
		f.first_their_offer = 0;
		f.first_our_offer = 0;
	}

	/// An offer taken off its list and deleted.
	fn take(list: &mut TripleList, node: TripleNodeRef) {
		triple_list::unlink(list, node);
		TripleNode::delete_with(&mut list.nodes, node, 1);
		list.count -= 1;
	}
	/// Every offer of a kind and item taken off a list.
	fn take_all(list: &mut TripleList, kind: i32, id: i32) {
		let mut at = list.head;
		while let Some(node) = at {
			at = list.nodes[node].next;
			let item = list.nodes[node].item;
			if item[0] == kind && item[1] == id {
				Click::take(list, node);
			}
		}
	}
	/// The offer of a row of a list: the row's node, or the last where the
	/// list ends before it.
	fn offer_at(list: &TripleList, mut row: i32) -> Option<TripleNodeRef> {
		let mut at = list.head;
		while row > 0 {
			if let Some(node) = at {
				at = list.nodes[node].next;
			}
			row -= 1;
		}
		at
	}

	/// One of the other's counts about the player raised, through the
	/// network in a network game.
	fn raise_relation(&self, cx: &mut UiCx<'_>, which: u32) {
		let (me, other) = (self.me(cx), self.other(cx));
		if self.multiplayer(cx) {
			let count =
				cx.gs.players[other as u32 as usize].relations[me as u32 as usize][which as usize];
			cx.ui
				.send_relation(cx.gs, cx.es, other, me, which as i32, count + 1);
		} else {
			cx.gs.players[other as u32 as usize].relations[me as u32 as usize][which as usize] += 1;
		}
	}

	/// The other declares war on the player, and the screen closes.
	fn war_by_them(&self, cx: &mut UiCx<'_>) {
		let (me, other) = (self.me(cx), self.other(cx));
		if self.multiplayer(cx) {
			cx.ui.send_war(cx.gs, cx.es, other, me);
		} else {
			Player::declare_war(&mut cx.rules(), other, me, 0);
		}
		self.close(cx);
		self.noise(cx, 0);
	}

	/// A player's units sent out of another's territory; whether by this
	/// machine rather than through the network.
	fn bounce(&self, cx: &mut UiCx<'_>, whose: i32, from: i32) -> bool {
		if self.multiplayer(cx) {
			mp_send_bounce_trespassers(cx, whose, from);
			return false;
		}
		Player::bounce_trespassers(&mut cx.rules(), whose, from);
		true
	}

	/// Whether a treaty with the other forbids a war [guess], asked of the
	/// player's treaties or by their method, as each place of the original
	/// does.
	fn bound_by_treaty(&self, cx: &UiCx<'_>) -> bool {
		cx.gs.players[self.me(cx) as u32 as usize].treaties[self.other(cx) as u32 as usize] & 4 != 0
	}
	fn has_treaty(&self, cx: &UiCx<'_>) -> bool {
		cx.gs.players[self.me(cx) as u32 as usize].has_treaty(self.other(cx), 4) != 0
	}

	/// The question before a war on a popup: where a treaty forbids it,
	/// that it cannot be; else whether to go to war.
	fn ask_war(&self, cx: &mut UiCx<'_>, on: WindowId, forbidden: bool) -> War {
		let key = if forbidden {
			str_cant_confirm_war.get()
		} else {
			str_confirm_war.get()
		};
		let script = cx.ui.script_path.view().to_vec();
		Popup::form_set_text(cx, on, &script, key, -1, None, 0, None);
		let answer = Popup::show(cx, on, 0, None) as u32;
		if forbidden {
			return War::Forbidden;
		}
		if answer == 1 {
			War::Refused
		} else {
			War::Confirmed
		}
	}

	/// A popup of the frame: made, constructed, used, and ended.
	fn with_popup<T>(cx: &mut UiCx<'_>, f: impl FnOnce(&mut UiCx<'_>, WindowId) -> T) -> T {
		crate::main::main_screen::frame_popup(cx, f)
	}

	/// Leaving a meeting [guess] is war: asked first on a popup of the
	/// frame, then the screen closes. Where the original calls the popup's
	/// constructor the treaties are asked by their method, where it inlines
	/// it by the inlined test.
	fn leave_meeting(&self, cx: &mut UiCx<'_>, popup_by: By) {
		let answer = Click::with_popup(cx, |cx, popup| {
			let forbidden = match popup_by {
				By::Method => self.bound_by_treaty(cx),
				By::InlineCode => self.has_treaty(cx),
			};
			self.ask_war(cx, popup, forbidden)
		});
		if answer == War::Confirmed {
			self.close(cx);
		}
	}

	// What the player says.

	fn say_accept(&self, cx: &mut UiCx<'_>) {
		let f = self.form_mut(cx);
		f.mode = 1;
		f.outcome = 0;
		self.say(cx, reply::thanks, 0);
		self.make_deal(cx, true);
	}

	fn say_refuse(&self, cx: &mut UiCx<'_>) {
		if self.form(cx).mode == 2 {
			self.say(cx, reply::asks_for_counter, 0);
			self.table_changed(cx);
		} else if self.form(cx).meeting != 0 {
			self.leave_meeting(cx, By::Method);
		} else {
			let f = self.form_mut(cx);
			f.mode = 1;
			f.outcome = 0;
			self.say(cx, reply::takes_refusal, 0);
			self.clear_table(cx, By::Method, By::Method);
			self.assemble(cx);
			self.reset_choices(cx);
			self.darken(cx);
		}
	}

	fn say_counter(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).mode = 2;
		self.say(cx, reply::asks_for_counter, 0);
		self.table_changed(cx);
	}

	fn say_threaten(&self, cx: &mut UiCx<'_>) {
		self.raise_relation(cx, 6);
		self.offer_deal(cx, 0);
	}

	/// The table's two lists taken out of the form for a rule's call, and
	/// put back after it.
	fn with_offers<T>(
		&self,
		cx: &mut UiCx<'_>,
		f: impl FnOnce(&mut UiCx<'_>, &mut TripleList, &mut TripleList) -> T,
	) -> T {
		let mut theirs = std::mem::take(self.offers(cx, Side::Theirs));
		let mut ours = std::mem::take(self.offers(cx, Side::Ours));
		let result = f(cx, &mut theirs, &mut ours);
		*self.offers(cx, Side::Ours) = ours;
		*self.offers(cx, Side::Theirs) = theirs;
		result
	}

	/// What makes up the deal for `asked`, added to the list `first` of the
	/// two (`ours_first`: our offers first, else theirs).
	fn counter_offer(
		&self,
		cx: &mut UiCx<'_>,
		asked: i32,
		ours_first: bool,
		asker: i32,
		demanding: bool,
	) -> bool {
		self.with_offers(cx, |cx, theirs, ours| {
			let (first, second) = if ours_first {
				(ours, theirs)
			} else {
				(theirs, ours)
			};
			Player::make_up_deal(
				&mut cx.rules(),
				asked,
				first,
				second,
				asker,
				0,
				1,
				demanding,
			)
		})
	}
	fn countered(&self, cx: &mut UiCx<'_>) {
		self.say(cx, reply::counters, 0);
		self.form_mut(cx).their_proposal = 1;
		self.assemble(cx);
		self.reset_choices(cx);
		self.brighten(cx);
	}
	fn not_countered(&self, cx: &mut UiCx<'_>) {
		self.say(cx, reply::has_no_counter, 0);
		self.darken(cx);
	}

	fn say_ask_for_counter(&self, cx: &mut UiCx<'_>) {
		let (me, other) = (self.me(cx), self.other(cx));
		if self.counter_offer(cx, other, true, me, true) && self.offers(cx, Side::Ours).count != 0 {
			self.countered(cx);
		} else {
			self.not_countered(cx);
		}
	}

	fn say_ask_about_deal(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		let answer = self.with_offers(cx, |cx, theirs, ours| {
			let (mut shortfall, mut lasting, mut third) = (0, 0, 0);
			Player::consider_trade(
				&mut cx.rules(),
				other,
				ours,
				theirs,
				me,
				0,
				1,
				false,
				false,
				&mut shortfall,
				&mut lasting,
				&mut third,
			)
		});
		if answer == 0x24 {
			self.say(cx, reply::would_accept, 0);
			self.brighten(cx);
		} else if self.peace_alone(cx) {
			// At war, with peace alone on the table.
			self.ask_peace(cx);
		} else if self.counter_offer(cx, other, true, me, true) {
			self.countered(cx);
		} else {
			self.not_countered(cx);
		}
		self.noise(cx, 0);
	}

	/// Whether the two are at war, with peace alone on the table.
	fn peace_alone(&self, cx: &UiCx<'_>) -> bool {
		let (me, other) = (self.me(cx) as u32 as usize, self.other(cx) as u32 as usize);
		let f = self.form(cx);
		cx.gs.players[me].at_war[other] != 0
			&& f.items[DiplomacyForm::treaties as usize]
				.as_ref()
				.is_some_and(|items| items[0].offered != 0)
			&& f.their_offers[other].count == 1
			&& f.our_offers[other].count == 1
	}

	fn say_ask_for_exchange(&self, cx: &mut UiCx<'_>) {
		self.sound(cx, 0x15);
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		if self.counter_offer(cx, me, false, other, false)
			&& self.offers(cx, Side::Theirs).count != 0
		{
			self.countered(cx);
		} else {
			self.not_countered(cx);
		}
		self.noise(cx, 0);
	}

	fn say_never_mind(&self, cx: &mut UiCx<'_>) {
		if self.form(cx).meeting != 0 {
			self.leave_meeting(cx, By::Method);
			return;
		}
		self.form_mut(cx).mode = 1;
		self.say(cx, reply::shrugs, 0);
		self.clear_table(cx, By::Method, By::Method);
		self.assemble(cx);
		self.reset_choices(cx);
	}

	fn say_propose(&self, cx: &mut UiCx<'_>) {
		self.sound(cx, 0x15);
		self.form_mut(cx).mode = 2;
		self.say(cx, reply::asks_for_proposal, 0);
		self.reset_choices(cx);
		self.brighten(cx);
	}

	fn say_understand(&self, cx: &mut UiCx<'_>) {
		if self.form(cx).meeting != 0 {
			self.leave_meeting(cx, By::Method);
			return;
		}
		self.form_mut(cx).mode = 1;
		self.say(cx, reply::understands, 0);
		self.clear_table(cx, By::Method, By::Method);
		self.assemble(cx);
		self.reset_choices(cx);
		self.brighten(cx);
	}

	/// The other's proposal on the table, for the player to accept.
	fn proposed(&self, cx: &mut UiCx<'_>, message: i32) {
		self.say(cx, message, 0);
		self.assemble(cx);
		self.reset_choices(cx);
		self.brighten(cx);
	}
	/// Its refusal of what the player asked, which cannot be asked again.
	fn refused(&self, cx: &mut UiCx<'_>, choice: i32, message: i32) {
		self.form_mut(cx).can_say[(choice - choice::ask_for_loan) as usize] = 0;
		self.say(cx, message, 0);
		self.reset_choices(cx);
		self.darken(cx);
	}

	fn say_ask_for_loan(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		self.sound(cx, 0x15);
		let (me, other) = (self.me(cx), self.other(cx));
		let lends = self.with_offers(cx, |cx, theirs, ours| {
			Player::propose_loan(cx.gs, other, ours, theirs, me, false, true)
		});
		if lends {
			let f = self.form_mut(cx);
			f.mode = 3;
			f.their_proposal = 1;
			f.outcome = 2;
			self.proposed(cx, reply::offers_loan);
		} else {
			self.refused(cx, choice::ask_for_loan, reply::refuses_loan);
		}
		self.noise(cx, 0);
	}

	fn say_ask_for_maps(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		self.sound(cx, 0x15);
		let (me, other) = (self.me(cx), self.other(cx));
		let trades = self.with_offers(cx, |cx, theirs, ours| {
			Player::propose_map_0(cx.gs, other, ours, theirs, me, false, true)
		});
		self.form_mut(cx).can_say[(choice::ask_for_maps - choice::ask_for_loan) as usize] = 0;
		if trades {
			let f = self.form_mut(cx);
			f.mode = 3;
			f.their_proposal = 1;
			self.proposed(cx, reply::offers_maps);
		} else {
			self.say(cx, reply::refuses_maps, 0);
			self.reset_choices(cx);
			self.darken(cx);
		}
		self.noise(cx, 0);
	}

	fn say_demand_peace(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		let yields = Player::crowded_by(cx.gs, other, me)
			&& self.with_offers(cx, |cx, theirs, ours| {
				Player::ai_offer_peace(cx.gs, me, theirs, ours, other, false)
			});
		if yields {
			let f = self.form_mut(cx);
			f.mode = 3;
			f.their_proposal = 1;
			f.outcome = 2;
			self.proposed(cx, reply::yields_peace);
		} else {
			self.refused(cx, choice::demand_peace, reply::defies_threat);
		}
		self.noise(cx, 0);
	}

	fn say_ask_for_passage(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		let grants = self.with_offers(cx, |cx, theirs, ours| {
			Player::propose_passage(cx.gs, other, ours, theirs, me, false, true)
		});
		if grants {
			let f = self.form_mut(cx);
			f.mode = 1;
			f.outcome = 0;
			self.say(cx, reply::thanks, 0);
			self.make_deal(cx, true);
		} else {
			self.form_mut(cx).can_say[(choice::ask_for_passage - choice::ask_for_loan) as usize] =
				0;
			// A third party whose regard of the other stands in the way.
			let third = Player::third_of_relation_3(cx.gs, me, other);
			if third != -1 {
				self.say(cx, reply::refuses_over_third, third);
			} else {
				self.say(cx, reply::refuses_passage, 0);
			}
			self.reset_choices(cx);
			self.darken(cx);
		}
		self.noise(cx, 0);
	}

	fn say_warn_off(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).can_say[(choice::warn_off - choice::ask_for_loan) as usize] = 0;
		self.say(cx, reply::will_retreat, 0);
		self.reset_choices(cx);
		self.brighten(cx);
	}

	fn say_threaten_trespassers(&self, cx: &mut UiCx<'_>) {
		self.raise_relation(cx, Player::threats);
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		let provoked = Player::roll_to_declare_war(cx.gs, other, me) != 0;
		let theirs = &cx.gs.players[other as u32 as usize];
		if (provoked || theirs.contact[me as u32 as usize] & 0x20 != 0)
			&& theirs.treaties[me as u32 as usize] & 4 == 0
		{
			self.war_by_them(cx);
			return;
		}
		self.bounce(cx, other, me);
		self.form_mut(cx).can_say[(choice::threaten_trespassers - choice::ask_for_loan) as usize] =
			0;
		self.say(cx, reply::will_go_home, 0);
		self.reset_choices(cx);
		self.brighten(cx);
		self.noise(cx, 0);
	}

	fn say_pay_tribute(&self, cx: &mut UiCx<'_>) {
		self.raise_relation(cx, 7);
		let f = self.form_mut(cx);
		f.mode = 1;
		f.outcome = 0;
		self.say(cx, reply::accepts_tribute, 0);
		self.make_deal(cx, false);
	}

	fn say_refuse_tribute(&self, cx: &mut UiCx<'_>) {
		self.raise_relation(cx, 8);
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		if Player::roll_to_declare_war(cx.gs, other, me) != 0
			&& cx.gs.players[other as u32 as usize].treaties[me as u32 as usize] & 4 == 0
		{
			self.war_by_them(cx);
			return;
		}
		let f = self.form_mut(cx);
		f.mode = 1;
		f.outcome = 0;
		self.say(cx, reply::calls_bluff, 0);
		self.clear_table(cx, By::InlineCode, By::Method);
		self.assemble(cx);
		self.reset_choices(cx);
		self.brighten(cx);
		self.noise(cx, 0);
	}

	fn say_promise_retreat(&self, cx: &mut UiCx<'_>) {
		let f = self.form_mut(cx);
		f.mode = 1;
		f.outcome = 0;
		self.say(cx, reply::warned_off, 0);
		self.reset_choices(cx);
		self.darken(cx);
	}

	fn say_promise_to_go_home(&self, cx: &mut UiCx<'_>) {
		// Only this machine's doing clears the other's count [guess] of it.
		let (me, other) = (self.me(cx), self.other(cx));
		if self.bounce(cx, me, other) {
			cx.gs.players[other as u32 as usize].unknown_db0[me as u32 as usize] = 0;
		}
		let f = self.form_mut(cx);
		f.mode = 1;
		f.outcome = 0;
		self.say(cx, reply::overlooks, 0);
		self.assemble(cx);
		self.reset_choices(cx);
		self.brighten(cx);
	}

	fn say_declare_war(&self, cx: &mut UiCx<'_>) {
		let answer = Click::with_popup(cx, |cx, popup| {
			let forbidden = self.has_treaty(cx);
			self.ask_war(cx, popup, forbidden)
		});
		let (me, other) = (self.me(cx), self.other(cx));
		if answer != War::Confirmed
			|| cx.gs.players[other as u32 as usize].treaties[me as u32 as usize] & 4 != 0
		{
			return;
		}
		if self.multiplayer(cx) {
			cx.ui.send_war(cx.gs, cx.es, me, other);
		} else {
			let reason = i32::from(self.form(cx).outcome == 1);
			Player::declare_war(&mut cx.rules(), me, other, reason);
		}
		self.close(cx);
	}

	fn say_leave(&self, cx: &mut UiCx<'_>) {
		let f = self.form(cx);
		if f.meeting == 0 && f.outcome != 5 {
			self.close(cx);
		} else {
			self.leave_meeting(cx, By::InlineCode);
		}
	}

	/// Where the choices' rows start: lower while the table is shown.
	fn choices_top(&self, cx: &UiCx<'_>) -> i32 {
		let mode = self.form(cx).mode;
		if mode == 2 || mode == 3 { 0x8a } else { 0 }
	}

	/// Whether the click is among the player's choices, the nine rows under
	/// the other's words.
	fn in_choices(&self, cx: &mut UiCx<'_>) -> bool {
		if self.x < 0x130 || self.x > 0x2d8 {
			return false;
		}
		let top = self.choices_top(cx) as u32;
		let line = self.line_height(cx) as u32;
		let first = top.wrapping_add(line.wrapping_mul(3)).wrapping_add(0x15e);
		if self.y < first as i32 {
			return false;
		}
		let rows = line.wrapping_mul(3);
		let height = rows.wrapping_add(line);
		self.y <= top.wrapping_add(height.wrapping_mul(3)).wrapping_add(0x15e) as i32
	}

	/// A click among the choices: what the row's choice does.
	fn click_choice(&self, cx: &mut UiCx<'_>) {
		let f = self.form(cx);
		if f.mode == 2 && f.trade_state != DiplomacyForm::new_deal {
			return;
		}
		let choices: Vec<[i32; 3]> = {
			let list = &f.our_choices;
			let mut items = Vec::new();
			let mut at = list.head;
			while let Some(node) = at {
				items.push(list.nodes[node].item);
				at = list.nodes[node].next;
			}
			items
		};
		let lines: i32 = choices
			.iter()
			.map(|item| item[2])
			.fold(0, |a, b| a.wrapping_add(b));
		let line = self.line_height(cx) as u32;
		let above = line
			.wrapping_mul(3)
			.wrapping_add(self.choices_top(cx) as u32)
			.wrapping_add(0x15e);
		let row = checked_div(
			(self.y as u32).wrapping_sub(above) as i32,
			line as i32,
			function,
		);
		// The choices end at the ninth row.
		let three = line.wrapping_mul(3);
		let two = three.wrapping_sub(line);
		let room = two.wrapping_add(line).wrapping_mul(3);
		let mut end = checked_div(room as i32, line as i32, function) - lines;
		for item in choices {
			let start = end;
			end += item[2];
			if row < start || row >= end {
				continue;
			}
			self.sound(cx, 0x1b);
			self.say_choice(cx, item[0]);
			return;
		}
	}

	fn say_choice(&self, cx: &mut UiCx<'_>, choice: i32) {
		match choice {
			choice::accept => self.say_accept(cx),
			choice::refuse => self.say_refuse(cx),
			choice::counter => self.say_counter(cx),
			choice::threaten => self.say_threaten(cx),
			choice::ask_for_counter => self.say_ask_for_counter(cx),
			choice::offer => {
				self.sound(cx, 0x15);
				self.offer_deal(cx, 1);
			}
			choice::ask_about_deal => self.say_ask_about_deal(cx),
			choice::give => self.offer_deal(cx, 2),
			choice::ask_for_exchange => self.say_ask_for_exchange(cx),
			choice::never_mind => self.say_never_mind(cx),
			choice::propose => self.say_propose(cx),
			choice::understand => self.say_understand(cx),
			choice::ask_for_loan => self.say_ask_for_loan(cx),
			choice::ask_for_maps => self.say_ask_for_maps(cx),
			choice::demand_peace => self.say_demand_peace(cx),
			choice::ask_for_peace => self.ask_peace(cx),
			choice::ask_for_passage => self.say_ask_for_passage(cx),
			choice::warn_off => self.say_warn_off(cx),
			choice::threaten_trespassers => self.say_threaten_trespassers(cx),
			choice::pay_tribute => self.say_pay_tribute(cx),
			choice::refuse_tribute => self.say_refuse_tribute(cx),
			choice::promise_retreat => self.say_promise_retreat(cx),
			choice::promise_to_go_home => self.say_promise_to_go_home(cx),
			choice::declare_war => self.say_declare_war(cx),
			choice::leave => self.say_leave(cx),
			_ => {}
		}
	}

	// The lists of what can be traded.

	fn is_open(&self, cx: &UiCx<'_>, ours: bool, k: usize) -> bool {
		let f = self.form(cx);
		(if ours { f.our_open[k] } else { f.their_open[k] }) != 0
	}
	fn count(&self, cx: &UiCx<'_>, ours: bool, k: usize) -> i32 {
		let f = self.form(cx);
		if ours {
			f.our_counts[k]
		} else {
			f.their_counts[k]
		}
	}
	fn count_mut<'a>(&self, cx: &'a mut UiCx<'_>, ours: bool, k: usize) -> &'a mut i32 {
		let f = self.form_mut(cx);
		if ours {
			&mut f.our_counts[k]
		} else {
			&mut f.their_counts[k]
		}
	}
	/// A side's list's rows: its open categories, and the items of those
	/// expanded.
	fn rows(&self, cx: &UiCx<'_>, ours: bool) -> i32 {
		let mut n = 0;
		for k in 0..DiplomacyForm::category_count as usize {
			if !self.is_open(cx, ours, k) {
				continue;
			}
			n += 1;
			if self.form(cx).expanded[k] != 0 {
				n += self.count(cx, ours, k);
			}
		}
		n
	}
	/// The lists' room in pixels, less where a network game with a person
	/// shows the expressions' buttons.
	fn room(&self, cx: &UiCx<'_>, whole: i32, with_expressions: i32) -> i32 {
		if self.multiplayer(cx) && self.person(cx) {
			let radio = cx.es.sprites[radio_button_sprite(cx)].height as u32;
			return (with_expressions as u32).wrapping_sub(radio.wrapping_mul(4)) as i32;
		}
		whole
	}

	/// A click on a side's list, while a deal is being made: on a category,
	/// or on one of an expanded category's items.
	fn click_list(&self, cx: &mut UiCx<'_>, ours: bool) {
		let f = self.form(cx);
		if f.mode != 2 || f.trade_state != DiplomacyForm::new_deal {
			return;
		}
		// A person's own list is theirs to offer from.
		if self.person(cx) && !ours {
			return;
		}
		let first = if ours { f.first_ours } else { f.first_theirs };
		let line = self.line_height(cx);
		let mut row = checked_div(self.y - 0xe4, line, function) + first;
		for k in 0..DiplomacyForm::category_count as usize {
			if !self.is_open(cx, ours, k) {
				continue;
			}
			if row == 0 {
				return self.click_category(cx, ours, k);
			}
			if self.form(cx).expanded[k] == 0 {
				row -= 1;
				continue;
			}
			let items = self.count(cx, ours, k);
			if row <= items {
				return self.click_item(cx, ours, k, row);
			}
			row -= items + 1;
		}
	}

	/// A category with items expanded, or shut and both lists scrolled back
	/// to their rows.
	fn click_category(&self, cx: &mut UiCx<'_>, ours: bool, k: usize) {
		if self.count(cx, ours, k) <= 0 {
			return;
		}
		if self.form(cx).expanded[k] == 0 {
			self.form_mut(cx).expanded[k] = 1;
			return;
		}
		self.form_mut(cx).expanded[k] = 0;
		let n = self.rows(cx, true);
		if self.form(cx).first_ours > n {
			self.form_mut(cx).first_ours = n - 1;
		}
		let n = self.rows(cx, false);
		if self.form(cx).first_theirs > n {
			self.form_mut(cx).first_theirs = n - 1;
		}
	}

	/// The amount of gold for an offer of `side`'s, asked on a popup: none
	/// where the player cancels, enters none, or enters a sum beyond the
	/// side's treasury (and is told so); gold per turn is at most the side's
	/// income.
	fn ask_gold(&self, cx: &mut UiCx<'_>, side: i32, item: i32) -> Option<i32> {
		const per_turn: i32 = 0;
		const sum: i32 = 1;
		let mut digits = FixedString::<16>::new();
		Click::with_popup(cx, |cx, popup| {
			cx.es.temp_str.chars[0] = 0;
			write_decimal(&mut digits.chars, 0);
			cx.es.temp_str.append(digits.view());
			let script = cx.ui.script_path.view().to_vec();
			let text = cx.es.temp_str.view().to_vec();
			dispatch::set_script_text(
				cx,
				popup,
				&script,
				str_askgold.get(),
				6,
				Some(&text),
				0x44,
				None,
			);
			Popup::prepare(cx, popup);
			// In the middle of the 1024 by 768 screen.
			let (width, height) = {
				let p = cx.ui.windows.part::<Popup>(popup);
				(p.width, p.height)
			};
			let top = (0x300u32.wrapping_sub(height as u32) as i32) / 2;
			let left = (0x400u32.wrapping_sub(width as u32) as i32) / 2;
			Popup::set_position(cx, popup, left, top);
			let mut amount = None;
			let entered = |cx: &UiCx<'_>| read_decimal(cx.es.entered_text[0].view());
			if Popup::show(cx, popup, 0, None) as u32 == 0 && entered(cx) >= 1 {
				amount = Some(entered(cx));
				let s = side as u32 as usize;
				if item == sum {
					let treasury = (cx.gs.players[s].gold_rest as u32)
						.wrapping_add(cx.gs.players[s].gold_key as u32)
						as i32;
					if amount.is_some_and(|a| a > treasury) {
						let flags = if self.multiplayer(cx) { 0x4000 } else { 0 };
						dispatch::set_script_text(
							cx,
							popup,
							&script,
							str_notenoughgold.get(),
							-1,
							None,
							flags,
							None,
						);
						Popup::show(cx, popup, 0, None);
						amount = None;
					}
				} else if item == per_turn {
					let income = Player::total_income(cx.gs, side);
					if amount.is_some_and(|a| a > income) {
						amount = Some(Player::total_income(cx.gs, side));
					}
				}
			}
			amount
		})
	}

	/// An item of a list offered: the row's, of those the side has and has
	/// not offered.
	fn click_item(&self, cx: &mut UiCx<'_>, ours: bool, k: usize, row: i32) {
		let listed = |cx: &UiCx<'_>, j: usize| {
			let items = self.form(cx).items[k]
				.as_ref()
				.expect("the category's items");
			let item = &items[j];
			if ours {
				item.ours != 0 && item.offered & DiplomacyForm::by_us == 0
			} else {
				item.theirs != 0 && item.offered & DiplomacyForm::by_them == 0
			}
		};
		// An item past the category's, which the original reads past its
		// array where the counts and the items disagree, is none.
		let len = self.form(cx).items[k].as_ref().map_or(0, Vec::len);
		let mut j = 0usize;
		let mut shown = 0;
		loop {
			if j >= len {
				return;
			}
			if listed(cx, j) {
				if shown == row - 1 {
					break;
				}
				shown += 1;
			}
			j += 1;
		}
		let item = &self.form(cx).items[k]
			.as_ref()
			.expect("the category's items")[j];
		if (if ours {
			item.ours_tradable
		} else {
			item.theirs_tradable
		}) == 0
		{
			// Why a resource cannot be traded.
			if k == DiplomacyForm::strategic_resources as usize
				|| k == DiplomacyForm::luxuries as usize
			{
				DiplomacyForm::advise_trade(cx, self.id);
			}
			return;
		}
		let id = j as i32;
		if k == DiplomacyForm::treaties as usize
			|| k == DiplomacyForm::alliances as usize
			|| k == DiplomacyForm::embargoes as usize
		{
			self.offer_both(cx, k, id);
		} else if ours {
			self.offer_ours(cx, k, id);
		} else {
			self.offer_theirs(cx, k, id);
		}
	}

	fn item_mut<'a>(
		&self,
		cx: &'a mut UiCx<'_>,
		k: usize,
		id: i32,
	) -> &'a mut crate::diplomacy_form::TradableItem {
		&mut self.form_mut(cx).items[k]
			.as_mut()
			.expect("the category's items")[id as u32 as usize]
	}

	/// A treaty, an alliance or an embargo, which both sides offer.
	fn offer_both(&self, cx: &mut UiCx<'_>, k: usize, id: i32) {
		let (me, other) = (self.me(cx), self.other(cx));
		if self.person(cx) {
			if self.multiplayer(cx) {
				mp_send_offer(cx, other, k as i32, id, 0, 0, -1);
				return self.table_changed(cx);
			}
			Player::hotseat_offer_first(&mut cx.rules(), me, k as i32, id, 0, other);
			Player::hotseat_offer_first(&mut cx.rules(), other, k as i32, id, 0, me);
		}
		self.offers(cx, Side::Theirs).prepend(k as i32, id, 0);
		self.offers(cx, Side::Ours).prepend(k as i32, id, 0);
		self.item_mut(cx, k, id).offered |= DiplomacyForm::by_them | DiplomacyForm::by_us;
		*self.count_mut(cx, true, k) -= 1;
		*self.count_mut(cx, false, k) -= 1;
		// Peace, an alliance and a right of passage change what else can be
		// traded.
		if k == DiplomacyForm::treaties as usize {
			self.assemble(cx);
		}
		self.table_changed(cx);
	}

	fn offer_theirs(&self, cx: &mut UiCx<'_>, k: usize, id: i32) {
		let mut amount = 0;
		if k == DiplomacyForm::gold as usize {
			let other = self.other(cx);
			match self.ask_gold(cx, other, id) {
				Some(asked) => amount = asked,
				None => return,
			}
		}
		self.offers(cx, Side::Theirs).append(k as i32, id, amount);
		self.item_mut(cx, k, id).offered |= DiplomacyForm::by_them;
		*self.count_mut(cx, false, k) -= 1;
		self.table_changed(cx);
	}

	fn offer_ours(&self, cx: &mut UiCx<'_>, k: usize, id: i32) {
		let mut amount = 0;
		let (me, other) = (self.me(cx), self.other(cx));
		if k == DiplomacyForm::gold as usize {
			match self.ask_gold(cx, me, id) {
				Some(asked) => amount = asked,
				None => return,
			}
		}
		if self.person(cx) {
			if self.multiplayer(cx) {
				mp_send_offer(cx, other, k as i32, id, amount, 0, -1);
				return self.table_changed(cx);
			}
			Player::hotseat_offer(&mut cx.rules(), me, k as i32, id, amount, other);
		}
		self.offers(cx, Side::Ours).append(k as i32, id, amount);
		self.item_mut(cx, k, id).offered |= DiplomacyForm::by_us;
		*self.count_mut(cx, true, k) -= 1;
		self.table_changed(cx);
	}

	// The table.

	fn on_table_rows(&self) -> bool {
		self.y >= 0x1cc && self.y <= 0x21c
	}

	/// One of the other's offers taken off the table.
	fn take_back_theirs(&self, cx: &mut UiCx<'_>) {
		let line = self.line_height(cx);
		let row = checked_div(self.y - 0x1cc, line, function) + self.form(cx).first_their_offer;
		if row >= self.offers(cx, Side::Theirs).count {
			return;
		}
		let node =
			Click::offer_at(self.offers(cx, Side::Theirs), row).expect("an offer of the row");
		let [kind, id, _] = self.offers(cx, Side::Theirs).nodes[node].item;
		let k = kind as u32 as usize;
		let peace = k == DiplomacyForm::treaties as usize && id == 0;
		if peace && self.form(cx).meeting != 0 {
			return self.leave_meeting(cx, By::InlineCode);
		}
		if k == DiplomacyForm::treaties as usize
			|| k == DiplomacyForm::alliances as usize
			|| k == DiplomacyForm::embargoes as usize
		{
			self.item_mut(cx, k, id).offered = 0;
			*self.count_mut(cx, true, k) += 1;
			*self.count_mut(cx, false, k) += 1;
			if peace {
				// Without peace nothing else stays on the table.
				self.clear_table(cx, By::InlineCode, By::Method);
				self.assemble(cx);
				return self.table_changed(cx);
			}
			Click::take_all(self.offers(cx, Side::Ours), kind, id);
		} else {
			self.item_mut(cx, k, id).offered &= !DiplomacyForm::by_them;
			*self.count_mut(cx, false, k) += 1;
		}
		Click::take(self.offers(cx, Side::Theirs), node);
		self.table_changed(cx);
	}

	/// One of the player's.
	fn take_back_ours(&self, cx: &mut UiCx<'_>) {
		let line = self.line_height(cx);
		let row = checked_div(self.y - 0x1cc, line, function) + self.form(cx).first_our_offer;
		if row >= self.offers(cx, Side::Ours).count {
			return;
		}
		let node = Click::offer_at(self.offers(cx, Side::Ours), row).expect("an offer of the row");
		let item = self.offers(cx, Side::Ours).nodes[node].item;
		let [kind, id, amount] = item;
		let k = kind as u32 as usize;
		let (me, other) = (self.me(cx), self.other(cx));
		if self.person(cx) && cx.gs.game.is_offline_mp == 0 {
			mp_send_offer(cx, other, kind, id, amount, 1, row);
			return;
		}
		let peace = k == DiplomacyForm::treaties as usize && id == 0;
		if peace && self.form(cx).meeting != 0 {
			return self.leave_meeting(cx, By::InlineCode);
		}
		let withdraw = |cx: &mut UiCx<'_>, from: i32, to: i32| {
			Player::hotseat_withdraw(&mut cx.rules(), from, item[0], item[1], item[2], to);
		};
		if k == DiplomacyForm::treaties as usize
			|| k == DiplomacyForm::alliances as usize
			|| k == DiplomacyForm::embargoes as usize
		{
			self.item_mut(cx, k, id).offered = 0;
			*self.count_mut(cx, true, k) += 1;
			*self.count_mut(cx, false, k) += 1;
			if peace {
				self.clear_table(cx, By::InlineCode, By::Method);
				self.assemble(cx);
				return self.table_changed(cx);
			}
			Click::take_all(self.offers(cx, Side::Theirs), kind, id);
			if cx.gs.game.is_offline_mp != 0 {
				withdraw(cx, me, other);
				withdraw(cx, other, me);
			}
		} else {
			self.item_mut(cx, k, id).offered &= !DiplomacyForm::by_us;
			*self.count_mut(cx, true, k) += 1;
			if cx.gs.game.is_offline_mp != 0 {
				withdraw(cx, me, other);
			}
		}
		Click::take(self.offers(cx, Side::Ours), node);
		self.table_changed(cx);
	}

	/// A click on the table while a deal is being made: on the other's
	/// offers, its left half, with an AI, or on the player's.
	fn click_table(&self, cx: &mut UiCx<'_>) {
		if self.x >= 0x13c && self.x <= 0x205 && self.on_table_rows() {
			if !self.person(cx) {
				self.take_back_theirs(cx);
			}
		} else if self.x > 0x205 && self.x <= 0x2ce && self.on_table_rows() {
			self.take_back_ours(cx);
		}
	}

	// The deals in force.

	/// An item of a deal ended for the player `by` with `with`, through the
	/// network in a network game; but peace, which the two meet again
	/// [guess] to keep.
	fn end_item(&self, cx: &mut UiCx<'_>, item: [i32; 3], by: i32, with: i32) {
		if item[0] == DiplomacyForm::treaties && item[1] == 0 {
			self.form_mut(cx).meeting = 1;
			return;
		}
		let [kind, id, amount] = item;
		if self.multiplayer(cx) {
			cx.ui
				.send_end_deal_item(cx.gs, cx.es, by, with, kind, id, amount);
		} else {
			Player::end_deal_item(&mut cx.rules(), by, with, kind, id, amount);
		}
	}

	/// A deal in force ended, to make it anew: its items, the other's after
	/// its head `theirs_head` and the player's after `ours_head`, go back on
	/// the table. Not before the deal's end (its head's turn), nor in a
	/// meeting without the war that leaving it is (asked on a popup of the
	/// frame); peace asks first, on the caller's `deals_popup`.
	fn renegotiate(
		&self,
		cx: &mut UiCx<'_>,
		deals_popup: WindowId,
		theirs_head: TripleNodeRef,
		ours_head: TripleNodeRef,
	) {
		let (me, other) = (self.me(cx), self.other(cx));
		let (m, o) = (me as u32 as usize, other as u32 as usize);
		let theirs_items = cx.gs.players[o].lists[m].nodes[theirs_head].item[1];
		let ours_head_item = cx.gs.players[m].lists[o].nodes[ours_head].item;
		let ours_items = ours_head_item[1];
		if ours_head_item[2] > cx.gs.game.turn {
			return;
		}
		if self.form(cx).meeting != 0 {
			let answer = Click::with_popup(cx, |cx, popup| {
				let forbidden = self.bound_by_treaty(cx);
				self.ask_war(cx, popup, forbidden)
			});
			if answer == War::Confirmed {
				self.close(cx);
			}
			return;
		}
		let mut at = Some(theirs_head);
		for _ in 0..theirs_items {
			let deals = &cx.gs.players[o].lists[m];
			if let Some(node) = at {
				at = deals.nodes[node].next;
			}
			let Some(node) = at else {
				break;
			};
			let item = cx.gs.players[o].lists[m].nodes[node].item;
			if item[0] != DiplomacyForm::treaties || item[1] != 0 {
				continue;
			}
			let script = cx.ui.script_path.view().to_vec();
			dispatch::set_script_text(
				cx,
				deals_popup,
				&script,
				str_confirm_renegotiate_peace.get(),
				-1,
				None,
				0,
				None,
			);
			if Popup::show(cx, deals_popup, 0, None) as u32 != 0 {
				return;
			}
			break;
		}
		if self.multiplayer(cx) {
			crate::net::senders::send_end_deals(cx, me, other);
			return;
		}
		let mut theirs_item = cx.gs.players[o].lists[m].remove(theirs_head);
		let mut ours_item = cx.gs.players[m].lists[o].remove(ours_head);
		self.clear_table(cx, By::InlineCode, By::InlineCode);
		for _ in 0..theirs_items {
			let Some(node) = theirs_item else {
				break;
			};
			let item = cx.gs.players[o].lists[m].nodes[node].item;
			self.end_item(cx, item, me, other);
			// A person's items stay in its deals, and each pass ends the same
			// one.
			if self.person(cx) {
				continue;
			}
			self.offers(cx, Side::Theirs)
				.append(item[0], item[1], item[2]);
			let deals = &mut cx.gs.players[o].lists[m];
			let next = deals.nodes[node].next;
			Click::take(deals, node);
			theirs_item = next;
		}
		for _ in 0..ours_items {
			let Some(node) = ours_item else {
				break;
			};
			let item = cx.gs.players[m].lists[o].nodes[node].item;
			self.end_item(cx, item, other, me);
			self.offers(cx, Side::Ours)
				.append(item[0], item[1], item[2]);
			let screen = self.screen_player(cx) as u32 as usize;
			ours_item = cx.gs.players[screen].remove_deal_node(other, node);
		}
		self.form_mut(cx).trade_state = DiplomacyForm::new_deal;
		self.assemble(cx);
		self.reset_choices(cx);
	}

	/// A click on the deals in force: the row's deal, each as many rows as
	/// the longer of its two sides.
	fn click_deals(&self, cx: &mut UiCx<'_>) {
		self.sound(cx, 0x15);
		if self.x < 0x13c || self.x > 0x2ce || !self.on_table_rows() {
			return;
		}
		Click::with_popup(cx, |cx, deals_popup| {
			let (me, other) = (self.me(cx), self.other(cx));
			let (m, o) = (me as u32 as usize, other as u32 as usize);
			let line = self.line_height(cx);
			let mut row = checked_div(self.y - 0x1cc, line, function) + self.form(cx).first_deal;
			let mut theirs_head = cx.gs.players[o].lists[m].head;
			let mut ours_head = cx.gs.players[m].lists[o].head;
			while let (Some(theirs), Some(ours)) = (theirs_head, ours_head) {
				let theirs_items = cx.gs.players[o].lists[m].nodes[theirs].item[1];
				let ours_items = cx.gs.players[m].lists[o].nodes[ours].item[1];
				let deal_rows = theirs_items.max(ours_items);
				if row < deal_rows {
					self.renegotiate(cx, deals_popup, theirs, ours);
					break;
				}
				row -= deal_rows;
				let screen = self.screen_player(cx);
				for _ in 0..(theirs_items as u32).wrapping_add(1) as i32 {
					theirs_head = cx.gs.players[o].next_deal_node(screen, theirs_head);
				}
				let s = screen as u32 as usize;
				for _ in 0..(ours_items as u32).wrapping_add(1) as i32 {
					ours_head = cx.gs.players[s].next_deal_node(other, ours_head);
				}
			}
		});
	}

	/// The rows of all the deals in force.
	fn deals_rows(&self, cx: &mut UiCx<'_>) -> i32 {
		let (other, screen) = (self.other(cx), self.screen_player(cx));
		let (o, s) = (other as u32 as usize, screen as u32 as usize);
		let mut total = 0;
		let mut theirs_head = cx.gs.players[o].first_deal_node(screen);
		let mut ours_head = cx.gs.players[s].first_deal_node(other);
		while let (Some(theirs), Some(ours)) = (theirs_head, ours_head) {
			let theirs_items = cx.gs.players[o].lists[s].nodes[theirs].item[1];
			let ours_items = cx.gs.players[s].lists[o].nodes[ours].item[1];
			total += theirs_items.max(ours_items);
			for _ in 0..(theirs_items as u32).wrapping_add(1) as i32 {
				theirs_head = cx.gs.players[o].next_deal_node(screen, theirs_head);
			}
			for _ in 0..(ours_items as u32).wrapping_add(1) as i32 {
				ours_head = cx.gs.players[s].next_deal_node(other, ours_head);
			}
		}
		total
	}

	// The boxes.

	/// The table cleared.
	fn box_clear(&self, cx: &mut UiCx<'_>) {
		let f = self.form(cx);
		if f.mode != 2 || f.trade_state != DiplomacyForm::new_deal {
			return;
		}
		let (me, other) = (self.me(cx), self.other(cx));
		if self.person(cx) {
			if self.multiplayer(cx) {
				mp_send_offer(cx, other, 0, 0, 0, 2, -1);
				return;
			}
			Click::empty(
				&mut cx.gs.players[me as u32 as usize].hotseat_offers[other as u32 as usize],
				By::InlineCode,
			);
			Click::empty(
				&mut cx.gs.players[other as u32 as usize].hotseat_offers[me as u32 as usize],
				By::InlineCode,
			);
		} else if self.form(cx).meeting != 0 {
			return self.leave_meeting(cx, By::InlineCode);
		} else {
			self.say_counted(cx, reply::asks_for_proposal);
		}
		self.clear_table(cx, By::InlineCode, By::Method);
		self.assemble(cx);
		self.reset_choices(cx);
	}

	fn has_deals(&self, cx: &UiCx<'_>) -> bool {
		let (me, other) = (self.me(cx) as u32 as usize, self.other(cx) as u32 as usize);
		cx.gs.players[me].lists[other].head.is_some()
			|| cx.gs.players[other].lists[me].head.is_some()
	}

	/// A list scrolled down while rows are left below its room.
	fn scroll_list_down(&self, cx: &mut UiCx<'_>, ours: bool) {
		let mut below = self.rows(cx, ours);
		let pixels = self.room(cx, 0x182, 0x193);
		let f = self.form(cx);
		let now = if ours { f.first_ours } else { f.first_theirs };
		let line = self.line_height(cx);
		below -= checked_div(pixels, line, function);
		if now < below {
			let f = self.form_mut(cx);
			if ours {
				f.first_ours = now + 1;
			} else {
				f.first_theirs = now + 1;
			}
		}
	}

	/// The table's rows scrolled down while offers are left below its room.
	fn scroll_offers_down(&self, cx: &mut UiCx<'_>, side: Side) {
		let now = match side {
			Side::Theirs => self.form(cx).first_their_offer,
			Side::Ours => self.form(cx).first_our_offer,
		};
		let line = self.line_height(cx);
		let shown = checked_div(0x50, line, function);
		let below = self.offers(cx, side).get_count() - shown;
		if now < below {
			let f = self.form_mut(cx);
			match side {
				Side::Theirs => f.first_their_offer = now + 1,
				Side::Ours => f.first_our_offer = now + 1,
			}
		}
	}

	/// The table itself.
	fn box_table(&self, cx: &mut UiCx<'_>) {
		let mode = self.form(cx).mode;
		if mode == 3 {
			// The other's proposal countered.
			if self.x < 0x13c
				|| self.x > 0x2ce
				|| !self.on_table_rows()
				|| self.form(cx).outcome != 0
			{
				return;
			}
			self.form_mut(cx).mode = 2;
			self.say_counted(cx, reply::asks_for_counter);
			self.reset_choices(cx);
			if !self.person(cx) {
				self.darken(cx);
			}
		} else if mode == 2 {
			let state = self.form(cx).trade_state;
			if state == DiplomacyForm::new_deal {
				self.click_table(cx);
			} else if state == DiplomacyForm::deals_in_force {
				self.click_deals(cx);
			}
		}
	}

	/// The advisors' foreign screen over the diplomacy screen, which then
	/// runs again.
	fn box_advisors(&self, cx: &mut UiCx<'_>) {
		if DiplomacyForm::other_is_person(cx, self.id) || self.multiplayer(cx) {
			return;
		}
		dispatch::leave(cx, self.id, 1);
		self.form_mut(cx).is_open = 1;
		let advisors = cx.ui.advisors.id;
		AdvisorsForm::open_advisor(cx, advisors, 3);
		let the = cx.ui.diplomacy_form.id;
		DiplomacyForm::run_form(cx, the, 2, None);
		window_open(cx, the, 0);
		window_open(cx, self.id, 0);
	}

	/// A person accepts the deal: sent in a network game; in a hotseat game
	/// the player's acceptance turned over, and with both players'
	/// the deal made.
	fn box_accept(&self, cx: &mut UiCx<'_>) {
		if !DiplomacyForm::other_is_person(cx, self.id) {
			return;
		}
		let other = self.other(cx);
		if game_is_offline_mp(&cx.gs.game) == 0 {
			mp_send_accept_deal(cx, other);
			self.sound(cx, 0xb);
			return;
		}
		let screen = self.screen_player(cx);
		let (s, o) = (screen as u32 as usize, other as u32 as usize);
		let in_game = |cx: &UiCx<'_>, p: i32| civ3_game::player::player::in_game(cx.gs, p);
		cx.gs.players[s].toggle_hotseat_accepted(other);
		if cx.gs.players[s].is_hotseat_accepted(other) != 0
			&& cx.gs.players[o].is_hotseat_accepted(screen) != 0
			&& in_game(cx, screen)
			&& in_game(cx, other)
		{
			cx.gs.players[s].toggle_hotseat_accepted(other);
			cx.gs.players[o].toggle_hotseat_accepted(screen);
			cx.gs.players[s].hotseat_offers_to(other).clear();
			cx.gs.players[o].hotseat_offers_to(screen).clear();
			self.make_deal(cx, true);
		}
		self.sound(cx, 0xb);
	}

	/// A person leaves the screen; false, as nothing is left to paint.
	fn box_leave(&self, cx: &mut UiCx<'_>) -> bool {
		if !DiplomacyForm::other_is_person(cx, self.id) {
			return true;
		}
		if game_is_offline_mp(&cx.gs.game) != 0 {
			self.close(cx);
		} else {
			let other = self.other(cx);
			crate::net::senders::send_end_audience(cx, other, true);
		}
		false
	}

	/// A click on one of the screen's boxes; false where the screen was
	/// left.
	fn click_box(&self, cx: &mut UiCx<'_>) -> bool {
		let mut found = 0u32;
		let mut unused = 0u32;
		if region_map_at(
			&self.form(cx).boxes,
			self.x,
			self.y,
			&mut found,
			&mut unused,
		) == -1
		{
			return true;
		}
		self.sound(cx, 0x1b);
		match found as i32 {
			DiplomacyForm::clear_table_box => self.box_clear(cx),
			DiplomacyForm::new_deal_box => {
				let f = self.form(cx);
				if f.mode == 2
					&& f.trade_state == DiplomacyForm::deals_in_force
					&& self.has_deals(cx)
				{
					self.form_mut(cx).trade_state = DiplomacyForm::new_deal;
				}
			}
			DiplomacyForm::active_deals_box => {
				let f = self.form(cx);
				if f.mode == 2 && f.trade_state == DiplomacyForm::new_deal && self.has_deals(cx) {
					self.form_mut(cx).trade_state = DiplomacyForm::deals_in_force;
				}
			}
			DiplomacyForm::ours_up_box => {
				if self.form(cx).first_ours > 0 {
					self.form_mut(cx).first_ours -= 1;
				}
			}
			DiplomacyForm::ours_down_box => self.scroll_list_down(cx, true),
			DiplomacyForm::theirs_up_box => {
				if !self.person(cx) && self.form(cx).first_theirs > 0 {
					self.form_mut(cx).first_theirs -= 1;
				}
			}
			DiplomacyForm::theirs_down_box => {
				if !self.person(cx) {
					self.scroll_list_down(cx, false);
				}
			}
			DiplomacyForm::table_box => self.box_table(cx),
			DiplomacyForm::their_offers_up_box => {
				if self.form(cx).first_their_offer > 0 {
					self.form_mut(cx).first_their_offer -= 1;
				}
			}
			DiplomacyForm::their_offers_down_box => self.scroll_offers_down(cx, Side::Theirs),
			DiplomacyForm::our_offers_up_box => {
				let f = self.form_mut(cx);
				if f.trade_state == DiplomacyForm::new_deal {
					if f.first_our_offer > 0 {
						f.first_our_offer -= 1;
					}
				} else if f.first_deal > 0 {
					f.first_deal -= 1;
				}
			}
			DiplomacyForm::our_offers_down_box => {
				if self.form(cx).trade_state == DiplomacyForm::new_deal {
					self.scroll_offers_down(cx, Side::Ours);
				} else {
					let below = self.deals_rows(cx);
					let now = self.form(cx).first_deal;
					let line = self.line_height(cx);
					if now < below - checked_div(0x50, line, function) {
						self.form_mut(cx).first_deal = now + 1;
					}
				}
			}
			DiplomacyForm::advisor_head_box => self.box_advisors(cx),
			DiplomacyForm::advisor_words_box => {
				// The foreign advisor's word again.
				if !DiplomacyForm::other_is_person(cx, self.id) {
					self.form_mut(cx).advice_stays = 0;
					let other = self.other(cx);
					AdvisorWords::say(cx, other);
					self.sound(cx, 0x13);
				}
			}
			DiplomacyForm::accept_box => self.box_accept(cx),
			DiplomacyForm::send_box => return self.box_leave(cx),
			_ => {}
		}
		true
	}

	/// The click; false where the screen was left.
	fn run(&self, cx: &mut UiCx<'_>) -> bool {
		if self.in_choices(cx) && !self.person(cx) {
			self.click_choice(cx);
			return true;
		}
		let ours = self.x >= 0x319 && self.x <= 0x3de;
		let theirs_list = self.x >= 0x2c && self.x <= 0xf1;
		if (ours || theirs_list) && self.y >= 0xe4 && self.y <= self.room(cx, 0x266, 0x277) {
			self.click_list(cx, ours);
			return true;
		}
		self.click_box(cx)
	}

	/// In a network game with a person, a click on one of the three radio
	/// buttons under the player's list: the leader's expression [guess]
	/// chosen and sent.
	fn click_expression(&self, cx: &mut UiCx<'_>) {
		if !DiplomacyForm::other_is_person(cx, self.id) {
			return;
		}
		if game_is_offline_mp(&cx.gs.game) != 0 {
			return;
		}
		let radio = radio_button_sprite(cx);
		let (width, height) = (
			sprite_width(cx, radio) as u32,
			sprite_height(cx, radio) as u32,
		);
		if self.x < 0x31c || self.x >= width.wrapping_add(0x31c) as i32 {
			return;
		}
		if self.y >= 0x286 || self.y < 0x280u32.wrapping_sub(height.wrapping_mul(3)) as i32 {
			return;
		}
		let from_top = (self.y as u32)
			.wrapping_add(height.wrapping_mul(3))
			.wrapping_sub(0x280);
		let chosen = checked_div(from_top as i32, height.wrapping_add(2) as i32, function);
		let f = self.form_mut(cx);
		f.hovered_expression = chosen;
		f.expression = chosen;
		let (screen, other) = (self.screen_player(cx), self.other(cx));
		crate::net::senders::send_expression(cx, screen, other, chosen);
	}
}

/// The radio buttons' first sprite (radio_button_sprites, the round
/// buttons' last three).
fn radio_button_sprite(cx: &UiCx<'_>) -> SpriteRef {
	cx.ui.round_button_sprites[6]
}

impl DiplomacyForm {
	/// A click on the screen (0x00507600, its slot 0x74; C3X's
	/// DiploForm_handle_left_click), at (x, y) of its 1024 by 768: the
	/// advisor's words stand anew, the click is handled, and, unless the
	/// screen was left, a click on the expressions' radio buttons is taken
	/// and the screen painted.
	pub fn left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let f = cx.ui.windows.part_mut::<DiplomacyForm>(id);
		f.advice_shade = 0;
		f.advice_fades = 0;
		f.advice_time = civ3_core::timer::milliseconds();
		let click = Click { id, x, y };
		if !click.run(cx) {
			return;
		}
		click.click_expression(cx);
		dispatch::paint(cx, id);
	}

	/// The screen's window run (0x0050d810): its slot 0x110 with `flags`, 0
	/// and `other`; its result.
	pub fn run_form(cx: &mut UiCx<'_>, id: WindowId, flags: u32, other: Option<WindowId>) -> u32 {
		dispatch::run(cx, id, flags, None, other) as u32
	}

	/// Whether the other party is played by a person (0x0051cad0).
	pub fn other_is_person(cx: &UiCx<'_>, id: WindowId) -> bool {
		let other = cx.ui.windows.part::<DiplomacyForm>(id).other;
		let player_id = cx.gs.players[other as u32 as usize].id;
		cx.gs.game.human_players & 1u32.wrapping_shl((player_id & 31) as u32) != 0
	}
}

/// A sprite's width and height as cut (0x00510710, 0x00510720).
pub fn sprite_width(cx: &UiCx<'_>, sprite: SpriteRef) -> i32 {
	cx.es.sprites[sprite].width
}
pub fn sprite_height(cx: &UiCx<'_>, sprite: SpriteRef) -> i32 {
	cx.es.sprites[sprite].height
}

/// Whether the game is an offline (hotseat) game of several people
/// (0x0051c7f0).
pub fn game_is_offline_mp(game: &Game) -> u8 {
	game.is_offline_mp
}

impl MainScreen {
	/// The player whose screen it shows (its screen player).
	pub fn shown_player(&self) -> i32 {
		self.screen_player
	}
}
