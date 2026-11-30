// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/game.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/unit.h"
#include "civ3/game/victory.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/era_splash.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/ui/interface_statics.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/preferences_screen.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/scenario_list.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/victory_status.h"

// HistoryBook: history_book_vtable, 0x0066d028, history_book_part_vtable, 0x0066d010
civ3::Vtable civ3::HistoryBook::class_vtable() const { return CIV3_VTABLE(history_book_vtable); }
civ3::Vtable civ3::HistoryBook::surface_class() const { return CIV3_VTABLE(history_book_part_vtable); }
void civ3::HistoryBook::delete_instance(uint32_t a0) { civ3::ui::history_book_delete(this, a0); }
void civ3::HistoryBook::delete_owned(uint32_t a0) { civ3::ui::history_book_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// CultureAdvisor: culture_advisor_vtable, 0x0066bbc0, culture_advisor_part_vtable, 0x0066bbac
civ3::Vtable civ3::ui::CultureAdvisor::class_vtable() const { return CIV3_VTABLE(culture_advisor_vtable); }
civ3::Vtable civ3::ui::CultureAdvisor::surface_class() const { return CIV3_VTABLE(culture_advisor_part_vtable); }
uint32_t civ3::ui::CultureAdvisor::attach_window(Window*) { return static_cast<uint32_t>(civ3::ui::culture_advisor_kind(static_cast<civ3::Form*>(this))); }
void civ3::ui::CultureAdvisor::delete_instance(uint32_t a0) { civ3::ui::culture_advisor_delete(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0)); }
uint32_t civ3::ui::CultureAdvisor::is_running_modal() { return static_cast<uint32_t>(civ3::ui::advisor_poll_jump(static_cast<civ3::Advisor*>(this))); }
uint32_t civ3::ui::CultureAdvisor::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::culture_advisor_wheel(static_cast<civ3::Form*>(this), a0, a1, a2); return 0; }
void civ3::ui::CultureAdvisor::advisor_screen_made() { return civ3::ui::culture_advisor_init(static_cast<civ3::Form*>(this)); }
uint32_t civ3::ui::CultureAdvisor::invoke_button(int32_t a0) { civ3::ui::culture_advisor_command(static_cast<civ3::Form*>(this), a0); return 0; }
void civ3::ui::CultureAdvisor::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::culture_advisor_mouse_move(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ui::CultureAdvisor::left_button_up(int32_t a0, int32_t a1) { civ3::ui::culture_advisor_left_up(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::ui::CultureAdvisor::left_double_click(int32_t a0, int32_t a1) { civ3::ui::culture_advisor_double_click(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::ui::CultureAdvisor::scroll_tracked(int32_t a0, int32_t a1) { civ3::ui::culture_advisor_scrolled(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::ui::CultureAdvisor::scroll_moved(int32_t a0, int32_t a1) { civ3::ui::culture_advisor_scrolled(this, a0, a1); return 0; }
void civ3::ui::CultureAdvisor::paint() { return civ3::ui::culture_advisor_paint(static_cast<civ3::Form*>(this)); }
void civ3::ui::CultureAdvisor::reset() { civ3::ui::culture_advisor_kind(static_cast<civ3::Form*>(this)); }
uint32_t civ3::ui::CultureAdvisor::frame_extent() { return static_cast<uint32_t>(civ3::ui::culture_advisor_keeps_art(static_cast<civ3::Form*>(this))); }
void civ3::ui::CultureAdvisor::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::culture_advisor_right_up(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ui::CultureAdvisor::delete_owned(uint32_t a0) { civ3::ui::culture_advisor_delete_from_surface(static_cast<civ3::Surface*>(this), static_cast<int32_t>(a0)); }
int32_t civ3::ui::CultureAdvisor::kind() { return civ3::ui::culture_advisor_kind(static_cast<civ3::Form*>(this)); }
uint8_t civ3::ui::CultureAdvisor::may_close() { return static_cast<uint8_t>(civ3::ui::culture_advisor_release(static_cast<civ3::Form*>(this))); }
uint8_t civ3::ui::CultureAdvisor::show_self() { return static_cast<uint8_t>(civ3::ui::culture_advisor_show(static_cast<civ3::Advisor*>(this))); }

// DomesticAdvisor: domestic_advisor_vtable, 0x0066c270, domestic_advisor_part_vtable, 0x0066c258
civ3::Vtable civ3::ui::DomesticAdvisor::class_vtable() const { return CIV3_VTABLE(domestic_advisor_vtable); }
civ3::Vtable civ3::ui::DomesticAdvisor::surface_class() const { return CIV3_VTABLE(domestic_advisor_part_vtable); }
uint32_t civ3::ui::DomesticAdvisor::attach_window(Window*) { return civ3::engine::engine_method_zero(); }
void civ3::ui::DomesticAdvisor::delete_instance(uint32_t a0) { civ3::ui::domestic_advisor_delete(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0)); }
uint32_t civ3::ui::DomesticAdvisor::is_running_modal() { return static_cast<uint32_t>(civ3::ui::advisor_poll_jump(static_cast<civ3::Advisor*>(this))); }
uint32_t civ3::ui::DomesticAdvisor::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::domestic_advisor_wheel(static_cast<civ3::Form*>(this), a0, a1, a2); return 0; }
void civ3::ui::DomesticAdvisor::advisor_screen_made() { return civ3::ui::domestic_advisor_init(static_cast<civ3::Form*>(this)); }
uint32_t civ3::ui::DomesticAdvisor::invoke_button(int32_t a0) { civ3::ui::domestic_advisor_command(static_cast<civ3::Form*>(this), a0); return 0; }
void civ3::ui::DomesticAdvisor::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::domestic_advisor_mouse_move(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ui::DomesticAdvisor::left_button_up(int32_t a0, int32_t a1) { civ3::ui::domestic_advisor_left_up(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::ui::DomesticAdvisor::left_button_down(int32_t a0, int32_t a1) { civ3::ui::domestic_advisor_press(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::ui::DomesticAdvisor::scroll_tracked(int32_t a0, int32_t a1) { civ3::ui::domestic_advisor_scrolled(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::ui::DomesticAdvisor::scroll_moved(int32_t a0, int32_t a1) { civ3::ui::domestic_advisor_scrolled(this, a0, a1); return 0; }
uint32_t civ3::ui::DomesticAdvisor::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(civ3::ui::domestic_advisor_key(static_cast<civ3::Form*>(this), a0, a1)); }
void civ3::ui::DomesticAdvisor::paint() { return civ3::ui::domestic_advisor_paint(static_cast<civ3::Form*>(this)); }
void civ3::ui::DomesticAdvisor::reset() { civ3::engine::engine_method_zero(); }
uint32_t civ3::ui::DomesticAdvisor::frame_extent() { return static_cast<uint32_t>(civ3::ui::domestic_advisor_keeps_art(static_cast<civ3::Form*>(this))); }
uint32_t civ3::ui::DomesticAdvisor::left_released(int32_t a0, int32_t a1) { civ3::ui::domestic_advisor_release_drag(static_cast<civ3::Form*>(this), a0, a1); return 0; }
void civ3::ui::DomesticAdvisor::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::domestic_advisor_right_up(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ui::DomesticAdvisor::delete_owned(uint32_t a0) { civ3::ui::domestic_advisor_delete_from_surface(static_cast<civ3::Surface*>(this), static_cast<int32_t>(a0)); }
int32_t civ3::ui::DomesticAdvisor::kind() { return static_cast<int32_t>(civ3::engine::engine_method_zero()); }
uint8_t civ3::ui::DomesticAdvisor::may_close() { return static_cast<uint8_t>(civ3::ui::domestic_advisor_release(static_cast<civ3::Form*>(this))); }
uint8_t civ3::ui::DomesticAdvisor::show_self() { return static_cast<uint8_t>(civ3::ui::domestic_advisor_show(static_cast<civ3::Advisor*>(this))); }

// ForeignAdvisor: foreign_advisor_vtable, 0x0066c930, foreign_advisor_part_vtable, 0x0066c91c
civ3::Vtable civ3::ui::ForeignAdvisor::class_vtable() const { return CIV3_VTABLE(foreign_advisor_vtable); }
civ3::Vtable civ3::ui::ForeignAdvisor::surface_class() const { return CIV3_VTABLE(foreign_advisor_part_vtable); }
uint32_t civ3::ui::ForeignAdvisor::attach_window(Window*) { return static_cast<uint32_t>(civ3::ui::foreign_advisor_kind(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)))); }
void civ3::ui::ForeignAdvisor::delete_instance(uint32_t a0) { civ3::ui::foreign_advisor_delete(this, a0); }
uint32_t civ3::ui::ForeignAdvisor::is_running_modal() { return static_cast<uint32_t>(civ3::ui::foreign_advisor_poll(this)); }
void civ3::ui::ForeignAdvisor::advisor_screen_made() { return civ3::ui::foreign_advisor_reset(static_cast<civ3::Advisor*>(this)); }
uint32_t civ3::ui::ForeignAdvisor::invoke_button(int32_t a0) { civ3::ui::foreign_advisor_on_button(this, a0); return 0; }
void civ3::ui::ForeignAdvisor::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::foreign_advisor_on_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ui::ForeignAdvisor::left_button_up(int32_t a0, int32_t a1) { civ3::ui::foreign_advisor_on_left(this, a0, a1); return 0; }
uint32_t civ3::ui::ForeignAdvisor::left_double_click(int32_t a0, int32_t a1) { civ3::ui::foreign_advisor_on_double(static_cast<civ3::Window*>(this), a0, a1); return 0; }
uint32_t civ3::ui::ForeignAdvisor::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::window_scroll_tracked(static_cast<civ3::Window*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::ui::ForeignAdvisor::scroll_moved(int32_t a0, int32_t a1) { civ3::ui::foreign_advisor_scrolled(this, a0, a1); return 0; }
uint32_t civ3::ui::ForeignAdvisor::key_down(uint32_t a0, int32_t a1) { return civ3::ui::control_ignore(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)), a0, static_cast<uint32_t>(a1)); }
void civ3::ui::ForeignAdvisor::paint() { return civ3::ui::foreign_advisor_draw(this); }
void civ3::ui::ForeignAdvisor::reset() { civ3::ui::foreign_advisor_kind(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this))); }
uint32_t civ3::ui::ForeignAdvisor::frame_extent() { return static_cast<uint32_t>(civ3::ui::foreign_advisor_in_diplomacy(this)); }
void civ3::ui::ForeignAdvisor::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::foreign_advisor_on_right(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ui::ForeignAdvisor::delete_owned(uint32_t a0) { civ3::ui::foreign_advisor_base_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::ui::ForeignAdvisor::kind() { return civ3::ui::foreign_advisor_kind(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this))); }
uint8_t civ3::ui::ForeignAdvisor::may_close() { return static_cast<uint8_t>(civ3::ui::foreign_advisor_can_close(this)); }
uint8_t civ3::ui::ForeignAdvisor::show_self() { return static_cast<uint8_t>(civ3::ui::foreign_advisor_show(static_cast<civ3::Advisor*>(this))); }

// MilitaryAdvisor: military_advisor_vtable, 0x0066df50, military_advisor_part_vtable, 0x0066df38
civ3::Vtable civ3::ui::MilitaryAdvisor::class_vtable() const { return CIV3_VTABLE(military_advisor_vtable); }
civ3::Vtable civ3::ui::MilitaryAdvisor::surface_class() const { return CIV3_VTABLE(military_advisor_part_vtable); }
uint32_t civ3::ui::MilitaryAdvisor::attach_window(Window*) { return static_cast<uint32_t>(civ3::ui::military_advisor_kind(this)); }
void civ3::ui::MilitaryAdvisor::delete_instance(uint32_t a0) { civ3::ui::military_advisor_delete(this, static_cast<int32_t>(a0)); }
uint32_t civ3::ui::MilitaryAdvisor::is_running_modal() { return static_cast<uint32_t>(civ3::ui::advisor_poll_jump(static_cast<civ3::Advisor*>(this))); }
uint32_t civ3::ui::MilitaryAdvisor::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::military_advisor_wheel(this, a0, a1, a2); return 0; }
void civ3::ui::MilitaryAdvisor::advisor_screen_made() { return civ3::ui::military_advisor_reset(this); }
uint32_t civ3::ui::MilitaryAdvisor::invoke_button(int32_t a0) { civ3::ui::military_advisor_scrolled(this, a0); return 0; }
void civ3::ui::MilitaryAdvisor::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::military_advisor_mouse_move(static_cast<civ3::Advisor*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ui::MilitaryAdvisor::left_button_up(int32_t a0, int32_t a1) { civ3::ui::military_advisor_left_click(this, a0, a1); return 0; }
uint32_t civ3::ui::MilitaryAdvisor::scroll_tracked(int32_t a0, int32_t a1) { civ3::ui::military_advisor_scroll_set(this, a0, static_cast<uint32_t>(a1)); return 0; }
uint32_t civ3::ui::MilitaryAdvisor::scroll_moved(int32_t a0, int32_t a1) { civ3::ui::military_advisor_scroll_tracked(this, a0, static_cast<uint32_t>(a1)); return 0; }
void civ3::ui::MilitaryAdvisor::paint() { return civ3::ui::military_advisor_draw(this); }
void civ3::ui::MilitaryAdvisor::reset() { civ3::ui::military_advisor_kind(this); }
uint32_t civ3::ui::MilitaryAdvisor::frame_extent() { return static_cast<uint32_t>(civ3::ui::military_advisor_closing(this)); }
void civ3::ui::MilitaryAdvisor::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::military_advisor_right_click(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ui::MilitaryAdvisor::delete_owned(uint32_t a0) { civ3::ui::military_advisor_surface_delete(static_cast<civ3::Surface*>(this), static_cast<int32_t>(a0)); }
int32_t civ3::ui::MilitaryAdvisor::kind() { return civ3::ui::military_advisor_kind(this); }
uint8_t civ3::ui::MilitaryAdvisor::may_close() { return static_cast<uint8_t>(civ3::ui::slot_answers_yes(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)))); }
uint8_t civ3::ui::MilitaryAdvisor::show_self() { return static_cast<uint8_t>(civ3::ui::military_advisor_show(static_cast<civ3::Advisor*>(this))); }

// ScienceAdvisor: science_advisor_vtable, 0x0066ec40, science_advisor_part_vtable, 0x0066ec28
civ3::Vtable civ3::ScienceAdvisor::class_vtable() const { return CIV3_VTABLE(science_advisor_vtable); }
civ3::Vtable civ3::ScienceAdvisor::surface_class() const { return CIV3_VTABLE(science_advisor_part_vtable); }
uint32_t civ3::ScienceAdvisor::attach_window(Window*) { return static_cast<uint32_t>(civ3::ui::screen_no_advisor(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)))); }
void civ3::ScienceAdvisor::delete_instance(uint32_t a0) { civ3::ui::science_advisor_delete(this, a0); }
void civ3::ScienceAdvisor::advisor_screen_made() { return civ3::ui::science_advisor_reset(this); }
uint32_t civ3::ScienceAdvisor::invoke_button(int32_t a0) { civ3::ui::science_advisor_button(this, a0); return 0; }
uint32_t civ3::ScienceAdvisor::left_button_up(int32_t a0, int32_t a1) { civ3::ui::science_advisor_click(static_cast<civ3::Advisor*>(this), a0, a1); return 0; }
uint32_t civ3::ScienceAdvisor::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(civ3::ui::science_advisor_key(this, static_cast<int32_t>(a0), a1)); }
void civ3::ScienceAdvisor::paint() { return civ3::ui::science_advisor_draw(this); }
void civ3::ScienceAdvisor::reset() { civ3::ui::screen_no_advisor(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this))); }
void civ3::ScienceAdvisor::delete_owned(uint32_t a0) { civ3::ui::science_advisor_surface_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::ScienceAdvisor::kind() { return civ3::ui::screen_no_advisor(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this))); }
uint8_t civ3::ScienceAdvisor::show_self() { return static_cast<uint8_t>(civ3::ui::science_advisor_show(static_cast<civ3::Advisor*>(this))); }

// TradeAdvisor: trade_advisor_vtable, 0x0066f750, trade_advisor_part_vtable, 0x0066f73c
civ3::Vtable civ3::TradeAdvisor::class_vtable() const { return CIV3_VTABLE(trade_advisor_vtable); }
civ3::Vtable civ3::TradeAdvisor::surface_class() const { return CIV3_VTABLE(trade_advisor_part_vtable); }
uint32_t civ3::TradeAdvisor::attach_window(Window*) { return civ3::game::method_one(); }
void civ3::TradeAdvisor::delete_instance(uint32_t a0) { civ3::ui::trade_delete(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::TradeAdvisor::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::trade_wheel(this, a0, a1, a2); return 0; }
void civ3::TradeAdvisor::advisor_screen_made() { return civ3::ui::trade_reset(this); }
uint32_t civ3::TradeAdvisor::invoke_button(int32_t a0) { civ3::ui::trade_button(static_cast<civ3::Window*>(this), a0); return 0; }
void civ3::TradeAdvisor::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::trade_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::TradeAdvisor::left_button_up(int32_t a0, int32_t a1) { civ3::ui::trade_click(static_cast<civ3::Advisor*>(this), a0, a1); return 0; }
uint32_t civ3::TradeAdvisor::left_double_click(int32_t a0, int32_t a1) { civ3::ui::trade_double_click(this, a0, a1); return 0; }
uint32_t civ3::TradeAdvisor::scroll_tracked(int32_t a0, int32_t a1) { civ3::ui::trade_scrolled(this, a0, a1); return 0; }
uint32_t civ3::TradeAdvisor::scroll_moved(int32_t a0, int32_t a1) { civ3::ui::trade_scrolled(this, a0, a1); return 0; }
void civ3::TradeAdvisor::paint() { return civ3::ui::trade_paint(this); }
void civ3::TradeAdvisor::reset() { civ3::game::method_one(); }
uint32_t civ3::TradeAdvisor::frame_extent() { return static_cast<uint32_t>(civ3::ui::trade_busy(this)); }
void civ3::TradeAdvisor::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::trade_right_click(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::TradeAdvisor::delete_owned(uint32_t a0) { civ3::ui::trade_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::TradeAdvisor::kind() { return static_cast<int32_t>(civ3::game::method_one()); }
uint8_t civ3::TradeAdvisor::may_close() { return static_cast<uint8_t>(civ3::ui::slot_answers_yes(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)))); }
uint8_t civ3::TradeAdvisor::show_self() { return static_cast<uint8_t>(civ3::ui::trade_advisor_show(static_cast<civ3::Advisor*>(this))); }

// CampaignScreen: campaign_screen_vtable, 0x00668dd8, campaign_screen_part_vtable, 0x00668dc0
civ3::Vtable civ3::CampaignScreen::class_vtable() const { return CIV3_VTABLE(campaign_screen_vtable); }
civ3::Vtable civ3::CampaignScreen::surface_class() const { return CIV3_VTABLE(campaign_screen_part_vtable); }
void civ3::CampaignScreen::delete_instance(uint32_t a0) { civ3::ui::campaign_screen_delete(this, a0); }
uint32_t civ3::CampaignScreen::is_running_modal() { return civ3::game::method_one_second(); }
uint32_t civ3::CampaignScreen::invoke_button(int32_t a0) { civ3::hall_of_fame::screen_button(this, a0); return 0; }
uint32_t civ3::CampaignScreen::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
void civ3::CampaignScreen::list_row_chosen(int32_t a0) { civ3::hall_of_fame::screen_list_chosen(this, a0); }
uint32_t civ3::CampaignScreen::key_down(uint32_t a0, int32_t a1) { return civ3::hall_of_fame::screen_key_down(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), a1); }
void civ3::CampaignScreen::paint() { return civ3::hall_of_fame::screen_paint(this); }
void civ3::CampaignScreen::delete_owned(uint32_t a0) { civ3::ui::campaign_screen_part_delete(static_cast<civ3::Surface*>(this), a0); }

// HallOfFame: hall_of_fame_vtable, 0x0066d1f0, hall_of_fame_part_vtable, 0x0066d1dc
civ3::Vtable civ3::HallOfFame::class_vtable() const { return CIV3_VTABLE(hall_of_fame_vtable); }
civ3::Vtable civ3::HallOfFame::surface_class() const { return CIV3_VTABLE(hall_of_fame_part_vtable); }
void civ3::HallOfFame::delete_instance(uint32_t a0) { civ3::ui::hall_of_fame_delete(this, a0); }
uint32_t civ3::HallOfFame::is_running_modal() { return civ3::hall_of_fame::hall_tick(this); }
uint32_t civ3::HallOfFame::invoke_button(int32_t a0) { civ3::hall_of_fame::hall_command(this, a0); return 0; }
void civ3::HallOfFame::mouse_move(uint32_t a0, uint32_t a1) { return civ3::hall_of_fame::hall_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::HallOfFame::left_button_up(int32_t a0, int32_t a1) { civ3::hall_of_fame::hall_left_down(this, a0, a1); return 0; }
uint32_t civ3::HallOfFame::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::HallOfFame::scroll_moved(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(this, a0, a1); }
uint32_t civ3::HallOfFame::key_down(uint32_t a0, int32_t a1) { return civ3::hall_of_fame::screen_key_down(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), a1); }
void civ3::HallOfFame::paint() { return civ3::hall_of_fame::hall_draw(this); }
void civ3::HallOfFame::delete_owned(uint32_t a0) { civ3::ui::hall_of_fame_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// Credits: credits_vtable, 0x0066ba10, credits_part_vtable, 0x0066b9fc
civ3::Vtable civ3::Credits::class_vtable() const { return CIV3_VTABLE(credits_vtable); }
civ3::Vtable civ3::Credits::surface_class() const { return CIV3_VTABLE(credits_part_vtable); }
void civ3::Credits::delete_instance(uint32_t a0) { civ3::ui::credits_delete(this, a0); }
uint32_t civ3::Credits::is_running_modal() { return civ3::game::method_one_second(); }
uint32_t civ3::Credits::invoke_button(int32_t a0) { return civ3::ui::credits_command(this, a0); }
void civ3::Credits::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::engine_noop_2(static_cast<const void*>(this), a0, a1); }
uint32_t civ3::Credits::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::Credits::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(this, a0, a1); }
uint32_t civ3::Credits::key_down(uint32_t a0, int32_t a1) { return civ3::ui::credits_key(this, static_cast<int32_t>(a0), a1); }
void civ3::Credits::paint() { return civ3::ui::credits_paint(this); }
void civ3::Credits::right_down(uint32_t a0, uint32_t a1) { civ3::ui::engine_noop_2(this, a0, a1); }
void civ3::Credits::delete_owned(uint32_t a0) { civ3::ui::credits_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// EraSplash: era_splash_vtable, 0x0066c418, era_splash_part_vtable, 0x0066c404
civ3::Vtable civ3::EraSplash::class_vtable() const { return CIV3_VTABLE(era_splash_vtable); }
civ3::Vtable civ3::EraSplash::surface_class() const { return CIV3_VTABLE(era_splash_part_vtable); }
void civ3::EraSplash::delete_instance(uint32_t a0) { civ3::ui::era_splash_delete(this, a0); }
uint32_t civ3::EraSplash::is_running_modal() { return civ3::ui::era_splash_tick(this); }
uint32_t civ3::EraSplash::invoke_button(int32_t a0) { civ3::ui::era_splash_command(this, a0); return 0; }
uint32_t civ3::EraSplash::key_down(uint32_t a0, int32_t a1) { return civ3::ui::era_splash_key(this, static_cast<int32_t>(a0), a1); }
void civ3::EraSplash::paint() { return civ3::ui::era_splash_draw(this); }
void civ3::EraSplash::delete_owned(uint32_t a0) { civ3::ui::era_splash_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// PalaceView: palace_view_vtable, 0x0066e0f8, palace_view_part_vtable, 0x0066e0e4
civ3::Vtable civ3::PalaceView::class_vtable() const { return CIV3_VTABLE(palace_view_vtable); }
civ3::Vtable civ3::PalaceView::surface_class() const { return CIV3_VTABLE(palace_view_part_vtable); }
void civ3::PalaceView::delete_instance(uint32_t a0) { civ3::ui::palace_view_delete(this, a0); }
uint32_t civ3::PalaceView::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::PalaceView::invoke_button(int32_t a0) { civ3::ui::palace_view_command(this, a0); return 0; }
void civ3::PalaceView::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::palace_view_hover(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::PalaceView::left_button_up(int32_t a0, int32_t a1) { civ3::ui::palace_view_click(this, a0, a1); return 0; }
uint32_t civ3::PalaceView::key_down(uint32_t a0, int32_t a1) { return civ3::ui::palace_view_key(this, static_cast<int32_t>(a0), a1); }
void civ3::PalaceView::paint() { return civ3::ui::palace_view_paint(this); }
void civ3::PalaceView::right_up(uint32_t a0, uint32_t a1) { civ3::ui::engine_noop_2(static_cast<const void*>(this), a0, a1); }
void civ3::PalaceView::delete_owned(uint32_t a0) { civ3::ui::palace_view_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// PlayerSetup: player_setup_vtable, 0x0066e2f0, player_setup_surface_vtable, 0x0066e2dc
civ3::Vtable civ3::PlayerSetup::class_vtable() const { return CIV3_VTABLE(player_setup_vtable); }
civ3::Vtable civ3::PlayerSetup::surface_class() const { return CIV3_VTABLE(player_setup_surface_vtable); }
void civ3::PlayerSetup::delete_instance(uint32_t a0) { civ3::ui::player_setup_delete(this, static_cast<int32_t>(a0)); }
uint32_t civ3::PlayerSetup::invoke_button(int32_t a0) { civ3::ui::player_setup_command(this, a0); return 0; }
void civ3::PlayerSetup::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::player_setup_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::PlayerSetup::left_button_up(int32_t a0, int32_t a1) { civ3::ui::player_setup_left_up(this, a0, a1); return 0; }
uint32_t civ3::PlayerSetup::key_down(uint32_t a0, int32_t a1) { return civ3::ui::player_setup_key_down(this, static_cast<int32_t>(a0), a1); }
void civ3::PlayerSetup::paint() { return civ3::ui::player_setup_draw(this); }
void civ3::PlayerSetup::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::player_setup_right_up(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::PlayerSetup::delete_owned(uint32_t a0) { civ3::ui::player_setup_delete_from_surface(static_cast<civ3::Surface*>(this), static_cast<int32_t>(a0)); }

// AudioPreferences: preferences_vtable, 0x0066e628, preferences_surface_vtable, 0x0066e614
civ3::Vtable civ3::AudioPreferences::class_vtable() const { return CIV3_VTABLE(preferences_vtable); }
civ3::Vtable civ3::AudioPreferences::surface_class() const { return CIV3_VTABLE(preferences_surface_vtable); }
void civ3::AudioPreferences::delete_instance(uint32_t a0) { civ3::ui::preferences_delete(this, a0); }
uint32_t civ3::AudioPreferences::is_running_modal() { return civ3::ui::preferences_poll(this); }
uint32_t civ3::AudioPreferences::invoke_button(int32_t a0) { return civ3::ui::preferences_command(this, a0); }
uint32_t civ3::AudioPreferences::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::preferences_scrolled(this, static_cast<uint32_t>(a0), a1); }
uint32_t civ3::AudioPreferences::scroll_moved(int32_t a0, int32_t a1) { return civ3::ui::window_scroll_notice(static_cast<civ3::Window*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::AudioPreferences::close() { return civ3::ui::preferences_close(this); }
uint32_t civ3::AudioPreferences::key_down(uint32_t a0, int32_t a1) { return civ3::ui::preferences_key(this, a0, static_cast<uint32_t>(a1)); }
void civ3::AudioPreferences::paint() { civ3::ui::preferences_paint(this); }
void civ3::AudioPreferences::delete_owned(uint32_t a0) { civ3::ui::preferences_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// RankView: rank_view_vtable, 0x0066b700, rank_view_part_vtable, 0x0066b6ec
civ3::Vtable civ3::RankView::class_vtable() const { return CIV3_VTABLE(rank_view_vtable); }
civ3::Vtable civ3::RankView::surface_class() const { return CIV3_VTABLE(rank_view_part_vtable); }
void civ3::RankView::delete_instance(uint32_t a0) { civ3::ui::rank_view_delete(this, a0); }
void civ3::RankView::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::rank_view_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::RankView::left_button_down(int32_t a0, int32_t a1) { civ3::ui::rank_view_click(this, a0, a1); return 0; }
uint32_t civ3::RankView::key_down(uint32_t a0, int32_t a1) { return civ3::ui::rank_view_key_down(this, a0, static_cast<uint32_t>(a1)); }
void civ3::RankView::paint() { return civ3::ui::rank_view_draw(this); }
void civ3::RankView::delete_owned(uint32_t a0) { civ3::ui::rank_view_part_delete(static_cast<civ3::Surface*>(this), a0); }

// VictoryScreen: victory_screen_vtable, 0x0066b888, victory_screen_part_vtable, 0x0066b870
civ3::Vtable civ3::VictoryScreen::class_vtable() const { return CIV3_VTABLE(victory_screen_vtable); }
civ3::Vtable civ3::VictoryScreen::surface_class() const { return CIV3_VTABLE(victory_screen_part_vtable); }
void civ3::VictoryScreen::delete_instance(uint32_t a0) { civ3::ui::victory_screen_delete(this, a0); }
void civ3::VictoryScreen::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::victory_screen_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::VictoryScreen::left_button_down(int32_t a0, int32_t a1) { civ3::ui::victory_screen_click(this, a0, a1); return 0; }
uint32_t civ3::VictoryScreen::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(civ3::ui::victory_screen_key_down(this, a0, static_cast<uint32_t>(a1))); }
void civ3::VictoryScreen::paint() { return civ3::ui::victory_screen_draw(this); }
void civ3::VictoryScreen::delete_owned(uint32_t a0) { civ3::ui::victory_screen_part_delete(static_cast<civ3::Surface*>(this), a0); }

// ReplayScreen: replay_screen_vtable, 0x0066e838, replay_screen_part_vtable, 0x0066e820
civ3::Vtable civ3::ReplayScreen::class_vtable() const { return CIV3_VTABLE(replay_screen_vtable); }
civ3::Vtable civ3::ReplayScreen::surface_class() const { return CIV3_VTABLE(replay_screen_part_vtable); }
void civ3::ReplayScreen::delete_instance(uint32_t a0) { civ3::ui::replay_screen_delete(this, a0); }
uint32_t civ3::ReplayScreen::is_running_modal() { return civ3::ui::replay_screen_tick(this); }
uint32_t civ3::ReplayScreen::invoke_button(int32_t a0) { civ3::ui::replay_screen_command(this, a0); return 0; }
void civ3::ReplayScreen::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::replay_screen_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ReplayScreen::left_button_up(int32_t a0, int32_t a1) { civ3::ui::replay_screen_left_up(this, a0, a1); return 0; }
uint32_t civ3::ReplayScreen::key_down(uint32_t a0, int32_t a1) { return civ3::ui::replay_screen_key(this, static_cast<int32_t>(a0), a1); }
void civ3::ReplayScreen::paint() { return civ3::ui::replay_screen_draw(this); }
void civ3::ReplayScreen::delete_owned(uint32_t a0) { civ3::ui::replay_screen_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// ScenarioScreen: scenario_screen_vtable, 0x0066eab0, scenario_screen_part_vtable, 0x0066ea98
civ3::Vtable civ3::ScenarioScreen::class_vtable() const { return CIV3_VTABLE(scenario_screen_vtable); }
civ3::Vtable civ3::ScenarioScreen::surface_class() const { return CIV3_VTABLE(scenario_screen_part_vtable); }
void civ3::ScenarioScreen::delete_instance(uint32_t a0) { civ3::ui::scenario_screen_delete(this, a0); }
uint32_t civ3::ScenarioScreen::is_running_modal() { return civ3::game::method_one_second(); }
uint32_t civ3::ScenarioScreen::invoke_button(int32_t a0) { civ3::ui::scenario_screen_button(this, a0); return 0; }
void civ3::ScenarioScreen::list_selection(int32_t a0) { return civ3::scenario_list::choose(this, a0); }
void civ3::ScenarioScreen::list_row_chosen(int32_t a0) { return civ3::ui::scenario_screen_select(this, static_cast<uint32_t>(a0)); }
void civ3::ScenarioScreen::paint() { return civ3::ui::scenario_screen_paint(this); }
void civ3::ScenarioScreen::delete_owned(uint32_t a0) { civ3::ui::scenario_screen_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// VictoryStatus: victory_status_vtable, 0x0066d380, victory_status_part_vtable, 0x0066d36c
civ3::Vtable civ3::VictoryStatus::class_vtable() const { return CIV3_VTABLE(victory_status_vtable); }
civ3::Vtable civ3::VictoryStatus::surface_class() const { return CIV3_VTABLE(victory_status_part_vtable); }
void civ3::VictoryStatus::delete_instance(uint32_t a0) { civ3::ui::victory_status_delete(this, static_cast<uint8_t>(a0)); }
uint32_t civ3::VictoryStatus::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::VictoryStatus::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::victory_status_wheel(this, a0, a1, a2); return 0; }
uint32_t civ3::VictoryStatus::invoke_button(int32_t a0) { civ3::ui::victory_status_command(this, a0); return 0; }
uint32_t civ3::VictoryStatus::press_key(uint32_t a0) { return civ3::ui::victory_status_raw_key(this, static_cast<int32_t>(a0)); }
uint32_t civ3::VictoryStatus::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::VictoryStatus::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::window_scroll_tracked(static_cast<civ3::Window*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::VictoryStatus::scroll_moved(int32_t a0, int32_t a1) { civ3::ui::victory_status_scroll_dragged(this, a0, a1); return 0; }
uint32_t civ3::VictoryStatus::key_down(uint32_t a0, int32_t a1) { return civ3::ui::victory_status_key_down(this, static_cast<int32_t>(a0), a1); }
void civ3::VictoryStatus::paint() { return civ3::ui::victory_status_draw(this); }
void civ3::VictoryStatus::delete_owned(uint32_t a0) { civ3::ui::victory_status_delete_from_surface(static_cast<civ3::Surface*>(this), static_cast<uint8_t>(a0)); }

// WonderSplash: wonder_movie_vtable, 0x0066fe08, wonder_movie_part_vtable, 0x0066fdf4
civ3::Vtable civ3::WonderSplash::class_vtable() const { return CIV3_VTABLE(wonder_movie_vtable); }
civ3::Vtable civ3::WonderSplash::surface_class() const { return CIV3_VTABLE(wonder_movie_part_vtable); }
void civ3::WonderSplash::delete_instance(uint32_t a0) { civ3::ui::wonder_movie_delete(this, a0); }
uint32_t civ3::WonderSplash::is_running_modal() { return static_cast<uint32_t>(civ3::ui::wonder_movie_idle(this)); }
uint32_t civ3::WonderSplash::invoke_button(int32_t a0) { civ3::ui::wonder_movie_button(this, a0); return 0; }
void civ3::WonderSplash::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::wonder_movie_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::WonderSplash::left_button_up(int32_t a0, int32_t a1) { civ3::ui::wonder_movie_click(this, a0, a1); return 0; }
uint32_t civ3::WonderSplash::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(civ3::ui::wonder_movie_key(this, a0, a1)); }
void civ3::WonderSplash::paint() { return civ3::ui::wonder_splash_draw(static_cast<civ3::Form*>(this)); }
void civ3::WonderSplash::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::wonder_movie_click(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::WonderSplash::delete_owned(uint32_t a0) { civ3::ui::wonder_movie_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// WorldSetup: world_setup_vtable, 0x00670390, world_setup_surface_vtable, 0x00670378
civ3::Vtable civ3::WorldSetup::class_vtable() const { return CIV3_VTABLE(world_setup_vtable); }
civ3::Vtable civ3::WorldSetup::surface_class() const { return CIV3_VTABLE(world_setup_surface_vtable); }
void civ3::WorldSetup::delete_instance(uint32_t a0) { civ3::ui::world_setup_delete(this, static_cast<int32_t>(a0)); }
uint32_t civ3::WorldSetup::invoke_button(int32_t a0) { civ3::ui::world_setup_command(this, a0); return 0; }
void civ3::WorldSetup::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::world_setup_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::WorldSetup::left_button_up(int32_t a0, int32_t a1) { civ3::ui::world_setup_left_up(this, a0, a1); return 0; }
uint32_t civ3::WorldSetup::key_down(uint32_t a0, int32_t a1) { return civ3::ui::world_setup_key(this, static_cast<int32_t>(a0), a1); }
void civ3::WorldSetup::paint() { return civ3::ui::world_setup_draw(this); }
void civ3::WorldSetup::delete_owned(uint32_t a0) { civ3::ui::world_setup_delete_from_surface(static_cast<civ3::Surface*>(this), static_cast<int32_t>(a0)); }
