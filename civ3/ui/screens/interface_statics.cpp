// The interface's static objects that the C runtime's table of
// initialisers constructs before WinMain (src/game_start.cpp has their
// order), and the destructors they give atexit: the spaceship screen's
// colours, what the advisors say, the cursor's sprites, the citizens' art,
// the victory status, the preferences screen and a network game's join;
// and the Campaigns screen's and the citizens' art's deleting destructors.

#include "platform/lifetime.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/guest/override.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/interface_statics.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/preferences_screen.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/victory_status.h"

namespace {

template <auto Destroy>
uint32_t at_exit() {
	return platform::lifetime::on_exit(Destroy);
}

template <auto Construct, auto Destroy, class Object>
uint32_t construct_global(Object object) {
	Construct(object);
	return at_exit<Destroy>();
}

// The deleting destructors free the object when bit 0 is set.
template <class V> void delete_if(V self, uint32_t flags) {
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
}

CIV3_GLOBAL(the_victory_status, victory_status, civ3::VictoryStatus);
CIV3_GLOBAL(the_audio_preferences, preferences_screen, civ3::AudioPreferences);

// A colour of three dwords (red, green and blue), which the spaceship
// screen adds to its parts' glow.
CIV3_GLOBAL(spaceship_colors, spaceship_colors, int32_t[2][3]);
CIV3_GLOBAL(unread_spaceship_colors, unread_spaceship_colors, int32_t[2][3]);

void color(const civ3::Array<civ3::Field<int32_t>, 3>& rgb, int32_t r, int32_t g, int32_t b) {
	rgb[0] = r;
	rgb[1] = g;
	rgb[2] = b;
}

} // namespace

// The spaceship screen's two colours (civ3/ui/advisor_spaceship.cpp), each
// its own static constructor, and a copy of them that another of the
// screen's sources defines and nothing reads.
void civ3::ui::spaceship_colors_initialize() {
	color(spaceship_colors()[0], -0x44, 0x73, 0x34);
	return;
}
void civ3::ui::spaceship_ready_colors_initialize() {
	color(spaceship_colors()[1], 0x17, 0x5d, 0x40);
	return;
}
void civ3::ui::unread_spaceship_colors_initialize() {
	color(unread_spaceship_colors()[0], -0x44, 0x73, 0x34);
	return;
}
void civ3::ui::unread_spaceship_ready_colors_initialize() {
	color(unread_spaceship_colors()[1], 0x17, 0x5d, 0x40);
	return;
}
// The objects whose constructors are inlined: a vtable and the fields the
// constructor sets, and the destructor, which only puts the class's vtable
// back.
uint32_t civ3::ui::advisor_words_initialize() {
	the_advisor_words().vtable() = CIV3_VTABLE(advisor_words_vtable);
	return at_exit<&advisor_words_destroy>();
}
void civ3::ui::advisor_words_destroy() {
	the_advisor_words().vtable() = CIV3_VTABLE(advisor_words_vtable);
	return;
}
// The advisors' words' scalar deleting destructor, slot 0 of their vtable.
civ3::AdvisorWords civ3::ui::advisor_words_delete(AdvisorWords self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(advisor_words_vtable);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// The cursor's sprites, each element's constructor and destructor through
// the C runtime's iterators.
uint32_t civ3::ui::cursor_sprites_initialize() {
	civ3::crt::eh_vector_constructor_iterator(civ3::screen_cursor_sprites().ptr(), sizeof(Sprite::Layout), 23, code_of<&engine::sprite_construct>(), code_of<&engine::sprite_destruct>());
	return at_exit<&cursor_sprites_destroy>();
}
void civ3::ui::cursor_sprites_destroy() {
	civ3::crt::eh_vector_destructor_iterator(screen_cursor_sprites().ptr(), sizeof(Sprite::Layout), 23, code_of<&engine::sprite_destruct>());
	return;
}
// The constructor at 0x004ac290 builds the 0x208 sprites and empties the
// two cached paths that the art loaders check.
civ3::CitizenArt civ3::ui::citizen_art_construct(CitizenArt self) {
	civ3::crt::eh_vector_constructor_iterator(self.sprites().ptr(), sizeof(Sprite::Layout), CitizenArt::sprite_count, code_of<&engine::sprite_construct>(), code_of<&engine::sprite_destruct>());
	self.vtable() = CIV3_VTABLE(citizen_art_vtable);
	self.heads_file().bytes()[0] = 0;
	self.texts_file().bytes()[0] = 0;
	return self;
}
void civ3::ui::citizen_art_destruct(CitizenArt self) {
	self.vtable() = CIV3_VTABLE(citizen_art_vtable);
	civ3::crt::eh_vector_destructor_iterator(self.sprites().ptr(), sizeof(Sprite::Layout), CitizenArt::sprite_count, code_of<&engine::sprite_destruct>());
	return;
}
civ3::CitizenArt civ3::ui::citizen_art_delete(CitizenArt self, uint32_t flags) {
	citizen_art_destruct(self);
	delete_if(self, flags);
	return self;
}
uint32_t civ3::ui::citizen_art_destroy() { return (civ3::ui::citizen_art_destruct(the_citizen_art()), 0u); }
uint32_t civ3::ui::citizen_art_initialize() {
	return construct_global<&citizen_art_construct, &citizen_art_destroy>(the_citizen_art());
}
uint32_t civ3::ui::victory_status_initialize() {
	return construct_global<&ui::victory_status_construct, &victory_status_destroy>(the_victory_status());
}
void civ3::ui::victory_status_destroy() {
	civ3::ui::victory_status_destruct(the_victory_status());
	return;
}
uint32_t civ3::ui::preferences_initialize() {
	return construct_global<&civ3::ui::preferences_construct, &preferences_destroy>(the_audio_preferences());
}
uint32_t civ3::ui::preferences_destroy() { return civ3::ui::preferences_destruct(the_audio_preferences()); }
// A network game's join: no name, nothing to connect to (the empty string
// appended to what the loader left, zeros), not direct and not pending.
void civ3::ui::mp_join_initialize() {
	civ3::mp_join_name().bytes()[0] = 0;
	civ3::bytes_of(civ3::mp_join_connect()).strcat(::civ3::source_literals::str_none.get());
	civ3::mp_join_direct() = 0;
	civ3::mp_join_pending() = 0;
}
// The campaign screen's deleting destructor, and its form part's (0x274
// into it).
civ3::CampaignScreen civ3::ui::campaign_screen_delete(CampaignScreen self, uint32_t flags) {
	hall_of_fame::screen_destruct(self);
	delete_if(self, flags);
	return self;
}
civ3::CampaignScreen civ3::ui::campaign_screen_part_delete(Surface part, uint32_t flags) {
	return campaign_screen_delete(Form::from_surface(part).as<CampaignScreen>(), flags);
}
