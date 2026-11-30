#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/native.h"

namespace civ3 {

struct NoticePopup : GamePopup {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void closing() override;
	void delete_owned(uint32_t) override;
	void reset_contents() override;
	EngineTimer timer;
	uint8_t flags;
	CIV3_FIELDS(timer, flags)
	static NoticePopup* from_surface(Surface* surface) { return static_cast<NoticePopup*>(Form::from_surface(surface)); }

	void destruct();
	void on_closed();
	uint32_t close_notice_head();
};

struct TutorialPopup : GamePopup {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	void reset_contents() override;
};

struct MpWaitingPopup : GamePopup {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void delete_owned(uint32_t) override;
};

} // namespace civ3

namespace civ3::ui {

void construct_game_popup(GamePopup* self);
void destroy_game_popup(GamePopup* self);

} // namespace civ3::ui

namespace civ3::ui {
GamePopup* game_popup_construct(GamePopup* self);
uint32_t popup_slot_1ac(uint32_t unused_self, uint32_t unused_arg_0);

} // namespace civ3::ui

namespace civ3::ui {

int32_t script_line_condition(char** line);

void game_popup_draw_title(Form* form, const char* text, Surface* surface);
uint32_t script_line_skip(char* line);

} // namespace civ3::ui
