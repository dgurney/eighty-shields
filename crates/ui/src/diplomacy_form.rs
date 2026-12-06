//! The diplomacy screen (C3X's DiploForm), the global diplomacy_form, on
//! which a player meets another's leader, reads their words and trades
//! with them; its lists of what can be traded, and its own list of what
//! the player can say.

use civ3_base::{Fields, FixedString, Handle, Vtable};
use civ3_engine::arena::ArenaAt;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{RegionMap, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::list_classes::NodeStore;
use civ3_game::player::TripleList;

use crate::engine::form::Form;
use crate::leader_art::LeaderArt;
use crate::text_field::TextField;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// A tradable item's name (the original's label pointer): none (null, which the
/// text buffer's check takes as its start), the item's generated name (the
/// original's -1, `TradableItem::generated_name`), or a line of the text
/// buffer.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum TradableLabel {
	#[default]
	None,
	Generated,
	Named(ArenaAt),
}
civ3_base::pointer_layout!(TradableLabel);

/// `civ3::TradableItem`, 0x0c bytes (C3X's TradableItem): an item of one of
/// the screen's lists of what can be traded.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct TradableItem {
	/// 0x00, its name, where the list has one
	#[hash(skip)]
	pub label: TradableLabel,
	/// 0x04, the player has it to trade
	pub ours: u8,
	/// 0x05, and can trade it
	pub ours_tradable: u8,
	/// 0x06, the same of the other party
	pub theirs: u8,
	/// 0x07
	pub theirs_tradable: u8,
	/// 0x08, the sides that have it on the table (DiplomacyForm::by_them,
	/// by_us)
	pub offered: u32,
}

impl TradableItem {
	pub const size: u32 = 0xc;
}

pub type MessageNodeRef = Handle<MessageNode>;

/// `civ3::ui::MessageNode` (message_node_vtable, 0x0066c250): the screen's
/// own copy of the rules' TripleNode, a node of the player's choices: a
/// message, its argument and the lines it takes, linked both ways.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct MessageNode {
	pub vtable: Vtable,
	/// 0x04
	pub item: [i32; 3],
	/// 0x10
	#[hash(skip)]
	pub next: Option<MessageNodeRef>,
	/// 0x14
	#[hash(skip)]
	pub prev: Option<MessageNodeRef>,
}

impl MessageNode {
	pub const class_vtable: Vtable = civ3_base::vtable!(message_node_vtable);
}

/// `civ3::ui::MessageList` (message_list_vtable, 0x0066c24c): the screen's
/// own copy of the rules' TripleList, the player's choices. It keeps its
/// nodes, and its links are handles into them.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct MessageList {
	pub vtable: Vtable,
	/// 0x04
	pub count: i32,
	/// 0x08
	#[hash(skip)]
	pub head: Option<MessageNodeRef>,
	/// 0x0c
	#[hash(skip)]
	pub tail: Option<MessageNodeRef>,
	/// The list's nodes, which only it points to.
	#[hash(skip)]
	pub nodes: NodeStore<MessageNode>,
}

impl MessageList {
	pub const class_vtable: Vtable = civ3_base::vtable!(message_list_vtable);
}

