// The rules' interface (civ3/include/civ3/game/interface.h): the one the
// interface installs, and the popups that rules build on it.
#include "civ3/game/interface.h"

namespace civ3::game {

namespace {
Interface* installed = nullptr;
}

Interface& the_interface() { return *installed; }
void set_interface(Interface& ui) { installed = &ui; }

Popup::Popup(PopupKind kind) : ui_(the_interface()), form_(ui_.popup_open(kind)) {}
Popup::~Popup() { ui_.popup_release(form_); }

int32_t Popup::text(gaddr<const char> script, gaddr<const char> key, int32_t choice, gaddr<const char> field, uint32_t flags) {
	return ui_.popup_text(form_, script, key, choice, field, flags);
}
int32_t Popup::text(gaddr<const char> key, int32_t choice, gaddr<const char> field, uint32_t flags) {
	return ui_.popup_text(form_, ui_.popup_script(), key, choice, field, flags);
}
void Popup::base_text(gaddr<const char> key, uint32_t flags) { ui_.popup_base_text(form_, key, flags); }
int32_t Popup::add_text(gaddr<const char> text, bool first) { return ui_.popup_add_text(form_, text, first); }
int32_t Popup::add_choice(gaddr<const char> text, int32_t value) { return ui_.popup_add_choice(form_, text, value); }
void Popup::add_field(gaddr<const char> label, gaddr<const char> text, int32_t size) { ui_.popup_add_field(form_, label, text, size); }
gaddr<char> Popup::entered() { return ui_.popup_entered(form_); }
void Popup::title(gaddr<const char> text) { ui_.popup_title(form_, text); }
void Popup::add_flags(uint32_t flags) { ui_.popup_add_flags(form_, flags); }
void Popup::sprite_picture(Sprite* picture, int32_t id) { ui_.popup_sprite_picture(form_, picture, id); }
void Popup::drop_picture(Sprite* picture) { ui_.popup_drop_picture(form_, picture); }
void Popup::place() { ui_.popup_place(form_); }
void Popup::picture(PopupPicture picture, int32_t id, int32_t kind) { ui_.popup_picture(form_, picture, id, kind); }
int32_t Popup::show() { return ui_.popup_show(form_); }
void Popup::open() { ui_.popup_reopen(form_); }
void Popup::end(PopupEnd how) { ui_.popup_end(form_, how); }

} // namespace civ3::game
