//! The diplomacy screen's clicks: what the player says, offers, takes back
//! and scrolls on it, and the small functions that only its handler calls.
//!
//! The rules' calls that take the table's lists (the offers of each side)
//! take them out of the form for the call and put them back after it, as
//! nothing the rules reach reads the form's lists meanwhile.

use civ3_base::FixedString;
use civ3_base::crt::strings::{read_decimal, write_decimal};
use civ3_base::literals::source::STR_NOTENOUGHGOLD;
use civ3_base::x86::checked_div;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::spot_check;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::interface::Network;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::{Leader, OfferList, OfferNodeRef};

use crate::advisors::AdvisorAi;
use crate::advisors_form::AdvisorWindow;
use crate::controls::window::window_show;
use crate::diplomacy_form::DiplomacyWindow;
use crate::diplomacy_text::choice_rows;
use crate::dispatch;
use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::main::main_screen::frame_popup;
use crate::net::diplomacy_senders::{
	mp_send_accept_trade, mp_send_return_units, mp_send_trade_update,
};
use crate::popup::BasePopup;
use crate::source_literals::{STR_ASKGOLD, STR_CANT_CONFIRM_WAR, STR_CONFIRM_WAR};
use crate::state::UiCx;

const STR_CONFIRM_RENEGOTIATE_PEACE: &[u8] = b"CONFIRMRENEGOTIATEPEACE";

/// The other party's words that the player's choices bring (the messages
/// below 0x35, by their sections of Text\diplomacy.txt).
mod reply {
	pub const ACCEPTS_TRIBUTE: i32 = 0x03;
	pub const CALLS_BLUFF: i32 = 0x04;
	pub const WARNED_OFF: i32 = 0x09;
	pub const OVERLOOKS: i32 = 0x0a;
	pub const WOULD_ACCEPT: i32 = 0x0b;
	pub const COUNTERS: i32 = 0x0c;
	pub const HAS_NO_COUNTER: i32 = 0x0d;
	pub const OFFERS_LOAN: i32 = 0x10;
	pub const REFUSES_LOAN: i32 = 0x11;
	pub const OFFERS_MAPS: i32 = 0x12;
	pub const REFUSES_MAPS: i32 = 0x13;
	pub const YIELDS_PEACE: i32 = 0x16;
	pub const DEFIES_THREAT: i32 = 0x17;
	pub const REFUSES_PASSAGE: i32 = 0x1c;
	pub const REFUSES_OVER_THIRD: i32 = 0x2b;
	pub const THANKS: i32 = 0x2d;
	pub const SHRUGS: i32 = 0x2e;
	pub const ASKS_FOR_PROPOSAL: i32 = 0x2f;
	pub const ASKS_FOR_COUNTER: i32 = 0x30;
	pub const TAKES_REFUSAL: i32 = 0x31;
	pub const UNDERSTANDS: i32 = 0x32;
	pub const WILL_RETREAT: i32 = 0x33;
	pub const WILL_GO_HOME: i32 = 0x34;
}

/// What the player can say (the messages from 0x35).
mod choice {
	pub const ACCEPT: i32 = 0x35;
	pub const REFUSE: i32 = 0x36;
	pub const COUNTER: i32 = 0x37;
	pub const THREATEN: i32 = 0x38;
	pub const ASK_FOR_COUNTER: i32 = 0x39;
	pub const OFFER: i32 = 0x3a;
	pub const ASK_ABOUT_DEAL: i32 = 0x3b;
	pub const GIVE: i32 = 0x3c;
	pub const ASK_FOR_EXCHANGE: i32 = 0x3d;
	pub const NEVER_MIND: i32 = 0x3e;
	pub const PROPOSE: i32 = 0x3f;
	pub const UNDERSTAND: i32 = 0x40;
	pub const ASK_FOR_LOAN: i32 = 0x41;
	pub const ASK_FOR_MAPS: i32 = 0x42;
	pub const DEMAND_PEACE: i32 = 0x43;
	pub const ASK_FOR_PEACE: i32 = 0x44;
	pub const ASK_FOR_PASSAGE: i32 = 0x45;
	pub const WARN_OFF: i32 = 0x46;
	pub const THREATEN_TRESPASSERS: i32 = 0x47;
	pub const PAY_TRIBUTE: i32 = 0x48;
	pub const REFUSE_TRIBUTE: i32 = 0x49;
	pub const PROMISE_RETREAT: i32 = 0x4a;
	pub const PROMISE_TO_GO_HOME: i32 = 0x4b;
	pub const DECLARE_WAR: i32 = 0x4c;
	pub const LEAVE: i32 = 0x4d;
}