/// `civ3::DiplomacyForm` (vtable diplomacy_form_vtable, 0x0066c0d8; its
/// surface's diplomacy_form_surface_vtable, 0x0066c0c4), 0x3a14 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct DiplomacyForm {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574, the paths its pictures and words were read from last
	/// (`Path`), which a load reads again only where the scenario resolves
	/// them otherwise
	pub paths: [FixedString<0x104>; 9],
	/// 0x0e98, the other party, a player
	pub other: i32,
	/// 0x0e9c, the other's messages so far, which pick its line among a
	/// group's
	pub messages_said: i32,
	// Set as the screen draws itself whole, and as a part is drawn again: by
	// a move of the mouse the player's choices, their list, ours, the table
	// and the expressions, and the advisor's words at each step of their
	// fade. The idle (DiplomacyForm::show_drawn) puts those on the screen
	// and clears them.
	/// 0x0ea0
	pub drawn: u8,
	/// 0x0ea1
	pub drawn_choices: u8,
	/// 0x0ea2
	pub drawn_theirs: u8,
	/// 0x0ea3
	pub drawn_ours: u8,
	/// 0x0ea4
	pub drawn_table: u8,
	/// 0x0ea5
	pub drawn_advice: u8,
	/// 0x0ea6
	pub drawn_expressions: u8,
	/// 0x0ea7, while the screen is open (the global diplomacy_form_is_open)
	pub is_open: u8,
	/// 0x0ea8, while the two meet [guess]: their deals end as it closes
	pub meeting: u8,
	#[hash(skip)]
	pub pad3: [u8; 3],
	/// 0x0eac, 5 the player declares war, 1 the other takes offence [guess]
	pub outcome: i32,
	// What the mouse is over, or -1: the row of the player's choices that the
	// choice starts at, the rows shown of our list and of theirs, and the
	// table's rows of their offers and of ours.
	/// 0x0eb0
	pub hovered_choice: i32,
	/// 0x0eb4
	pub hovered_ours: i32,
	/// 0x0eb8
	pub hovered_theirs: i32,
	/// 0x0ebc
	pub hovered_their_offer: i32,
	/// 0x0ec0
	pub hovered_our_offer: i32,
	// The first rows shown: of our list and theirs, of their offers and ours
	// on the table (cleared as it closes), and of the deals in force.
	/// 0x0ec4
	pub first_ours: i32,
	/// 0x0ec8
	pub first_theirs: i32,
	/// 0x0ecc
	pub first_their_offer: i32,
	/// 0x0ed0
	pub first_our_offer: i32,
	/// 0x0ed4
	pub first_deal: i32,
	/// 0x0ed8, C3X's; 2 keeps the offers as it closes
	pub mode: i32,
	// The advisor's words: they stand for 5 s, or 15 after the AI's answer,
	// then fade out in steps of 50 ms for the next.
	/// 0x0edc, timeGetTime's at the fade's start or last step
	pub fade_time: u32,
	/// 0x0ee0, the grey of the advisor's words, by its low byte
	pub advice_shade: i32,
	/// 0x0ee4, timeGetTime's as the advisor spoke
	pub advice_time: u32,
	/// 0x0ee8, while the words fade
	pub advice_fades: u8,
	/// 0x0ee9, the table holds what the AI proposes; cleared as it closes
	pub their_proposal: u8,
	#[hash(skip)]
	pub pad6: [u8; 2],
	/// 0x0eec, 1 while the two trade, 2 while the table shows their deals in
	/// force
	pub trade_state: i32,
	/// 0x0ef0, timeGetTime's as the leader's art was drawn last, which its
	/// next draw takes
	pub leader_time: u32,
	/// 0x0ef4, 1 from the AI's answer (DiplomacyForm::ai_answer), else 0
	pub advice_stays: i32,
	/// 0x0ef8, the box (`Box`) the mouse was over at its last move, or -1
	pub hovered_box: i32,
	/// 0x0efc, what the player can still ask, by message from
	/// first_refusable: 1 until the AI refuses it
	pub can_say: [u8; 7],
	// The lists of what each side can trade, by category (`Category`):
	// whether it is expanded, opened on each side, and the items of each
	// side that it has and has not offered.
	/// 0x0f03
	pub expanded: [u8; 11],
	/// 0x0f0e
	pub our_open: [u8; 11],
	/// 0x0f19
	pub their_open: [u8; 11],
	/// 0x0f24
	pub our_counts: [i32; 11],
	/// 0x0f50
	pub their_counts: [i32; 11],
	/// 0x0f7c, the mouse has the Civilopedia's cursor
	pub book_cursor: u8,
	#[hash(skip)]
	pub pad9: [u8; 3],
	/// 0x0f80, the offers on the table by player (C3X's TradeOfferList; an
	/// offer is a kind, an id and an amount): theirs
	#[hash(skip)]
	pub their_offers: [TripleList; 32],
	/// 0x1180, and ours
	#[hash(skip)]
	pub our_offers: [TripleList; 32],
	/// 0x1380, what the player can say: a message, its argument and the
	/// lines it takes
	#[hash(skip)]
	pub our_choices: MessageList,
	// The other party's words: the message, its argument and the lines it
	// takes.
	/// 0x1390
	pub their_message: i32,
	/// 0x1394
	pub their_message_arg: i32,
	/// 0x1398
	pub their_message_lines: i32,
	/// 0x139c, the categories' names, 11, an array of the heap or null
	#[hash(skip)]
	pub categories: Option<Vec<TradableItem>>,
	/// 0x13a0, each category's items (C3X's tradable_diplo_agreements to
	/// tradable_units), each an array of the heap or null; the cities' and
	/// the units' are 0x200 and 0x2000 by id, each with the generated name
	/// from the start-up
	#[hash(skip)]
	pub items: [Option<Vec<TradableItem>>; 11],
	/// 0x13cc, the names of the AI's moods (C3X's attitudes), lines of the
	/// text buffer or null
	#[hash(skip)]
	pub moods: [Option<ArenaAt>; 5],
	/// 0x13e0, its 16 boxes that the mouse is told in (`Box`)
	#[hash(skip)]
	pub boxes: RegionMap,
	// Its pictures (C3X's names): the screen's by what it shows, the lists'
	// arrows and the categories' icons.
	/// 0x1440, talk_offer_img
	#[hash(skip)]
	pub talk_art: Held<Sprite>,
	/// 0x146c, consider_img
	#[hash(skip)]
	pub proposal_art: Held<Sprite>,
	/// 0x1498, counter_img
	#[hash(skip)]
	pub trade_art: Held<Sprite>,
	/// 0x14c4
	#[hash(skip)]
	pub up_arrow: Held<Sprite>,
	/// 0x14f0
	#[hash(skip)]
	pub down_arrow: Held<Sprite>,
	/// 0x151c, MPcounter_img
	#[hash(skip)]
	pub person_art: Held<Sprite>,
	/// 0x1548, large_icons
	#[hash(skip)]
	pub expanded_icons: [Held<Sprite>; 11],
	/// 0x172c, small_icons
	#[hash(skip)]
	pub icons: [Held<Sprite>; 11],
	/// 0x1910, diplowinbox_img
	#[hash(skip)]
	pub advice_box: Held<Sprite>,
	/// 0x193c, which the leader's art is drawn into
	#[hash(skip)]
	pub leader_surface: Held<Surface>,
	/// 0x1bf4, the other party's animated head
	#[hash(skip)]
	pub leader: LeaderArt,
	// A network game's expressions [guess: of the player's leader head]: the
	// one chosen and the one under the mouse (-1 for none), of happy (0),
	// neutral and angry.
	/// 0x2068
	pub expression: i32,
	/// 0x206c
	pub hovered_expression: i32,
	/// 0x2070, the network chat
	#[hash(skip)]
	pub chat: Embedded<TextField>,
}

