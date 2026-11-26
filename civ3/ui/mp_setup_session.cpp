// The setup screen's life and its static objects
// (civ3/include/civ3/ui/mp_setup_screen.h): the screen, its pickers and the
// players' records.

#include "civ3/crt/host.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/timer.h"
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


namespace civ3::ui {

namespace {

// The players' records' destructor, which the vector iterators call: an
// empty one that the linker folded with the scenario records' base's.
const crt::ElementFunction record_destruct =
	::civ3::code_of<&::civ3::engine::biq_record_destruct>().as<void(gaddr<void>), Convention::thiscall>();

void construct_sprites(rc::Cpu& c, const Sprite& first) {
	direct<crt::eh_vector_constructor_iterator>(c, first.ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(),
	                                            ::civ3::code_of<&::civ3::engine::sprite_destruct>());
}
void destruct_sprites(rc::Cpu& c, const Sprite& first) {
	direct<crt::eh_vector_destructor_iterator>(c, first.ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
}
void construct_slots(rc::Cpu& c, const MpSetupSlot& first, int32_t count) {
	direct<crt::eh_vector_constructor_iterator>(c, first.ptr(), MpSetupSlot::size, count,
	                                            ::civ3::code_of<&::civ3::ui::mp_setup_slot_construct>(), ::civ3::code_of<&::civ3::ui::mp_setup_slot_destruct>());
}
void destruct_slots(rc::Cpu& c, const MpSetupSlot& first, int32_t count) {
	direct<crt::eh_vector_destructor_iterator>(c, first.ptr(), MpSetupSlot::size, count,
	                                           ::civ3::code_of<&::civ3::ui::mp_setup_slot_destruct>());
}

// The chat field's destructor, inlined: its vtables, its own destroy, its
// caret's timer and its scroll bar's (whose buttons' destructors it
// calls), and its form's.
void destruct_text_field(rc::Cpu& c, const TextField& field) {
	set_form_vtables(field.as<civ3::Form>(), CIV3_VTABLE(edit_field_vtable), CIV3_VTABLE(edit_field_surface_vtable));
	civ3::direct<civ3::ui::text_field_destroy>(c, field);
	civ3::direct<civ3::engine::timer_destruct>(c, field.blink_timer());
	const ScrollBar bar = field.scroll_bar();
	set_form_vtables(bar.as<civ3::Form>(), CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	civ3::direct<civ3::ui::scroll_bar_reset>(c, bar);
	destruct_button(c, bar.last());
	destruct_button(c, bar.first());
	civ3::direct<civ3::engine::form_destruct>(c, bar.as<civ3::Form>());
	civ3::direct<civ3::engine::form_destruct>(c, field.as<civ3::Form>());
}

} // namespace

MpSession mp_session_construct(rc::Cpu& c, MpSession self) {
	civ3::direct<civ3::engine::form_construct>(c, self.as<civ3::Form>());
	construct_sprites(c, self.limits_sprites()[0]);
	construct_button(c, self.limits_button());
	construct_slots(c, self.settings()[0], 11);
	construct_button(c, self.close_button());
	construct_sprite(c, self.background());
	construct_sprites(c, self.ready_sprites()[0]);
	construct_sprites(c, self.unknown_sprites_25898()[0]);
	construct_sprites(c, self.unknown_sprites_2591c()[0]);
	civ3::direct<civ3::engine::surface_construct>(c, self.surface());
	direct<crt::eh_vector_constructor_iterator>(c, self.ready_buttons()[0].ptr(), Button::size, 8,
	                                            ::civ3::code_of<&::civ3::ui::button_construct>(), ::civ3::code_of<&::civ3::ui::button_destruct>());
	construct_slots(c, self.civs()[0], 8);
	construct_slots(c, self.players()[0], 8);
	civ3::direct<civ3::ui::text_field_construct>(c, self.chat_field());
	construct_scroll_bar(c, self.messages_bar());
	construct_scroll_bar(c, self.rules_bar());
	set_form_vtables(self.as<civ3::Form>(), CIV3_VTABLE(mp_session_vtable), CIV3_VTABLE(mp_session_surface_vtable));
	return self;
}

void mp_session_destruct(rc::Cpu& c, MpSession self) {
	set_form_vtables(self.as<civ3::Form>(), CIV3_VTABLE(mp_session_vtable), CIV3_VTABLE(mp_session_surface_vtable));
	destruct_scroll_bar<true>(c, self.rules_bar());
	destruct_scroll_bar<true>(c, self.messages_bar());
	destruct_text_field(c, self.chat_field());
	destruct_slots(c, self.players()[0], 8);
	destruct_slots(c, self.civs()[0], 8);
	direct<crt::eh_vector_destructor_iterator>(c, self.ready_buttons()[0].ptr(), Button::size, 8,
	                                           ::civ3::code_of<&::civ3::ui::button_destruct>());
	civ3::direct<civ3::engine::surface_destruct>(c, self.surface());
	destruct_sprites(c, self.unknown_sprites_2591c()[0]);
	destruct_sprites(c, self.unknown_sprites_25898()[0]);
	destruct_sprites(c, self.ready_sprites()[0]);
	destruct_sprite(c, self.background());
	destruct_button_inline(c, self.close_button());
	destruct_slots(c, self.settings()[0], 11);
	destruct_button_inline(c, self.limits_button());
	destruct_sprites(c, self.limits_sprites()[0]);
	civ3::direct<civ3::engine::form_destruct>(c, self.as<civ3::Form>());
}

MpSession mp_session_delete(rc::Cpu& c, MpSession self, int32_t flags) {
	direct<mp_session_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

MpSession mp_session_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags) {
	return direct<mp_session_delete>(c, Form::from_surface(surface).as<MpSession>(), flags);
}

MpSetupSlot mp_setup_slot_construct(rc::Cpu& c, MpSetupSlot self) {
	civ3::direct<civ3::ui::picker_construct>(c, self.as<civ3::Picker>());
	self.picker().vtable() = CIV3_VTABLE(mp_setup_slot_vtable);
	self.id() = 0;
	return self;
}

void mp_setup_slot_destruct(rc::Cpu& c, MpSetupSlot self) {
	self.picker().vtable() = CIV3_VTABLE(mp_setup_slot_vtable);
	self.id() = 0;
	civ3::direct<civ3::ui::picker_destruct>(c, self.as<civ3::Picker>());
}

mp_player::Record mp_player_record_construct(rc::Cpu& c, mp_player::Record self) {
	self.id() = 0;
	for (const auto& text : {self.name().ptr(), self.formal_name().ptr(), self.noun().ptr(), self.adjective().ptr(),
	                         self.title().ptr()})
		::civ3::Bytes(c, text).at<uint8_t>(0) = 0;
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

int32_t mp_session_player_limit(rc::Cpu& c) {
	const int32_t civs = civ3::the_scenario(c).civilization_count() - 1;
	return std::min(civ3::the_map(c).civ_count().get(), civs);
}

void mp_player_record_swap(rc::Cpu&, mp_player::Record self, mp_player::Record other) {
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

void mp_sort_player_records(rc::Cpu& c) {
	constexpr uint32_t depth = 0x10;
	const MpSession screen = the_mp_session(c);
	const Scenario scenario = civ3::the_scenario(c);
	const auto record = [&](int32_t k) { return mp_player::record(c, k); };
	const auto leaders = [&] {
		return civ3::the_scenario(c).leader_count() > 0 &&
		       civ3::the_scenario(c).first_human_player() > -1;
	};
	const auto leader = [&](int32_t k) {
		return biq::Leader(c, civ3::the_scenario(c).leaders().get().plus(k));
	};
	const auto swap = [&](int32_t a, int32_t b) { direct_at<mp_player_record_swap>(c, depth, record(a), record(b)); };
	const auto limit = [&] {
		return std::min(civ3::the_map(c).civ_count().get(),
		                civ3::the_scenario(c).civilization_count() - 1);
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
		while (!screen.unknown_ccc() && a < b) {
			while (played(record(a).kind())) ++a;
			while (unplayed(record(b).kind()) && b > 0) --b;
			if (!unplayed(record(a).kind()) || !played(record(b).kind()) || b <= a) continue;
			if (screen.unknown_ccc()) break;
			direct_at<scenario::swap_players>(c, depth, scenario, record(a).player().get(), record(b).player().get());
			swap(a, b);
			if (!leaders()) {
				record(a).player() = a;
				record(a).slot() = a;
				record(b).player() = b;
				record(b).slot() = b;
			}
		}
	} else if (!screen.unknown_ccc()) {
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
				if (r.player() <= next.player() || !played(r.kind()) || !played(next.kind()) || screen.unknown_ccc()) continue;
				sorted = false;
				swap(i, i + 1);
				record(i).slot() = i;
				record(i + 1).slot() = i + 1;
			}
			if (sorted) break;
		} else {
			// A saved game's records with machines moved to their players'
			// places, until none moves.
			if (!screen.unknown_ccc()) break;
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
		for (int32_t j = i; j < civ3::the_scenario(c).leader_count(); ++j) {
			if (leader(j).civ() != civ) continue;
			direct_at<scenario::swap_players>(c, depth, scenario, j, i - 1);
			break;
		}
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_session_construct, civ3::ui::mp_session_construct);
CIV3_ADAPTER(mp_session_destruct, civ3::ui::mp_session_destruct);
CIV3_ADAPTER(mp_session_delete, civ3::ui::mp_session_delete);
CIV3_ADAPTER(mp_session_delete_from_surface, civ3::ui::mp_session_delete_from_surface);
CIV3_ADAPTER(mp_setup_slot_construct, civ3::ui::mp_setup_slot_construct);
CIV3_ADAPTER(mp_setup_slot_destruct, civ3::ui::mp_setup_slot_destruct);
CIV3_ADAPTER(mp_player_record_construct, civ3::ui::mp_player_record_construct);
CIV3_ADAPTER(mp_session_player_limit, civ3::ui::mp_session_player_limit);
CIV3_ADAPTER(mp_player_record_swap, civ3::ui::mp_player_record_swap);
CIV3_ADAPTER(mp_sort_player_records, civ3::ui::mp_sort_player_records);

// The static constructor of the global mp_session (in the C runtime's
// table of initialisers), and its destructor registered.
uint32_t civ3::ui::mp_session_static_initialize(rc::Cpu& c) {
	direct<mp_session_construct>(c, the_mp_session(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::mp_session_static_destroy>());
}

// That destructor, which exit calls.
void civ3::ui::mp_session_static_destroy(rc::Cpu& c) { direct<mp_session_destruct>(c, the_mp_session(c)); }

// A static object of no constructor and an empty destructor after the
// screen's [what: which global], whose destructor it registers.
uint32_t civ3::ui::mp_empty_static_initialize(rc::Cpu& c) { return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::mp_empty_static_destroy>()); }
void civ3::ui::mp_empty_static_destroy(rc::Cpu&) {}

// The players' records' static constructor: the 33 records constructed,
// and their destructor registered.
uint32_t civ3::ui::mp_player_records_static_initialize(rc::Cpu& c) {
	direct<crt::eh_vector_constructor_iterator>(c, mp_player::record(c, 0).ptr(), mp_player::size, mp_player::count,
	                                            ::civ3::code_of<&::civ3::ui::mp_player_record_construct>(), record_destruct);
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::mp_player_records_static_destroy>());
}

void civ3::ui::mp_player_records_static_destroy(rc::Cpu& c) {
	direct<crt::eh_vector_destructor_iterator>(c, mp_player::record(c, 0).ptr(), mp_player::size, mp_player::count,
	                                           record_destruct);
}

// The setup's slots of names emptied, in the C runtime's table of
// initialisers.
void civ3::ui::mp_slots_static_initialize(rc::Cpu& c) { mp_setup::clear_slots(c); }

CIV3_ADAPTER(mp_session_static_initialize, civ3::ui::mp_session_static_initialize);
CIV3_ADAPTER(mp_session_static_destroy, civ3::ui::mp_session_static_destroy);
CIV3_ADAPTER(mp_empty_static_initialize, civ3::ui::mp_empty_static_initialize);
CIV3_ADAPTER(mp_empty_static_destroy, civ3::ui::mp_empty_static_destroy);
CIV3_ADAPTER(mp_player_records_static_initialize, civ3::ui::mp_player_records_static_initialize);
CIV3_ADAPTER(mp_player_records_static_destroy, civ3::ui::mp_player_records_static_destroy);
CIV3_ADAPTER(mp_slots_static_initialize, civ3::ui::mp_slots_static_initialize);
