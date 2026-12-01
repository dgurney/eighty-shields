#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/gamespy_staging.h"

#include "civ3/crt/runtime.h"
#include "civ3/exe_names.h"
#include "civ3/ui/state.h"

civ3::GamespyPicker::GamespyPicker() { unknown_34bc = 0; }
civ3::GamespyPicker::~GamespyPicker() { unknown_34bc = 0; }

civ3::GamespyStaging::GamespyStaging() = default;
// The members' destructors the original inlines (the scroll bars', the chat
// field's and the sprites') are theirs.
civ3::GamespyStaging::~GamespyStaging() = default;

// The deleting destructor (its vtable's slot 0, 0x004968c0) and the same
// from its surface's (0x004997e0).
void civ3::GamespyStaging::delete_instance(uint32_t flags) {
	this->~GamespyStaging();
	if (flags & 1) crt::operator_delete(this);
}

void civ3::GamespyStaging::delete_owned(uint32_t flags) {
	static_cast<GamespyStaging*>(Form::from_surface(static_cast<Surface*>(this)))->GamespyStaging::delete_instance(flags);
}

namespace civ3::ui {

int32_t gamespy_staging_static_initialize() {
	new (&::civ3::the_gamespy_staging()) GamespyStaging;
	return platform::lifetime::on_exit(&civ3::ui::gamespy_staging_static_destroy);
}

void gamespy_staging_static_destroy() {
	std::destroy_at(&::civ3::the_gamespy_staging());
}

} // namespace civ3::ui