impl DiplomacyForm {
	pub const size: u32 = 0x3a14;
	pub const class_vtable: Vtable = civ3_base::vtable!(diplomacy_form_vtable);
	pub const surface_class: Vtable = civ3_base::vtable!(diplomacy_form_surface_vtable);

	// The categories of what can be traded (C3X's TradableItemKind), which
	// are an offer's kinds too (DiplomacyForm::Category).
	pub const treaties: i32 = 0;
	pub const alliances: i32 = 1;
	pub const embargoes: i32 = 2;
	pub const maps: i32 = 3;
	pub const contacts: i32 = 4;
	pub const strategic_resources: i32 = 5;
	pub const luxuries: i32 = 6;
	pub const gold: i32 = 7;
	pub const technologies: i32 = 8;
	pub const cities: i32 = 9;
	pub const units: i32 = 10;
	pub const category_count: i32 = 11;

	// Its boxes by id, as its start-up makes them (DiplomacyForm::Box): the
	// table's three tabs, the arrows of our list and of theirs, the table
	// and the arrows of their offers and of ours, the advisor's head and
	// words, and the two buttons of a network game.
	pub const clear_table_box: i32 = 0;
	pub const new_deal_box: i32 = 1;
	pub const active_deals_box: i32 = 2;
	pub const ours_up_box: i32 = 3;
	pub const ours_down_box: i32 = 4;
	pub const theirs_up_box: i32 = 5;
	pub const theirs_down_box: i32 = 6;
	pub const table_box: i32 = 7;
	pub const their_offers_up_box: i32 = 8;
	pub const their_offers_down_box: i32 = 9;
	pub const our_offers_up_box: i32 = 10;
	pub const our_offers_down_box: i32 = 11;
	pub const advisor_head_box: i32 = 12;
	pub const advisor_words_box: i32 = 13;
	pub const accept_box: i32 = 14;
	pub const send_box: i32 = 15;