/// What the click's handler names the original's idiv after.
const FUNCTION: &str = "DiplomacyWindow::left_click";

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
	fn form<'a>(&self, cx: &'a UiCx<'_>) -> &'a DiplomacyWindow {
		cx.ui.windows.part::<DiplomacyWindow>(self.id)
	}
	fn form_mut<'a>(&self, cx: &'a mut UiCx<'_>) -> &'a mut DiplomacyWindow {
		cx.ui.windows.part_mut::<DiplomacyWindow>(self.id)
	}

	// The two parties: the main screen's player and the other.
	fn me(&self, cx: &UiCx<'_>) -> i32 {
		cx.ui.screen_player()
	}
	fn other(&self, cx: &UiCx<'_>) -> i32 {
		self.form(cx).other
	}
	fn person(&self, cx: &UiCx<'_>) -> bool {
		DiplomacyWindow::other_is_person(cx, self.id)
	}
	fn multiplayer(&self, cx: &UiCx<'_>) -> bool {
		is_multiplayer(cx.gs)
	}

	fn surface(&self) -> SurfaceAt {
		SurfaceAt::Form(self.id)
	}
	fn line_height(&self, cx: &mut UiCx<'_>) -> i32 {
		Buffer::line_height(cx, self.surface()) as i32
	}
	fn sound(&self, cx: &mut UiCx<'_>, effect: u32) {
		play_civ_sound(&mut cx.rules(), effect);
	}

	// The screen's parts.
	fn assemble(&self, cx: &mut UiCx<'_>) {
		DiplomacyWindow::rebuild_table(cx, self.id);
	}
	fn reset_choices(&self, cx: &mut UiCx<'_>) {
		DiplomacyWindow::reset_our_message_choices(cx, self.id);
	}
	fn close(&self, cx: &mut UiCx<'_>) {
		DiplomacyWindow::end_diplomacy(cx, self.id);
	}
	/// The leader's art, a step toward its pleased or its angry end
	/// [guess].
	fn brighten(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).leader.quick_smile();
	}
	fn darken(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).leader.quick_frown();
	}
	/// The deal on the table made, `counted` among the two's trades.
	fn make_deal(&self, cx: &mut UiCx<'_>, counted: bool) {
		DiplomacyWindow::implement_offer(cx, self.id, counted);
	}
	/// The table put to the other: as a demand (0), a trade (1) or a gift
	/// (2).
	fn offer_deal(&self, cx: &mut UiCx<'_>, how: i32) {
		DiplomacyWindow::propose_deal(cx, self.id, how);
	}
	fn ask_peace(&self, cx: &mut UiCx<'_>) {
		DiplomacyWindow::create_peace_treaty_offer(cx, self.id);
	}

	/// A network game's draws of the AI's answers are marked [guess].
	fn noise(&self, cx: &mut UiCx<'_>, on: u8) {
		if self.multiplayer(cx) {
			cx.gs.mp_peer.online_rand_noise = on;
		}
	}

	fn set_their_message(&self, cx: &mut UiCx<'_>, message: i32, arg: i32, lines: i32) {
		let form = self.form_mut(cx);
		form.their_message = message;
		form.their_message_arg = arg;
		form.their_message_lines = lines;
	}

	/// The other's words, one more of them.
	fn say(&self, cx: &mut UiCx<'_>, message: i32, arg: i32) {
		self.form_mut(cx).messages_said += 1;
		let lines = DiplomacyWindow::num_lines(cx, self.id, message, arg, 0x1a8);
		self.set_their_message(cx, message, arg, lines);
	}

	/// The table changed by the player: no longer the other's deal, and the
	/// choices anew.
	fn table_changed(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).their_proposal = 0;
		self.reset_choices(cx);
	}

	/// A side's offers to the other.
	fn offers<'a>(&self, cx: &'a mut UiCx<'_>, side: Side) -> &'a mut OfferList {
		let other = self.other(cx) as u32 as usize;
		let form = self.form_mut(cx);
		match side {
			Side::Theirs => &mut form.their_offers[other],
			Side::Ours => &mut form.our_offers[other],
		}
	}

	/// The table cleared: both sides' offers, the meeting ended [guess] and
	/// the table's rows scrolled back.
	fn clear_table(&self, cx: &mut UiCx<'_>) {
		DiplomacyWindow::clear_table(cx, self.id);
	}

	/// Every offer of a kind and item taken off a list.
	fn take_all(list: &mut OfferList, kind: i32, id: i32) {
		let mut at = list.head;
		while let Some(node) = at {
			at = list.nodes[node].next;
			let item = list.nodes[node].item;
			if item[0] == kind && item[1] == id {
				list.delete(node);
			}
		}
	}
	/// The offer of a row of a list: the row's node, or none where the list
	/// ends before it.
	fn offer_at(list: &OfferList, row: i32) -> Option<OfferNodeRef> {
		let mut at = list.head;
		for _ in 0..row {
			at = list.nodes[at?].next;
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
				.send_set_memory(cx.gs, cx.es, other, me, which as i32, count + 1);
		} else {
			cx.gs.players[other as u32 as usize].relations[me as u32 as usize][which as usize] += 1;
		}
	}

	/// The other declares war on the player, and the screen closes.
	fn war_by_them(&self, cx: &mut UiCx<'_>) {
		let (me, other) = (self.me(cx), self.other(cx));
		if self.multiplayer(cx) {
			cx.ui.send_declare_war(cx.gs, cx.es, other, me);
		} else {
			Leader::declare_war(&mut cx.rules(), other, me, 0);
		}
		self.close(cx);
		self.noise(cx, 0);
	}

	/// A player's units sent out of another's territory; whether by this
	/// machine rather than through the network.
	fn bounce(&self, cx: &mut UiCx<'_>, whose: i32, from: i32) -> bool {
		if self.multiplayer(cx) {
			mp_send_return_units(cx, whose, from);
			return false;
		}
		Leader::return_units_home_from(&mut cx.rules(), whose, from);
		true
	}

	/// Whether the player goes to war with the other, asked on a popup of
	/// the frame: where a treaty with the other forbids it [guess], the
	/// popup says that it cannot be and it is not.
	fn confirm_war(&self, cx: &mut UiCx<'_>) -> bool {
		let forbidden = cx.gs.players[self.me(cx) as u32 as usize].treaties
			[self.other(cx) as u32 as usize]
			& Leader::TREATY_LOCKED_ALLIANCE
			!= 0;
		crate::main::main_screen::frame_popup(cx, |cx, popup| {
			let key = if forbidden {
				STR_CANT_CONFIRM_WAR
			} else {
				STR_CONFIRM_WAR
			};
			let script = cx.ui.script_path.view().to_vec();
			BasePopup::form_set_text(cx, popup, &script, key, -1, None, 0, None);
			let answer = BasePopup::exec(cx, popup, 0, None);
			!forbidden && answer != 1
		})
	}

	/// Leaving a meeting [guess] is war: asked first, then the screen
	/// closes.
	fn leave_meeting(&self, cx: &mut UiCx<'_>) {
		if self.confirm_war(cx) {
			self.close(cx);
		}
	}

	// What the player says.

	fn say_accept(&self, cx: &mut UiCx<'_>) {
		let form = self.form_mut(cx);
		form.mode = 1;
		form.outcome = 0;
		self.say(cx, reply::THANKS, 0);
		self.make_deal(cx, true);
	}

	fn say_refuse(&self, cx: &mut UiCx<'_>) {
		if self.form(cx).mode == 2 {
			self.say(cx, reply::ASKS_FOR_COUNTER, 0);
			self.table_changed(cx);
		} else if self.form(cx).meeting != 0 {
			self.leave_meeting(cx);
		} else {
			let form = self.form_mut(cx);
			form.mode = 1;
			form.outcome = 0;
			self.say(cx, reply::TAKES_REFUSAL, 0);
			self.clear_table(cx);
			self.assemble(cx);
			self.reset_choices(cx);
			self.darken(cx);
		}
	}

	fn say_counter(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).mode = 2;
		self.say(cx, reply::ASKS_FOR_COUNTER, 0);
		self.table_changed(cx);
	}

	fn say_threaten(&self, cx: &mut UiCx<'_>) {
		self.raise_relation(cx, Leader::TRIBUTE_DEMANDED);
		self.offer_deal(cx, 0);
	}

	/// The table's two lists taken out of the form for a rule's call, and
	/// put back after it.
	fn with_offers<T>(
		&self,
		cx: &mut UiCx<'_>,
		f: impl FnOnce(&mut UiCx<'_>, &mut OfferList, &mut OfferList) -> T,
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
			Leader::ai_create_counter_offer(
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
		self.say(cx, reply::COUNTERS, 0);
		self.form_mut(cx).their_proposal = 1;
		self.assemble(cx);
		self.reset_choices(cx);
		self.brighten(cx);
	}
	fn not_countered(&self, cx: &mut UiCx<'_>) {
		self.say(cx, reply::HAS_NO_COUNTER, 0);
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
			Leader::ai_consider_offer(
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
			self.say(cx, reply::WOULD_ACCEPT, 0);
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
		let form = self.form(cx);
		cx.gs.players[me].at_war[other] != 0
			&& form.items[DiplomacyWindow::TREATIES as usize]
				.as_ref()
				.is_some_and(|items| items[0].offered != 0)
			&& form.their_offers[other].count == 1
			&& form.our_offers[other].count == 1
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
			self.leave_meeting(cx);
			return;
		}
		self.form_mut(cx).mode = 1;
		self.say(cx, reply::SHRUGS, 0);
		self.clear_table(cx);
		self.assemble(cx);
		self.reset_choices(cx);
	}

	fn say_propose(&self, cx: &mut UiCx<'_>) {
		self.sound(cx, 0x15);
		self.form_mut(cx).mode = 2;
		self.say(cx, reply::ASKS_FOR_PROPOSAL, 0);
		self.reset_choices(cx);
		self.brighten(cx);
	}

	fn say_understand(&self, cx: &mut UiCx<'_>) {
		if self.form(cx).meeting != 0 {
			self.leave_meeting(cx);
			return;
		}
		self.form_mut(cx).mode = 1;
		self.say(cx, reply::UNDERSTANDS, 0);
		self.clear_table(cx);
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
		self.form_mut(cx).can_say[(choice - choice::ASK_FOR_LOAN) as usize] = 0;
		self.say(cx, message, 0);
		self.reset_choices(cx);
		self.darken(cx);
	}

	fn say_ask_for_loan(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		self.sound(cx, 0x15);
		let (me, other) = (self.me(cx), self.other(cx));
		let lends = self.with_offers(cx, |cx, theirs, ours| {
			Leader::ai_create_loan_offer(cx.gs, other, ours, theirs, me, false, true)
		});
		if lends {
			let form = self.form_mut(cx);
			form.mode = 3;
			form.their_proposal = 1;
			form.outcome = 2;
			self.proposed(cx, reply::OFFERS_LOAN);
		} else {
			self.refused(cx, choice::ASK_FOR_LOAN, reply::REFUSES_LOAN);
		}
		self.noise(cx, 0);
	}

	fn say_ask_for_maps(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		self.sound(cx, 0x15);
		let (me, other) = (self.me(cx), self.other(cx));
		let trades = self.with_offers(cx, |cx, theirs, ours| {
			Leader::ai_create_world_map_trade_offer(cx.gs, other, ours, theirs, me, false, true)
		});
		self.form_mut(cx).can_say[(choice::ASK_FOR_MAPS - choice::ASK_FOR_LOAN) as usize] = 0;
		if trades {
			let form = self.form_mut(cx);
			form.mode = 3;
			form.their_proposal = 1;
			self.proposed(cx, reply::OFFERS_MAPS);
		} else {
			self.say(cx, reply::REFUSES_MAPS, 0);
			self.reset_choices(cx);
			self.darken(cx);
		}
		self.noise(cx, 0);
	}

	fn say_demand_peace(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		let yields = Leader::ai_is_threatened_by(cx.gs, other, me)
			&& self.with_offers(cx, |cx, theirs, ours| {
				Leader::ai_create_peace_treaty_offer(cx.gs, me, theirs, ours, other, false)
			});
		if yields {
			let form = self.form_mut(cx);
			form.mode = 3;
			form.their_proposal = 1;
			form.outcome = 2;
			self.proposed(cx, reply::YIELDS_PEACE);
		} else {
			self.refused(cx, choice::DEMAND_PEACE, reply::DEFIES_THREAT);
		}
		self.noise(cx, 0);
	}

	fn say_ask_for_passage(&self, cx: &mut UiCx<'_>) {
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		let grants = self.with_offers(cx, |cx, theirs, ours| {
			Leader::ai_create_right_of_passage_offer(cx.gs, other, ours, theirs, me, false, true)
		});
		if grants {
			let form = self.form_mut(cx);
			form.mode = 1;
			form.outcome = 0;
			self.say(cx, reply::THANKS, 0);
			self.make_deal(cx, true);
		} else {
			self.form_mut(cx).can_say[(choice::ASK_FOR_PASSAGE - choice::ASK_FOR_LOAN) as usize] =
				0;
			// A third party whose regard of the other stands in the way.
			let third = Leader::most_passage_violations_known_by(cx.gs, me, other);
			if third != -1 {
				self.say(cx, reply::REFUSES_OVER_THIRD, third);
			} else {
				self.say(cx, reply::REFUSES_PASSAGE, 0);
			}
			self.reset_choices(cx);
			self.darken(cx);
		}
		self.noise(cx, 0);
	}

	fn say_warn_off(&self, cx: &mut UiCx<'_>) {
		self.form_mut(cx).can_say[(choice::WARN_OFF - choice::ASK_FOR_LOAN) as usize] = 0;
		self.say(cx, reply::WILL_RETREAT, 0);
		self.reset_choices(cx);
		self.brighten(cx);
	}

	fn say_threaten_trespassers(&self, cx: &mut UiCx<'_>) {
		self.raise_relation(cx, Leader::BORDER_THREATS);
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		let provoked = Leader::ai_is_pissed_off_at(cx.gs, other, me);
		let theirs = &cx.gs.players[other as u32 as usize];
		if (provoked || theirs.contact[me as u32 as usize] & 0x20 != 0)
			&& theirs.treaties[me as u32 as usize] & Leader::TREATY_LOCKED_ALLIANCE == 0
		{
			self.war_by_them(cx);
			return;
		}
		self.bounce(cx, other, me);
		self.form_mut(cx).can_say[(choice::THREATEN_TRESPASSERS - choice::ASK_FOR_LOAN) as usize] =
			0;
		self.say(cx, reply::WILL_GO_HOME, 0);
		self.reset_choices(cx);
		self.brighten(cx);
		self.noise(cx, 0);
	}

	fn say_pay_tribute(&self, cx: &mut UiCx<'_>) {
		self.raise_relation(cx, Leader::TRIBUTE_PAID);
		let form = self.form_mut(cx);
		form.mode = 1;
		form.outcome = 0;
		self.say(cx, reply::ACCEPTS_TRIBUTE, 0);
		self.make_deal(cx, false);
	}

	fn say_refuse_tribute(&self, cx: &mut UiCx<'_>) {
		self.raise_relation(cx, Leader::TRIBUTE_REFUSED);
		self.noise(cx, 1);
		let (me, other) = (self.me(cx), self.other(cx));
		if Leader::ai_is_pissed_off_at(cx.gs, other, me)
			&& cx.gs.players[other as u32 as usize].treaties[me as u32 as usize]
				& Leader::TREATY_LOCKED_ALLIANCE
				== 0
		{
			self.war_by_them(cx);
			return;
		}
		let form = self.form_mut(cx);
		form.mode = 1;
		form.outcome = 0;
		self.say(cx, reply::CALLS_BLUFF, 0);
		self.clear_table(cx);
		self.assemble(cx);
		self.reset_choices(cx);
		self.brighten(cx);
		self.noise(cx, 0);
	}

	fn say_promise_retreat(&self, cx: &mut UiCx<'_>) {
		let form = self.form_mut(cx);
		form.mode = 1;
		form.outcome = 0;
		self.say(cx, reply::WARNED_OFF, 0);
		self.reset_choices(cx);
		self.darken(cx);
	}

	fn say_promise_to_go_home(&self, cx: &mut UiCx<'_>) {
		// Only this machine's doing clears the other's count [guess] of it.
		let (me, other) = (self.me(cx), self.other(cx));
		if self.bounce(cx, me, other) {
			cx.gs.players[other as u32 as usize].intruder_threat[me as u32 as usize] = 0;
		}
		let form = self.form_mut(cx);
		form.mode = 1;
		form.outcome = 0;
		self.say(cx, reply::OVERLOOKS, 0);
		self.assemble(cx);
		self.reset_choices(cx);
		self.brighten(cx);
	}

	fn say_declare_war(&self, cx: &mut UiCx<'_>) {
		if !self.confirm_war(cx) {
			return;
		}
		let (me, other) = (self.me(cx), self.other(cx));
		if cx.gs.players[other as u32 as usize].treaties[me as u32 as usize]
			& Leader::TREATY_LOCKED_ALLIANCE
			!= 0
		{
			return;
		}
		if self.multiplayer(cx) {
			cx.ui.send_declare_war(cx.gs, cx.es, me, other);
		} else {
			let reason = i32::from(self.form(cx).outcome == 1);
			Leader::declare_war(&mut cx.rules(), me, other, reason);
		}
		self.close(cx);
	}

	fn say_leave(&self, cx: &mut UiCx<'_>) {
		let form = self.form(cx);
		if form.meeting == 0 && form.outcome != 5 {
			self.close(cx);
		} else {
			self.leave_meeting(cx);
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
		self.y <= top.wrapping_add(line.wrapping_mul(12)).wrapping_add(0x15e) as i32
	}

	fn available_choices(&self, cx: &UiCx<'_>) -> Option<Vec<[i32; 3]>> {
		let form = self.form(cx);
		(form.mode != 2 || form.trade_state == DiplomacyWindow::NEW_DEAL)
			.then(|| form.our_choices.items())
	}

	/// A click among the choices: what the row's choice does.
	fn click_choice(&self, cx: &mut UiCx<'_>) {
		let Some(choices) = self.available_choices(cx) else {
			return;
		};
		let lines = choices
			.iter()
			.map(|item| item[2])
			.fold(0, i32::wrapping_add);
		let line = self.line_height(cx) as u32;
		let above = line
			.wrapping_mul(3)
			.wrapping_add(self.choices_top(cx) as u32)
			.wrapping_add(0x15e);
		let row = checked_div(
			(self.y as u32).wrapping_sub(above) as i32,
			line as i32,
			FUNCTION,
		);
		// The choices end at the ninth row.
		let mut end = choice_rows(cx, self.id, FUNCTION) - lines;
		for item in choices {
			let start = end;
			end += item[2];
			if (start..end).contains(&row) {
				return self.say_choice(cx, item[0]);
			}
		}
	}

	fn say_choice(&self, cx: &mut UiCx<'_>, choice: i32) {
		self.sound(cx, 0x1b);
		match choice {
			choice::ACCEPT => self.say_accept(cx),
			choice::REFUSE => self.say_refuse(cx),
			choice::COUNTER => self.say_counter(cx),
			choice::THREATEN => self.say_threaten(cx),
			choice::ASK_FOR_COUNTER => self.say_ask_for_counter(cx),
			choice::OFFER => {
				self.sound(cx, 0x15);
				self.offer_deal(cx, 1);
			}
			choice::ASK_ABOUT_DEAL => self.say_ask_about_deal(cx),
			choice::GIVE => self.offer_deal(cx, 2),
			choice::ASK_FOR_EXCHANGE => self.say_ask_for_exchange(cx),
			choice::NEVER_MIND => self.say_never_mind(cx),
			choice::PROPOSE => self.say_propose(cx),
			choice::UNDERSTAND => self.say_understand(cx),
			choice::ASK_FOR_LOAN => self.say_ask_for_loan(cx),
			choice::ASK_FOR_MAPS => self.say_ask_for_maps(cx),
			choice::DEMAND_PEACE => self.say_demand_peace(cx),
			choice::ASK_FOR_PEACE => self.ask_peace(cx),
			choice::ASK_FOR_PASSAGE => self.say_ask_for_passage(cx),
			choice::WARN_OFF => self.say_warn_off(cx),
			choice::THREATEN_TRESPASSERS => self.say_threaten_trespassers(cx),
			choice::PAY_TRIBUTE => self.say_pay_tribute(cx),
			choice::REFUSE_TRIBUTE => self.say_refuse_tribute(cx),
			choice::PROMISE_RETREAT => self.say_promise_retreat(cx),
			choice::PROMISE_TO_GO_HOME => self.say_promise_to_go_home(cx),
			choice::DECLARE_WAR => self.say_declare_war(cx),
			choice::LEAVE => self.say_leave(cx),
			_ => {}
		}
	}

	// The lists of what can be traded.

	fn is_open(&self, cx: &UiCx<'_>, ours: bool, k: usize) -> bool {
		let form = self.form(cx);
		(if ours {
			form.our_open[k]
		} else {
			form.their_open[k]
		}) != 0
	}
	fn count(&self, cx: &UiCx<'_>, ours: bool, k: usize) -> i32 {
		let form = self.form(cx);
		if ours {
			form.our_counts[k]
		} else {
			form.their_counts[k]
		}
	}
	fn count_mut<'a>(&self, cx: &'a mut UiCx<'_>, ours: bool, k: usize) -> &'a mut i32 {
		let form = self.form_mut(cx);
		if ours {
			&mut form.our_counts[k]
		} else {
			&mut form.their_counts[k]
		}
	}
	/// A side's list's rows: its open categories, and the items of those
	/// expanded.
	fn rows(&self, cx: &UiCx<'_>, ours: bool) -> i32 {
		let mut n = 0;
		for k in 0..DiplomacyWindow::CATEGORY_COUNT as usize {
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
		let form = self.form(cx);
		if form.mode != 2 || form.trade_state != DiplomacyWindow::NEW_DEAL {
			return;
		}
		// A person's own list is theirs to offer from.
		if self.person(cx) && !ours {
			return;
		}
		let first = if ours {
			form.first_ours
		} else {
			form.first_theirs
		};
		let line = self.line_height(cx);
		let mut row = checked_div(self.y - 0xe4, line, FUNCTION) + first;
		for k in 0..DiplomacyWindow::CATEGORY_COUNT as usize {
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
		let rows = self.rows(cx, true);
		if self.form(cx).first_ours > rows {
			self.form_mut(cx).first_ours = rows - 1;
		}
		let rows = self.rows(cx, false);
		if self.form(cx).first_theirs > rows {
			self.form_mut(cx).first_theirs = rows - 1;
		}
	}

	/// The amount of gold for an offer of `side`'s, asked on a popup: none
	/// where the player cancels, enters none, or enters a sum beyond the
	/// side's treasury (and is told so); gold per turn is at most the side's
	/// income.
	fn ask_gold(&self, cx: &mut UiCx<'_>, side: i32, item: i32) -> Option<i32> {
		const PER_TURN: i32 = 0;
		const SUM: i32 = 1;
		crate::phone::prepare_gold_prompt(cx, side, item == SUM);
		frame_popup(cx, |cx, popup| {
			cx.es.temp_str.chars[0] = 0;
			let mut digits = FixedString::<16>::new();
			write_decimal(&mut digits.chars, 0);
			cx.es.temp_str.append(digits.view());
			let script = cx.ui.script_path.view().to_vec();
			let text = cx.es.temp_str.view().to_vec();
			dispatch::start_popup(cx, popup, &script, STR_ASKGOLD, 6, Some(&text), 0x44, None);
			BasePopup::prepare(cx, popup);
			// In the middle of the 1024 by 768 screen.
			let (width, height) = {
				let p = cx.ui.windows.part::<BasePopup>(popup);
				(p.width, p.height)
			};
			let top = (0x300u32.wrapping_sub(height as u32) as i32) / 2;
			let left = (0x400u32.wrapping_sub(width as u32) as i32) / 2;
			BasePopup::set_position(cx, popup, left, top);
			let entered = |cx: &UiCx<'_>| read_decimal(cx.es.entered_text[0].view());
			if BasePopup::exec(cx, popup, 0, None) != 0 || entered(cx) < 1 {
				return None;
			}
			let amount = entered(cx);
			let s = side as u32 as usize;
			if item == SUM {
				let treasury = (cx.gs.players[s].gold_rest as u32)
					.wrapping_add(cx.gs.players[s].gold_key as u32)
					as i32;
				if amount > treasury {
					let flags = if self.multiplayer(cx) { 0x4000 } else { 0 };
					dispatch::start_popup(
						cx,
						popup,
						&script,
						STR_NOTENOUGHGOLD,
						-1,
						None,
						flags,
						None,
					);
					BasePopup::exec(cx, popup, 0, None);
					return None;
				}
			} else if item == PER_TURN && amount > Leader::total_income_per_turn(cx.gs, side) {
				// The income asked again, as the original does.
				return Some(Leader::total_income_per_turn(cx.gs, side));
			}
			Some(amount)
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
				item.ours != 0 && item.offered & DiplomacyWindow::BY_US == 0
			} else {
				item.theirs != 0 && item.offered & DiplomacyWindow::BY_THEM == 0
			}
		};
		// An item past the category's, which the original reads past its
		// array where the counts and the items disagree, is none.
		let len = self.form(cx).items[k].as_ref().map_or(0, Vec::len);
		let Ok(nth) = usize::try_from(row - 1) else {
			return;
		};
		let Some(j) = (0..len).filter(|&j| listed(cx, j)).nth(nth) else {
			return;
		};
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
			if k == DiplomacyWindow::STRATEGIC_RESOURCES as usize
				|| k == DiplomacyWindow::LUXURIES as usize
			{
				DiplomacyWindow::advisor_no_trade(cx, self.id);
			}
			return;
		}
		let id = j as i32;
		if k == DiplomacyWindow::TREATIES as usize
			|| k == DiplomacyWindow::ALLIANCES as usize
			|| k == DiplomacyWindow::EMBARGOES as usize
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
	) -> &'a mut crate::diplomacy_form::NegotiableItem {
		&mut self.form_mut(cx).items[k]
			.as_mut()
			.expect("the category's items")[id as u32 as usize]
	}

	/// A treaty, an alliance or an embargo, which both sides offer.
	fn offer_both(&self, cx: &mut UiCx<'_>, k: usize, id: i32) {
		let (me, other) = (self.me(cx), self.other(cx));
		if self.person(cx) {
			if self.multiplayer(cx) {
				mp_send_trade_update(cx, other, k as i32, id, 0, 0, -1);
				return self.table_changed(cx);
			}
			Leader::add_offer_to_beginning(&mut cx.rules(), me, k as i32, id, 0, other);
			Leader::add_offer_to_beginning(&mut cx.rules(), other, k as i32, id, 0, me);
		}
		self.offers(cx, Side::Theirs)
			.insert_at_beginning(k as i32, id, 0);
		self.offers(cx, Side::Ours)
			.insert_at_beginning(k as i32, id, 0);
		self.item_mut(cx, k, id).offered |= DiplomacyWindow::BY_THEM | DiplomacyWindow::BY_US;
		*self.count_mut(cx, true, k) -= 1;
		*self.count_mut(cx, false, k) -= 1;
		// Peace, an alliance and a right of passage change what else can be
		// traded.
		if k == DiplomacyWindow::TREATIES as usize {
			self.assemble(cx);
		}
		self.table_changed(cx);
	}

	fn offer_theirs(&self, cx: &mut UiCx<'_>, k: usize, id: i32) {
		let amount = if k == DiplomacyWindow::GOLD as usize {
			let other = self.other(cx);
			let Some(asked) = self.ask_gold(cx, other, id) else {
				return;
			};
			asked
		} else {
			0
		};
		self.offers(cx, Side::Theirs)
			.insert_at_end(k as i32, id, amount);
		self.item_mut(cx, k, id).offered |= DiplomacyWindow::BY_THEM;
		*self.count_mut(cx, false, k) -= 1;
		self.table_changed(cx);
	}

	fn offer_ours(&self, cx: &mut UiCx<'_>, k: usize, id: i32) {
		let (me, other) = (self.me(cx), self.other(cx));
		let amount = if k == DiplomacyWindow::GOLD as usize {
			let Some(asked) = self.ask_gold(cx, me, id) else {
				return;
			};
			asked
		} else {
			0
		};
		if self.person(cx) {
			if self.multiplayer(cx) {
				mp_send_trade_update(cx, other, k as i32, id, amount, 0, -1);
				return self.table_changed(cx);
			}
			Leader::add_offer_to_end(&mut cx.rules(), me, k as i32, id, amount, other);
		}
		self.offers(cx, Side::Ours)
			.insert_at_end(k as i32, id, amount);
		self.item_mut(cx, k, id).offered |= DiplomacyWindow::BY_US;
		*self.count_mut(cx, true, k) -= 1;
		self.table_changed(cx);
	}

	// The table.

	fn on_table_rows(&self) -> bool {
		self.y >= 0x1cc && self.y <= 0x21c
	}

	/// One of the other's offers taken off the table.
	fn take_back_theirs(&self, cx: &mut UiCx<'_>, row: i32) {
		if row >= self.offers(cx, Side::Theirs).count {
			return;
		}
		let node =
			Click::offer_at(self.offers(cx, Side::Theirs), row).expect("an offer of the row");
		let [kind, id, _] = self.offers(cx, Side::Theirs).nodes[node].item;
		let k = kind as u32 as usize;
		let peace = k == DiplomacyWindow::TREATIES as usize && id == 0;
		if peace && self.form(cx).meeting != 0 {
			return self.leave_meeting(cx);
		}
		if k == DiplomacyWindow::TREATIES as usize
			|| k == DiplomacyWindow::ALLIANCES as usize
			|| k == DiplomacyWindow::EMBARGOES as usize
		{
			self.item_mut(cx, k, id).offered = 0;
			*self.count_mut(cx, true, k) += 1;
			*self.count_mut(cx, false, k) += 1;
			if peace {
				// Without peace nothing else stays on the table.
				self.clear_table(cx);
				self.assemble(cx);
				return self.table_changed(cx);
			}
			Click::take_all(self.offers(cx, Side::Ours), kind, id);
		} else {
			self.item_mut(cx, k, id).offered &= !DiplomacyWindow::BY_THEM;
			*self.count_mut(cx, false, k) += 1;
		}
		self.offers(cx, Side::Theirs).delete(node);
		self.table_changed(cx);
	}

	/// One of the player's.
	fn take_back_ours(&self, cx: &mut UiCx<'_>, row: i32) {
		if row >= self.offers(cx, Side::Ours).count {
			return;
		}
		let node = Click::offer_at(self.offers(cx, Side::Ours), row).expect("an offer of the row");
		let item = self.offers(cx, Side::Ours).nodes[node].item;
		let [kind, id, amount] = item;
		let k = kind as u32 as usize;
		let (me, other) = (self.me(cx), self.other(cx));
		if self.person(cx) && cx.gs.game.is_offline_mp == 0 {
			mp_send_trade_update(cx, other, kind, id, amount, 1, row);
			return;
		}
		let peace = k == DiplomacyWindow::TREATIES as usize && id == 0;
		if peace && self.form(cx).meeting != 0 {
			return self.leave_meeting(cx);
		}
		let withdraw = |cx: &mut UiCx<'_>, from: i32, to: i32| {
			Leader::hotseat_withdraw(&mut cx.rules(), from, item[0], item[1], item[2], to);
		};
		if k == DiplomacyWindow::TREATIES as usize
			|| k == DiplomacyWindow::ALLIANCES as usize
			|| k == DiplomacyWindow::EMBARGOES as usize
		{
			self.item_mut(cx, k, id).offered = 0;
			*self.count_mut(cx, true, k) += 1;
			*self.count_mut(cx, false, k) += 1;
			if peace {
				self.clear_table(cx);
				self.assemble(cx);
				return self.table_changed(cx);
			}
			Click::take_all(self.offers(cx, Side::Theirs), kind, id);
			if cx.gs.game.is_offline_mp != 0 {
				withdraw(cx, me, other);
				withdraw(cx, other, me);
			}
		} else {
			self.item_mut(cx, k, id).offered &= !DiplomacyWindow::BY_US;
			*self.count_mut(cx, true, k) += 1;
			if cx.gs.game.is_offline_mp != 0 {
				withdraw(cx, me, other);
			}
		}
		self.offers(cx, Side::Ours).delete(node);
		self.table_changed(cx);
	}

	/// A click on the table while a deal is being made: on the other's
	/// offers, its left half, with an AI, or on the player's.
	fn click_table(&self, cx: &mut UiCx<'_>) {
		if self.x >= 0x13c && self.x <= 0x205 && self.on_table_rows() {
			if !self.person(cx) {
				let line = self.line_height(cx);
				let row =
					checked_div(self.y - 0x1cc, line, FUNCTION) + self.form(cx).first_their_offer;
				self.take_back_theirs(cx, row);
			}
		} else if self.x > 0x205 && self.x <= 0x2ce && self.on_table_rows() {
			let line = self.line_height(cx);
			let row = checked_div(self.y - 0x1cc, line, FUNCTION) + self.form(cx).first_our_offer;
			self.take_back_ours(cx, row);
		}
	}

	// The deals in force.

	/// An item of a deal ended for the player `by` with `with`, through the
	/// network in a network game; but peace, which the two meet again
	/// [guess] to keep.
	fn end_item(
		&self,
		cx: &mut UiCx<'_>,
		item: civ3_game::player::OfferRecord,
		by: i32,
		with: i32,
	) {
		if item[0] == DiplomacyWindow::TREATIES && item[1] == 0 {
			self.form_mut(cx).meeting = 1;
			return;
		}
		let [kind, id, amount] = item;
		if self.multiplayer(cx) {
			cx.ui
				.send_stop_deal(cx.gs, cx.es, by, with, kind, id, amount);
		} else {
			Leader::stop_deal(&mut cx.rules(), by, with, kind, id, amount);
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
		theirs_head: OfferNodeRef,
		ours_head: OfferNodeRef,
	) {
		let (me, other) = (self.me(cx), self.other(cx));
		let (my_index, other_index) = (me as u32 as usize, other as u32 as usize);
		let theirs_items =
			cx.gs.players[other_index].active_deals[my_index].nodes[theirs_head].item[1];
		let ours_head_item =
			cx.gs.players[my_index].active_deals[other_index].nodes[ours_head].item;
		let ours_items = ours_head_item[1];
		if ours_head_item[2] > cx.gs.game.turn {
			return;
		}
		if self.form(cx).meeting != 0 {
			return self.leave_meeting(cx);
		}
		let mut at = theirs_head;
		for _ in 0..theirs_items {
			let Some(node) = cx.gs.players[other_index].active_deals[my_index].nodes[at].next
			else {
				break;
			};
			at = node;
			let item = cx.gs.players[other_index].active_deals[my_index].nodes[node].item;
			if item[0] != DiplomacyWindow::TREATIES || item[1] != 0 {
				continue;
			}
			let script = cx.ui.script_path.view().to_vec();
			dispatch::start_popup(
				cx,
				deals_popup,
				&script,
				STR_CONFIRM_RENEGOTIATE_PEACE,
				-1,
				None,
				0,
				None,
			);
			if BasePopup::exec(cx, deals_popup, 0, None) != 0 {
				return;
			}
			break;
		}
		if self.multiplayer(cx) {
			crate::net::senders::send_cancel_peace(cx, me, other);
			return;
		}
		let mut theirs_item = cx.gs.players[other_index].active_deals[my_index].delete(theirs_head);
		let mut ours_item = cx.gs.players[my_index].active_deals[other_index].delete(ours_head);
		self.clear_table(cx);
		for _ in 0..theirs_items {
			let Some(node) = theirs_item else {
				break;
			};
			let item = cx.gs.players[other_index].active_deals[my_index].nodes[node].item;
			self.end_item(cx, item, me, other);
			// A person's items stay in its deals, and each pass ends the same
			// one.
			if self.person(cx) {
				continue;
			}
			self.offers(cx, Side::Theirs)
				.insert_at_end(item[0], item[1], item[2]);
			theirs_item = cx.gs.players[other_index].active_deals[my_index].delete(node);
		}
		for _ in 0..ours_items {
			let Some(node) = ours_item else {
				break;
			};
			let item = cx.gs.players[my_index].active_deals[other_index].nodes[node].item;
			self.end_item(cx, item, other, me);
			self.offers(cx, Side::Ours)
				.insert_at_end(item[0], item[1], item[2]);
			let screen = self.me(cx) as u32 as usize;
			ours_item = cx.gs.players[screen].remove_deal_node(other, node);
		}
		self.form_mut(cx).trade_state = DiplomacyWindow::NEW_DEAL;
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
		self.renegotiate_row(cx, None);
	}

	fn renegotiate_row(&self, cx: &mut UiCx<'_>, index: Option<i32>) {
		frame_popup(cx, |cx, deals_popup| {
			let (me, other) = (self.me(cx), self.other(cx));
			let (my_index, other_index) = (me as u32 as usize, other as u32 as usize);
			let mut row = index.unwrap_or_else(|| {
				let line = self.line_height(cx);
				checked_div(self.y - 0x1cc, line, FUNCTION) + self.form(cx).first_deal
			});
			let mut theirs_head = cx.gs.players[other_index].active_deals[my_index].head;
			let mut ours_head = cx.gs.players[my_index].active_deals[other_index].head;
			while let (Some(theirs), Some(ours)) = (theirs_head, ours_head) {
				let theirs_items =
					cx.gs.players[other_index].active_deals[my_index].nodes[theirs].item[1];
				let ours_items =
					cx.gs.players[my_index].active_deals[other_index].nodes[ours].item[1];
				let deal_rows = theirs_items.max(ours_items);
				if row < deal_rows {
					self.renegotiate(cx, deals_popup, theirs, ours);
					break;
				}
				row -= deal_rows;
				let screen = self.me(cx);
				for _ in 0..(theirs_items as u32).wrapping_add(1) as i32 {
					theirs_head = cx.gs.players[other_index].next_deal_node(screen, theirs_head);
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
		let (other, screen) = (self.other(cx), self.me(cx));
		let (other_index, s) = (other as u32 as usize, screen as u32 as usize);
		let mut total = 0;
		let mut theirs_head = cx.gs.players[other_index].first_deal_node(screen);
		let mut ours_head = cx.gs.players[s].first_deal_node(other);
		while let (Some(theirs), Some(ours)) = (theirs_head, ours_head) {
			let theirs_items = cx.gs.players[other_index].active_deals[s].nodes[theirs].item[1];
			let ours_items = cx.gs.players[s].active_deals[other_index].nodes[ours].item[1];
			total += theirs_items.max(ours_items);
			for _ in 0..(theirs_items as u32).wrapping_add(1) as i32 {
				theirs_head = cx.gs.players[other_index].next_deal_node(screen, theirs_head);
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
		let form = self.form(cx);
		if form.mode != 2 || form.trade_state != DiplomacyWindow::NEW_DEAL {
			return;
		}
		let (me, other) = (self.me(cx), self.other(cx));
		if self.person(cx) {
			if self.multiplayer(cx) {
				mp_send_trade_update(cx, other, 0, 0, 0, 2, -1);
				return;
			}
			cx.gs.players[me as u32 as usize].hotseat_their_offers[other as u32 as usize].clear();
			cx.gs.players[other as u32 as usize].hotseat_their_offers[me as u32 as usize].clear();
		} else if self.form(cx).meeting != 0 {
			return self.leave_meeting(cx);
		} else {
			self.say(cx, reply::ASKS_FOR_PROPOSAL, 0);
		}
		self.clear_table(cx);
		self.assemble(cx);
		self.reset_choices(cx);
	}

	fn has_deals(&self, cx: &UiCx<'_>) -> bool {
		let (me, other) = (self.me(cx) as u32 as usize, self.other(cx) as u32 as usize);
		cx.gs.players[me].active_deals[other].head.is_some()
			|| cx.gs.players[other].active_deals[me].head.is_some()
	}

	/// A list scrolled down while rows are left below its room.
	fn scroll_list_down(&self, cx: &mut UiCx<'_>, ours: bool) {
		let mut below = self.rows(cx, ours);
		let pixels = self.room(cx, 0x182, 0x193);
		let form = self.form(cx);
		let now = if ours {
			form.first_ours
		} else {
			form.first_theirs
		};
		let line = self.line_height(cx);
		below -= checked_div(pixels, line, FUNCTION);
		if now < below {
			let form = self.form_mut(cx);
			if ours {
				form.first_ours = now + 1;
			} else {
				form.first_theirs = now + 1;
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
		let shown = checked_div(0x50, line, FUNCTION);
		let below = self.offers(cx, side).count() - shown;
		if now < below {
			let form = self.form_mut(cx);
			match side {
				Side::Theirs => form.first_their_offer = now + 1,
				Side::Ours => form.first_our_offer = now + 1,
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
			self.say(cx, reply::ASKS_FOR_COUNTER, 0);
			self.reset_choices(cx);
			if !self.person(cx) {
				self.darken(cx);
			}
		} else if mode == 2 {
			let state = self.form(cx).trade_state;
			if state == DiplomacyWindow::NEW_DEAL {
				self.click_table(cx);
			} else if state == DiplomacyWindow::DEALS_IN_FORCE {
				self.click_deals(cx);
			}
		}
	}

	/// The advisors' foreign screen over the diplomacy screen, which then
	/// runs again.
	fn box_advisors(&self, cx: &mut UiCx<'_>) {
		if self.person(cx) || self.multiplayer(cx) {
			return;
		}
		dispatch::leave(cx, self.id, 1);
		self.form_mut(cx).is_open = 1;
		let advisors = cx.ui.advisors.id;
		AdvisorWindow::open_advisor(cx, advisors, 3);
		let the = cx.ui.diplomacy_window.id;
		DiplomacyWindow::run_form(cx, the, 2, None);
		window_show(cx, the, 0);
		window_show(cx, self.id, 0);
	}

	/// A person accepts the deal: sent in a network game; in a hotseat game
	/// the player's acceptance turned over, and with both players'
	/// the deal made.
	fn box_accept(&self, cx: &mut UiCx<'_>) {
		if !self.person(cx) {
			return;
		}
		let other = self.other(cx);
		if cx.gs.game.is_offline_mp == 0 {
			mp_send_accept_trade(cx, other);
			self.sound(cx, 0xb);
			return;
		}
		let screen = self.me(cx);
		let (s, other_index) = (screen as u32 as usize, other as u32 as usize);
		let in_game =
			|cx: &UiCx<'_>, player: i32| civ3_game::player::player::in_game(cx.gs, player);
		cx.gs.players[s].toggle_hotseat_accepted(other);
		if cx.gs.players[s].is_hotseat_accepted(other) != 0
			&& cx.gs.players[other_index].is_hotseat_accepted(screen) != 0
			&& in_game(cx, screen)
			&& in_game(cx, other)
		{
			cx.gs.players[s].toggle_hotseat_accepted(other);
			cx.gs.players[other_index].toggle_hotseat_accepted(screen);
			cx.gs.players[s].hotseat_offers_to(other).clear();
			cx.gs.players[other_index].hotseat_offers_to(screen).clear();
			self.make_deal(cx, true);
		}
		self.sound(cx, 0xb);
	}

	/// A person leaves the screen; false, as nothing is left to paint.
	fn box_leave(&self, cx: &mut UiCx<'_>) -> bool {
		if !self.person(cx) {
			return true;
		}
		if cx.gs.game.is_offline_mp != 0 {
			self.close(cx);
		} else {
			let other = self.other(cx);
			crate::net::senders::send_diplo_exit(cx, other, true);
		}
		false
	}

	/// A click on one of the screen's boxes; false where the screen was
	/// left.
	fn click_box(&self, cx: &mut UiCx<'_>) -> bool {
		let Some(hit) = spot_check(&self.form(cx).boxes, self.x, self.y) else {
			return true;
		};
		self.sound(cx, 0x1b);
		match hit.id as i32 {
			DiplomacyWindow::CLEAR_TABLE_BOX => self.box_clear(cx),
			DiplomacyWindow::NEW_DEAL_BOX => {
				let form = self.form(cx);
				if form.mode == 2
					&& form.trade_state == DiplomacyWindow::DEALS_IN_FORCE
					&& self.has_deals(cx)
				{
					self.form_mut(cx).trade_state = DiplomacyWindow::NEW_DEAL;
				}
			}
			DiplomacyWindow::ACTIVE_DEALS_BOX => {
				let form = self.form(cx);
				if form.mode == 2
					&& form.trade_state == DiplomacyWindow::NEW_DEAL
					&& self.has_deals(cx)
				{
					self.form_mut(cx).trade_state = DiplomacyWindow::DEALS_IN_FORCE;
				}
			}
			DiplomacyWindow::OURS_UP_BOX => {
				if self.form(cx).first_ours > 0 {
					self.form_mut(cx).first_ours -= 1;
				}
			}
			DiplomacyWindow::OURS_DOWN_BOX => self.scroll_list_down(cx, true),
			DiplomacyWindow::THEIRS_UP_BOX => {
				if !self.person(cx) && self.form(cx).first_theirs > 0 {
					self.form_mut(cx).first_theirs -= 1;
				}
			}
			DiplomacyWindow::THEIRS_DOWN_BOX => {
				if !self.person(cx) {
					self.scroll_list_down(cx, false);
				}
			}
			DiplomacyWindow::TABLE_BOX => self.box_table(cx),
			DiplomacyWindow::THEIR_OFFERS_UP_BOX => {
				if self.form(cx).first_their_offer > 0 {
					self.form_mut(cx).first_their_offer -= 1;
				}
			}
			DiplomacyWindow::THEIR_OFFERS_DOWN_BOX => self.scroll_offers_down(cx, Side::Theirs),
			DiplomacyWindow::OUR_OFFERS_UP_BOX => {
				let form = self.form_mut(cx);
				if form.trade_state == DiplomacyWindow::NEW_DEAL {
					if form.first_our_offer > 0 {
						form.first_our_offer -= 1;
					}
				} else if form.first_deal > 0 {
					form.first_deal -= 1;
				}
			}
			DiplomacyWindow::OUR_OFFERS_DOWN_BOX => {
				if self.form(cx).trade_state == DiplomacyWindow::NEW_DEAL {
					self.scroll_offers_down(cx, Side::Ours);
				} else {
					let below = self.deals_rows(cx);
					let now = self.form(cx).first_deal;
					let line = self.line_height(cx);
					if now < below - checked_div(0x50, line, FUNCTION) {
						self.form_mut(cx).first_deal = now + 1;
					}
				}
			}
			DiplomacyWindow::ADVISOR_HEAD_BOX => self.box_advisors(cx),
			DiplomacyWindow::ADVISOR_WORDS_BOX => {
				// The foreign advisor's word again.
				if !self.person(cx) {
					self.form_mut(cx).advice_stays = 0;
					let other = self.other(cx);
					AdvisorAi::next_diplo_message(cx, other);
					self.sound(cx, 0x13);
				}
			}
			DiplomacyWindow::ACCEPT_BOX => self.box_accept(cx),
			DiplomacyWindow::SEND_BOX => return self.box_leave(cx),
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
		if !self.person(cx) {
			return;
		}
		if cx.gs.game.is_offline_mp != 0 {
			return;
		}
		let radio = &cx.es.sprites[radio_button_sprite(cx)];
		let (width, height) = (radio.width as u32, radio.height as u32);
		if self.x < 0x31c || self.x >= width.wrapping_add(0x31c) as i32 {
			return;
		}
		if self.y >= 0x286 || self.y < 0x280u32.wrapping_sub(height.wrapping_mul(3)) as i32 {
			return;
		}
		let from_top = (self.y as u32)
			.wrapping_add(height.wrapping_mul(3))
			.wrapping_sub(0x280);
		let chosen = checked_div(from_top as i32, height.wrapping_add(2) as i32, FUNCTION);
		let form = self.form_mut(cx);
		form.hovered_expression = chosen;
		form.expression = chosen;
		let (screen, other) = (self.me(cx), self.other(cx));
		crate::net::senders::send_diplo_adjust_mood(cx, screen, other, chosen);
	}
}

/// The radio buttons' first sprite (radio_button_sprites, the round
/// buttons' last three).
fn radio_button_sprite(cx: &UiCx<'_>) -> SpriteRef {
	cx.ui.round_button_sprites[6]
}

impl DiplomacyWindow {
	fn begin_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> Click {
		let f = cx.ui.windows.part_mut::<DiplomacyWindow>(id);
		f.advice_shade = 0;
		f.advice_fades = 0;
		f.advice_time = civ3_core::timer::milliseconds();
		Click { id, x, y }
	}

	/// The phone already knows the reply. Queuing a pointer click here
	/// could select a different reply when the conversation advances.
	pub(crate) fn select_reply(cx: &mut UiCx<'_>, id: WindowId, choice: i32) {
		let click = Self::begin_click(cx, id, 0, 0);
		if !click.person(cx)
			&& click
				.available_choices(cx)
				.is_some_and(|items| items.iter().any(|c| c[0] == choice))
		{
			click.say_choice(cx, choice);
			dispatch::on_redraw(cx, id);
		}
	}

	/// Touch lists scroll independently of the original form. Resolve the
	/// selection by its position in the full list, including off-screen rows.
	pub(crate) fn select_trade_row(
		cx: &mut UiCx<'_>,
		id: WindowId,
		ours: bool,
		category: Option<usize>,
		row: i32,
	) {
		let click = Self::begin_click(cx, id, 0, 0);
		let f = click.form(cx);
		if f.mode != 2 || row < 0 {
			return;
		}
		if f.trade_state == Self::DEALS_IN_FORCE && category.is_none() {
			click.sound(cx, 0x15);
			click.renegotiate_row(cx, Some(row));
		} else if f.trade_state == Self::NEW_DEAL && (ours || !click.person(cx)) {
			if let Some(k) = category {
				if click.is_open(cx, ours, k) && row < click.count(cx, ours, k) {
					click.click_item(cx, ours, k, row + 1);
				}
			} else if ours {
				click.take_back_ours(cx, row);
			} else {
				click.take_back_theirs(cx, row);
			}
		}
		dispatch::on_redraw(cx, id);
	}

	/// A click on the screen (0x00507600, its slot 0x74; C3X's
	/// DiploForm_handle_left_click), at (x, y) of its 1024 by 768: the
	/// advisor's words stand anew, the click is handled, and, unless the
	/// screen was left, a click on the expressions' radio buttons is taken
	/// and the screen painted.
	pub fn left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let click = Self::begin_click(cx, id, x, y);
		if !click.run(cx) {
			return;
		}
		click.click_expression(cx);
		dispatch::on_redraw(cx, id);
	}

	/// The screen's window run (0x0050d810): its slot 0x110 with `flags`, 0
	/// and `other`; its result.
	pub fn run_form(cx: &mut UiCx<'_>, id: WindowId, flags: u32, other: Option<WindowId>) -> u32 {
		dispatch::set_modal(cx, id, flags, None, other) as u32
	}

	/// Whether the other party is played by a person (0x0051cad0).
	pub fn other_is_person(cx: &UiCx<'_>, id: WindowId) -> bool {
		let other = cx.ui.windows.part::<DiplomacyWindow>(id).other;
		let player_id = cx.gs.players[other as u32 as usize].id;
		cx.gs.game.human_players & 1u32.wrapping_shl((player_id & 31) as u32) != 0
	}
}
