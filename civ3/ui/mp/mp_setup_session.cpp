// The setup screen's life and its static objects
// (civ3/include/civ3/ui/mp_setup_screen.h): the screen, its pickers and the
// players' records.

#include "platform/lifetime.h"
#include "civ3/net/state.h"
#include "civ3/crt/host.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/window.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/code.h"
#include "civ3/game/map.h"
#include "civ3/ui/mp_setup_screen.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_load.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// The players' records' destructor, which the vector iterators call: an
// empty one that the linker folded with the scenario records' base's.
const crt::ElementFunction record_destruct =
	::civ3::code_of<&::civ3::engine::biq_record_destruct>().as<void(gaddr<void>)>();

void construct_sprites(const Sprite& first) {
	crt::eh_vector_constructor_iterator(first.ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
}
void destruct_sprites(const Sprite& first) {
	crt::eh_vector_destructor_iterator(first.ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
}
void construct_slots(const MpSetupSlot& first, int32_t count) {
	crt::eh_vector_constructor_iterator(first.ptr(), MpSetupSlot::size, count, ::civ3::code_of<&::civ3::ui::mp_setup_slot_construct>(), ::civ3::code_of<&::civ3::ui::mp_setup_slot_destruct>());
}
void destruct_slots(const MpSetupSlot& first, int32_t count) {
	crt::eh_vector_destructor_iterator(first.ptr(), MpSetupSlot::size, count, ::civ3::code_of<&::civ3::ui::mp_setup_slot_destruct>());
}

// The chat field's destructor, inlined: its vtables, its own destroy, its
// caret's timer and its scroll bar's (whose buttons' destructors it
// calls), and its form's.
void destruct_text_field(const TextField& field) {
	set_form_vtables(field.as<civ3::Form>(), CIV3_VTABLE(edit_field_vtable), CIV3_VTABLE(edit_field_surface_vtable));
	civ3::ui::text_field_destroy(field);
	civ3::engine::timer_destruct(field.blink_timer());
	const ScrollBar bar = field.scroll_bar();
	set_form_vtables(bar.as<civ3::Form>(), CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	civ3::ui::scroll_bar_reset(bar);
	destruct_button(bar.last());
	destruct_button(bar.first());
	civ3::engine::form_destruct(bar.as<civ3::Form>());
	civ3::engine::form_destruct(field.as<civ3::Form>());
}

} // namespace

MpSession mp_session_construct(MpSession self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	construct_sprites(self.limits_sprites()[0]);
	construct_button(self.limits_button());
	construct_slots(self.settings()[0], 11);
	construct_button(self.close_button());
	construct_sprite(self.background());
	construct_sprites(self.ready_sprites()[0]);
	construct_sprites(self.unknown_sprites_25898()[0]);
	construct_sprites(self.unknown_sprites_2591c()[0]);
	civ3::engine::surface_construct(self.surface());
	crt::eh_vector_constructor_iterator(self.ready_buttons()[0].ptr(), Button::size, 8, ::civ3::code_of<&::civ3::ui::button_construct>(), ::civ3::code_of<&::civ3::ui::button_destruct>());
	construct_slots(self.civs()[0], 8);
	construct_slots(self.players()[0], 8);
	civ3::ui::text_field_construct(self.chat_field());
	construct_scroll_bar(self.messages_bar());
	construct_scroll_bar(self.rules_bar());
	set_form_vtables(self.as<civ3::Form>(), CIV3_VTABLE(mp_session_vtable), CIV3_VTABLE(mp_session_surface_vtable));
	return self;
}

void mp_session_destruct(MpSession self) {
	set_form_vtables(self.as<civ3::Form>(), CIV3_VTABLE(mp_session_vtable), CIV3_VTABLE(mp_session_surface_vtable));
	destruct_scroll_bar(self.rules_bar());
	destruct_scroll_bar(self.messages_bar());
	destruct_text_field(self.chat_field());
	destruct_slots(self.players()[0], 8);
	destruct_slots(self.civs()[0], 8);
	crt::eh_vector_destructor_iterator(self.ready_buttons()[0].ptr(), Button::size, 8, ::civ3::code_of<&::civ3::ui::button_destruct>());
	civ3::engine::surface_destruct(self.surface());
	destruct_sprites(self.unknown_sprites_2591c()[0]);
	destruct_sprites(self.unknown_sprites_25898()[0]);
	destruct_sprites(self.ready_sprites()[0]);
	destruct_sprite(self.background());
	button_destruct(self.close_button());
	destruct_slots(self.settings()[0], 11);
	button_destruct(self.limits_button());
	destruct_sprites(self.limits_sprites()[0]);
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

MpSession mp_session_delete(MpSession self, int32_t flags) {
	mp_session_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

MpSession mp_session_delete_from_surface(Surface surface, int32_t flags) {
	return mp_session_delete(Form::from_surface(surface).as<MpSession>(), flags);
}

MpSetupSlot mp_setup_slot_construct(MpSetupSlot self) {
	civ3::ui::picker_construct(self.as<civ3::Picker>());
	self.picker().vtable() = CIV3_VTABLE(mp_setup_slot_vtable);
	self.id() = 0;
	return self;
}

void mp_setup_slot_destruct(MpSetupSlot self) {
	self.picker().vtable() = CIV3_VTABLE(mp_setup_slot_vtable);
	self.id() = 0;
	civ3::ui::picker_destruct(self.as<civ3::Picker>());
}

mp_player::Record mp_player_record_construct(mp_player::Record self) {
	self.id() = 0;
	for (const auto& text : {self.name().ptr(), self.formal_name().ptr(), self.noun().ptr(), self.adjective().ptr(),
	                         self.title().ptr()})
		::civ3::Bytes(text).at<uint8_t>(0) = 0;
	self.gender() = 0;
	self.unknown_51c().bytes()[0] = 0;
	self.slot() = -1;
	self.ready() = 0;
	self.unknown_628() = 2;
	self.civ() = -1;
	self.kind() = mp_player::open;
	self.player() = 1;
	self.repeat_unit_production() = 0;
	return self;
}

int32_t mp_session_player_limit() {
	const int32_t civs = civ3::the_scenario().civilization_count() - 1;
	return std::min(civ3::the_map().civ_count().get(), civs);
}

void mp_player_record_swap(mp_player::Record self, mp_player::Record other) {
	std::array<uint8_t, mp_player::size> held;
	std::memcpy(held.data(), civ3::bytes_of(other).contiguous_data(), held.size()); // raw: the destination is a host array
	civ3::bytes_of(other).copy(civ3::bytes_of(self), held.size());
	civ3::bytes_of(self).copy(held.data(), held.size());
}

namespace {

bool played(int32_t kind) {
	return kind == mp_player::remote || kind == mp_player::person || kind == mp_player::ai;
}
bool unplayed(int32_t kind) { return kind == mp_player::open || kind == mp_player::closed; }

} // namespace

void mp_sort_player_records() {
	const MpSession screen = the_mp_session();
	const Scenario scenario = civ3::the_scenario();
	const auto record = [&](int32_t k) { return mp_player::record(k); };
	const auto leaders = [&] {
		return civ3::the_scenario().leader_count() > 0 &&
		       civ3::the_scenario().first_human_player() > -1;
	};
	const auto leader = [&](int32_t k) {
		return biq::Leader(civ3::the_scenario().leaders().get().plus(k));
	};
	const auto swap = [&](int32_t a, int32_t b) { mp_player_record_swap(record(a), record(b)); };
	const auto limit = [&] {
		return std::min(civ3::the_map().civ_count().get(),
		                civ3::the_scenario().civilization_count() - 1);
	};
	// A new game's played slots moved before the open and closed ones, a
	// played one from the end each time with the first unplayed (whose
	// kinds the searches take without a bound: a kind of neither sort
	// stops the first one for good). Without a scenario's human leaders
	// their players swap in the scenario too, and the records take their
	// places' numbers; with them, the records' numbers [what: not known,
	// unknown_620] where they are set.
	int32_t a = 1, b = 8;
	if (!leaders()) {
		while (!screen.from_save() && a < b) {
			while (played(record(a).kind())) ++a;
			while (unplayed(record(b).kind()) && b > 0) --b;
			if (!unplayed(record(a).kind()) || !played(record(b).kind()) || b <= a) continue;
			if (screen.from_save()) break;
			scenario::swap_players(scenario, record(a).player().get(), record(b).player().get());
			swap(a, b);
			if (!leaders()) {
				record(a).player() = a;
				record(a).slot() = a;
				record(b).player() = b;
				record(b).slot() = b;
			}
		}
	} else if (!screen.from_save()) {
		while (a < b) {
			while (played(record(a).kind())) ++a;
			while (unplayed(record(b).kind()) && b > 0) --b;
			if (!unplayed(record(a).kind()) || !played(record(b).kind())) continue;
			if (a >= b) break;
			swap(a, b);
			if (record(a).slot() > 0) record(a).slot() = a;
			if (record(b).slot() > 0) record(b).slot() = b;
		}
	}
	for (;;) {
		if (leaders()) {
			// The played records in their players' order, by adjacent
			// swaps until none is made.
			bool sorted = true;
			for (int32_t i = 1; i < limit(); ++i) {
				const mp_player::Record r = record(i), next = record(i + 1);
				if (r.player() <= next.player() || !played(r.kind()) || !played(next.kind()) || screen.from_save()) continue;
				sorted = false;
				swap(i, i + 1);
				record(i).slot() = i;
				record(i + 1).slot() = i + 1;
			}
			if (sorted) break;
		} else {
			// A saved game's records with machines moved to their players'
			// places, until none moves.
			if (!screen.from_save()) break;
			bool placed = true;
			for (int32_t i = 1; i <= static_cast<int32_t>(mp_player::machines); ++i) {
				const mp_player::Record r = record(i);
				if (r.player() == i || r.id() == 0) continue;
				swap(i, r.player());
				placed = false;
			}
			if (placed) break;
		}
	}
	// With a scenario's human leaders, the scenario's leaders swapped so
	// that each played record's civilization has its slot's leader: the
	// first later leader of it moved to the slot.
	if (!leaders()) return;
	for (int32_t i = 1; i < limit(); ++i) {
		const mp_player::Record r = record(i);
		if (!played(r.kind())) continue;
		const int32_t civ = r.civ();
		if (leader(i - 1).civ() == civ) continue;
		for (int32_t j = i; j < civ3::the_scenario().leader_count(); ++j) {
			if (leader(j).civ() != civ) continue;
			scenario::swap_players(scenario, j, i - 1);
			break;
		}
	}
}

} // namespace civ3::ui

// The static constructor of the global mp_session (in the C runtime's
// table of initialisers), and its destructor registered.
uint32_t civ3::ui::mp_session_static_initialize() {
	mp_session_construct(civ3::the_mp_session());
	return platform::lifetime::on_exit(&civ3::ui::mp_session_static_destroy);
}

// That destructor, which exit calls.
void civ3::ui::mp_session_static_destroy() { mp_session_destruct(civ3::the_mp_session()); }

// A static object of no constructor and an empty destructor after the
// screen's [what: which global], whose destructor it registers.
uint32_t civ3::ui::mp_empty_static_initialize() { return platform::lifetime::on_exit(&civ3::ui::mp_empty_static_destroy); }
void civ3::ui::mp_empty_static_destroy() {}

// The players' records' static constructor: the 33 records constructed,
// and their destructor registered.
uint32_t civ3::ui::mp_player_records_static_initialize() {
	crt::eh_vector_constructor_iterator(mp_player::record(0).ptr(), mp_player::size, mp_player::count, ::civ3::code_of<&::civ3::ui::mp_player_record_construct>(), record_destruct);
	return platform::lifetime::on_exit(&civ3::ui::mp_player_records_static_destroy);
}

void civ3::ui::mp_player_records_static_destroy() {
	crt::eh_vector_destructor_iterator(mp_player::record(0).ptr(), mp_player::size, mp_player::count, record_destruct);
}

// The setup's slots of names emptied, in the C runtime's table of
// initialisers.
void civ3::ui::mp_slots_static_initialize() { mp_setup::clear_slots(); }