	// `paths`' pictures and words, in the order the form keeps them
	// (DiplomacyForm::Path).
	pub const advice_box_path: usize = 0;
	pub const proposal_art_path: usize = 1;
	pub const trade_art_path: usize = 2;
	pub const down_arrow_path: usize = 3;
	pub const person_art_path: usize = 4;
	pub const talk_art_path: usize = 5;
	pub const words_path: usize = 6;
	pub const up_arrow_path: usize = 7;
	pub const icons_path: usize = 8;

	// trade_state's values (DiplomacyForm::TradeState).
	pub const new_deal: i32 = 1;
	pub const deals_in_force: i32 = 2;
	// TradableItem::offered's bits (DiplomacyForm::Offered).
	pub const by_them: u32 = 1;
	pub const by_us: u32 = 2;
	/// The first of the player's messages that the AI can refuse for good
	/// (`can_say`).
	pub const first_refusable: i32 = 0x41;
	/// The vtable's slots: its drawing, and its last, which leaves the
	/// window (DiplomacyForm::leave: with 1 the leader's art stays).
	pub const draw_slot: u32 = 0x58;
	pub const leave_slot: u32 = 0x170;
	/// The offset of its boxes' hover timer in the window, by which the
	/// event sink finds it.
	pub const boxes_timer_at: u32 = 0x1400;

	/// The items of a category, where its list is made: none for another
	/// than the 11.
	pub fn items_of(&self, category: i32) -> Option<&Vec<TradableItem>> {
		self.items.get(usize::try_from(category).ok()?)?.as_ref()
	}

	/// An item of a category, where its list holds it.
	pub fn item(&self, category: i32, id: i32) -> Option<&TradableItem> {
		self.items_of(category)?.get(usize::try_from(id).ok()?)
	}

	pub fn item_mut(&mut self, category: i32, id: i32) -> Option<&mut TradableItem> {
		self.items
			.get_mut(usize::try_from(category).ok()?)?
			.as_mut()?
			.get_mut(usize::try_from(id).ok()?)
	}
}

