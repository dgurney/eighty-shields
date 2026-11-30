// The interface's classes that stand on their own: each class's identity,
// its original vtable, and the methods called through it, each the function
// its vtable's slot holds.
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/ui/interface_statics.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/scenario_art.h"

// high_score_vtable, 0x0066d364
civ3::Vtable civ3::HighScore::class_vtable() const { return CIV3_VTABLE(high_score_vtable); }
void civ3::HighScore::delete_with(uint32_t flags) { civ3::hall_of_fame::score_delete(this, static_cast<uint8_t>(flags)); }

// high_score_list_vtable, 0x0066d360
civ3::Vtable civ3::HighScoreList::class_vtable() const { return CIV3_VTABLE(high_score_list_vtable); }
void civ3::HighScoreList::delete_with(uint32_t flags) { civ3::hall_of_fame::score_list_delete(this, static_cast<uint8_t>(flags)); }

// advisor_words_vtable, 0x00666aa4
civ3::Vtable civ3::AdvisorWords::class_vtable() const { return CIV3_VTABLE(advisor_words_vtable); }
void civ3::AdvisorWords::delete_with(uint32_t flags) { civ3::ui::advisor_words_delete(this, flags); }

// map_message_vtable, 0x0066b6e0
civ3::Vtable civ3::MapMessage::class_vtable() const { return CIV3_VTABLE(map_message_vtable); }
void civ3::MapMessage::delete_with(uint32_t flags) { civ3::ui::map_message_delete(this, flags); }

// citizen_art_vtable, 0x00668f68
civ3::Vtable civ3::CitizenArt::class_vtable() const { return CIV3_VTABLE(citizen_art_vtable); }
void civ3::CitizenArt::delete_with(uint32_t flags) { civ3::ui::citizen_art_delete(this, flags); }

// file_browser_vtable, 0x00668d78
civ3::Vtable civ3::FileBrowser::class_vtable() const { return CIV3_VTABLE(file_browser_vtable); }
void civ3::FileBrowser::delete_with(uint32_t flags) { civ3::ui::file_browser_delete(this, flags); }

// leader_art_vtable, 0x0066a630
civ3::Vtable civ3::LeaderArt::class_vtable() const { return CIV3_VTABLE(leader_art_vtable); }
void civ3::LeaderArt::delete_with(uint32_t flags) { civ3::ui::leader_art_delete(this, static_cast<int32_t>(flags)); }
