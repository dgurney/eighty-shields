// The interface's static objects' constructors and destructors
// (civ3/ui/screens/interface_statics.cpp).
#pragma once

#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/scenario_art.h"

namespace civ3::ui {

void spaceship_colors_initialize();
void spaceship_ready_colors_initialize();
void unread_spaceship_colors_initialize();
void unread_spaceship_ready_colors_initialize();
uint32_t advisor_words_initialize();
void advisor_words_destroy();
AdvisorWords* advisor_words_delete(AdvisorWords* self, uint32_t flags);
uint32_t cursor_sprites_initialize();
void cursor_sprites_destroy();
// The citizens' art (0x004ac290): its 0x208 sprites, and the two cached
// paths that the art loaders check emptied.
CitizenArt* citizen_art_construct(CitizenArt* self);
void citizen_art_destruct(CitizenArt* self);
CitizenArt* citizen_art_delete(CitizenArt* self, uint32_t flags);
uint32_t citizen_art_initialize();
uint32_t citizen_art_destroy();
uint32_t victory_status_initialize();
void victory_status_destroy();
uint32_t preferences_initialize();
uint32_t preferences_destroy();
void mp_join_initialize();
CampaignScreen* campaign_screen_delete(CampaignScreen* self, uint32_t flags);
CampaignScreen* campaign_screen_part_delete(Surface* part, uint32_t flags);

} // namespace civ3::ui