impl WindowClass for DiplomacyForm {
	const CLASS: ClassId = ClassId::DiplomacyForm;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let talk_art = sprite();
		let proposal_art = sprite();
		let trade_art = sprite();
		let up_arrow = sprite();
		let down_arrow = sprite();
		let person_art = sprite();
		let expanded_icons = std::array::from_fn(|_| sprite());
		let icons = std::array::from_fn(|_| sprite());
		let advice_box = sprite();
		let leader_surface = Held(es.surfaces.insert(Surface::default()));
		let leader = LeaderArt::zeroed(es);
		let chat = windows.make::<TextField>(es);
		Self {
			form,
			paths: [FixedString::new(); 9],
			other: 0,
			messages_said: 0,
			drawn: 0,
			drawn_choices: 0,
			drawn_theirs: 0,
			drawn_ours: 0,
			drawn_table: 0,
			drawn_advice: 0,
			drawn_expressions: 0,
			is_open: 0,
			meeting: 0,
			pad3: [0; 3],
			outcome: 0,
			hovered_choice: 0,
			hovered_ours: 0,
			hovered_theirs: 0,
			hovered_their_offer: 0,
			hovered_our_offer: 0,
			first_ours: 0,
			first_theirs: 0,
			first_their_offer: 0,
			first_our_offer: 0,
			first_deal: 0,
			mode: 0,
			fade_time: 0,
			advice_shade: 0,
			advice_time: 0,
			advice_fades: 0,
			their_proposal: 0,
			pad6: [0; 2],
			trade_state: 0,
			leader_time: 0,
			advice_stays: 0,
			hovered_box: 0,
			can_say: [0; 7],
			expanded: [0; 11],
			our_open: [0; 11],
			their_open: [0; 11],
			our_counts: [0; 11],
			their_counts: [0; 11],
			book_cursor: 0,
			pad9: [0; 3],
			their_offers: std::array::from_fn(|_| TripleList::default()),
			our_offers: std::array::from_fn(|_| TripleList::default()),
			our_choices: MessageList::default(),
			their_message: 0,
			their_message_arg: 0,
			their_message_lines: 0,
			categories: None,
			items: std::array::from_fn(|_| None),
			moods: [None; 5],
			boxes: RegionMap::default(),
			talk_art,
			proposal_art,
			trade_art,
			up_arrow,
			down_arrow,
			person_art,
			expanded_icons,
			icons,
			advice_box,
			leader_surface,
			leader,
			expression: 0,
			hovered_expression: 0,
			chat,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.chat.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in [
			self.talk_art,
			self.proposal_art,
			self.trade_art,
			self.up_arrow,
			self.down_arrow,
			self.person_art,
		]
		.iter()
		.chain(&self.expanded_icons)
		.chain(&self.icons)
		.chain([&self.advice_box])
		{
			es.sprites.remove(sprite.0);
		}
		es.surfaces.remove(self.leader_surface.0);
		self.leader.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(TradableItem::LAYOUT.size, TradableItem::size);
		assert_eq!(original_offset!(TradableItem, "offered"), 0x08);
		assert_eq!(MessageNode::LAYOUT.size, 0x18);
		assert_eq!(MessageList::LAYOUT.size, 0x10);
		assert_eq!(DiplomacyForm::LAYOUT.size, DiplomacyForm::size);
		for (path, at) in [
			("paths", 0x0574),
			("other", 0x0e98),
			("messages_said", 0x0e9c),
			("drawn", 0x0ea0),
			("drawn_expressions", 0x0ea6),
			("is_open", 0x0ea7),
			("meeting", 0x0ea8),
			("outcome", 0x0eac),
			("hovered_choice", 0x0eb0),
			("hovered_our_offer", 0x0ec0),
			("first_ours", 0x0ec4),
			("first_deal", 0x0ed4),
			("mode", 0x0ed8),
			("fade_time", 0x0edc),
			("advice_shade", 0x0ee0),
			("advice_time", 0x0ee4),
			("advice_fades", 0x0ee8),
			("their_proposal", 0x0ee9),
			("trade_state", 0x0eec),
			("leader_time", 0x0ef0),
			("advice_stays", 0x0ef4),
			("hovered_box", 0x0ef8),
			("can_say", 0x0efc),
			("expanded", 0x0f03),
			("our_open", 0x0f0e),
			("their_open", 0x0f19),
			("our_counts", 0x0f24),
			("their_counts", 0x0f50),
			("book_cursor", 0x0f7c),
			("their_offers", 0x0f80),
			("our_offers", 0x1180),
			("our_choices", 0x1380),
			("their_message", 0x1390),
			("their_message_arg", 0x1394),
			("their_message_lines", 0x1398),
			("categories", 0x139c),
			("items", 0x13a0),
			("moods", 0x13cc),
			("boxes", 0x13e0),
			("talk_art", 0x1440),
			("proposal_art", 0x146c),
			("trade_art", 0x1498),
			("up_arrow", 0x14c4),
			("down_arrow", 0x14f0),
			("person_art", 0x151c),
			("expanded_icons", 0x1548),
			("icons", 0x172c),
			("advice_box", 0x1910),
			("leader_surface", 0x193c),
			("leader", 0x1bf4),
			("expression", 0x2068),
			("hovered_expression", 0x206c),
			("chat", 0x2070),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&DiplomacyForm::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(
			original_offset!(DiplomacyForm, "boxes") + 0x20,
			DiplomacyForm::boxes_timer_at
		);
	}
}
