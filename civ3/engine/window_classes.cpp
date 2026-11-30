// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/animation.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/file_dialog.h"
#include "civ3/engine/files.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/ini_file.h"
#include "civ3/engine/movies.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/window.h"
#include "civ3/game/ai.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/campaign_entries.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/dates.h"
#include "civ3/game/espionage.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/game.h"
#include "civ3/game/game_statics.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/new_game.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/game/victory.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisor_tree.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/scenario_list.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/scroll_bar.h"

// Surface: surface_vtable, 0x006711d0
civ3::Vtable civ3::Surface::surface_class() const { return CIV3_VTABLE(surface_vtable); }
civ3::Window* civ3::Surface::delegate_window() { return reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(civ3::engine::engine_method_zero())); }
void civ3::Surface::delete_owned(uint32_t a0) { civ3::engine::surface_delete(static_cast<civ3::Surface*>(this), a0); }
uint32_t civ3::Surface::make(int32_t a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::game::surface_slot_init(static_cast<civ3::Surface*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), static_cast<uint32_t>(a2), a3); }
uint32_t civ3::Surface::release() { return civ3::game::surface_slot_release(static_cast<civ3::Surface*>(this)); }

// Form: form_vtable, 0x00671218, form_surface_vtable, 0x00671200
civ3::Vtable civ3::Form::class_vtable() const { return CIV3_VTABLE(form_vtable); }
civ3::Vtable civ3::Form::surface_class() const { return CIV3_VTABLE(form_surface_vtable); }
void civ3::Form::delete_instance(uint32_t a0) { civ3::engine::form_delete(this, a0); }
uint32_t civ3::Form::follow_number_link(uint32_t a0, int32_t a1) { return civ3::game::method_one_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
uint32_t civ3::Form::follow_name_link(uint32_t a0, const char* a1) { return civ3::game::method_one_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word(a1)); }
uint32_t civ3::Form::has_drawing_surface() { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(civ3::game::method_this(static_cast<void*>(this)))); }
void civ3::Form::draw_frame() { return civ3::engine::form_draw_frame(this); }
void civ3::Form::draw_frame_surfaces(int32_t a0) { civ3::engine::form_draw_frame_parts(this, a0); }
void civ3::Form::paint_surface(UiRect* a0) { return civ3::engine::form_draw_to_screen(this, a0); }
uint32_t civ3::Form::present() { return civ3::game::form_slot_present(this); }
uint32_t civ3::Form::refresh() { civ3::ui::window_refresh(this); return 0; }
uint32_t civ3::Form::resize(int32_t a0, int32_t a1, uint32_t a2, uint32_t a3) { return civ3::engine::window_resize(this, a0, a1, a2, a3); }
void civ3::Form::draw_caption(const char* a0, Surface* a1) { return civ3::game::method_noop_2(civ3::Word(a0), civ3::Word(a1)); }
civ3::Window* civ3::Form::delegate_window() { return static_cast<civ3::Window*>(civ3::game::method_this_from_surface(static_cast<civ3::Surface*>(this))); }
void civ3::Form::delete_owned(uint32_t a0) { civ3::engine::form_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// DebugWindow: debug_window_vtable, 0x00672780, debug_window_surface_vtable, 0x0067276c
civ3::Vtable civ3::engine::DebugWindow::class_vtable() const { return CIV3_VTABLE(debug_window_vtable); }
civ3::Vtable civ3::engine::DebugWindow::surface_class() const { return CIV3_VTABLE(debug_window_surface_vtable); }
void civ3::engine::DebugWindow::delete_instance(uint32_t a0) { civ3::engine::debug_window_delete(this, a0); }
void civ3::engine::DebugWindow::paint() { civ3::detail::vtable_dropped_trap("debug_window_vtable", 0x58, "unused_debug_window"); }
void civ3::engine::DebugWindow::delete_owned(uint32_t a0) { civ3::engine::debug_window_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// ProgressWindow: progress_window_vtable, 0x006724f8, progress_window_surface_vtable, 0x006724e0
civ3::Vtable civ3::ProgressWindow::class_vtable() const { return CIV3_VTABLE(progress_window_vtable); }
civ3::Vtable civ3::ProgressWindow::surface_class() const { return CIV3_VTABLE(progress_window_surface_vtable); }
void civ3::ProgressWindow::delete_instance(uint32_t a0) { civ3::engine::progress_window_delete(this, a0); }
void civ3::ProgressWindow::draw_frame_surfaces(int32_t a0) { civ3::engine::progress_window_draw_frame(this, a0); }
void civ3::ProgressWindow::paint() { civ3::engine::progress_window_paint(this); }
void civ3::ProgressWindow::delete_owned(uint32_t a0) { civ3::engine::progress_window_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// UnusedForm: unused_form_vtable, 0x0066c768, unused_form_part_vtable, 0x0066c754
civ3::Vtable civ3::ui::UnusedForm::class_vtable() const { return CIV3_VTABLE(unused_form_vtable); }
civ3::Vtable civ3::ui::UnusedForm::surface_class() const { return CIV3_VTABLE(unused_form_part_vtable); }
uint32_t civ3::ui::UnusedForm::attach_window(Window*) { return static_cast<uint32_t>(civ3::ui::screen_no_advisor(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)))); }
void civ3::ui::UnusedForm::delete_instance(uint32_t a0) { civ3::ui::unused_form_delete(this, a0); }
uint32_t civ3::ui::UnusedForm::is_running_modal() { return static_cast<uint32_t>(civ3::ui::advisor_poll(reinterpret_cast<civ3::Advisor*>(this))); }
void civ3::ui::UnusedForm::menu_to_screen(int32_t*, int32_t*) { civ3::engine::biq_record_destruct(); }
void civ3::ui::UnusedForm::advisor_screen_made() { return civ3::ui::advisor_reset(reinterpret_cast<civ3::Advisor*>(this)); }
void civ3::ui::UnusedForm::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::advisor_mouse_move(reinterpret_cast<civ3::Advisor*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ui::UnusedForm::left_button_up(int32_t a0, int32_t a1) { civ3::ui::advisor_click(reinterpret_cast<civ3::Advisor*>(this), a0, a1); return 0; }
void civ3::ui::UnusedForm::paint() { civ3::ui::unused_form_draw(this); }
void civ3::ui::UnusedForm::reset() { civ3::ui::screen_no_advisor(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this))); }
uint32_t civ3::ui::UnusedForm::frame_extent() { return static_cast<uint32_t>(civ3::ui::slot_answers_no(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)))); }
void civ3::ui::UnusedForm::delete_owned(uint32_t a0) { civ3::ui::unused_form_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// MapRendererStorage: 
