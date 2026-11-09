// The advisors' form (civ3/include/civ3/ui/advisors_form.h).

#include "civ3/ui/advisors_form.h"

#include "civ3/override.h"

CIV3_RECOMPILED(mp_poll);

namespace civ3::ui {

namespace {

using F = AdvisorsFormFields;

uint32_t current(rc::Cpu& c, Form self) { return rc::rd32(c.mem, self.addr + F::current); }

uint32_t screen(rc::Cpu& c, Form self) {
	return rc::rd32(c.mem, self.addr + F::screens + current(c, self) * 4);
}

} // namespace

void advisors_refresh(rc::Cpu& c, Form self) {
	if (!screen(c, self)) return;
	direct<window_refresh>(c, self);
	if (static_cast<uint8_t>(call_virtual(c, screen(c, self), F::shows_itself)))
		call_virtual(c, screen(c, self), Window::open, {0});
	if (current(c, self) != 5) return;
	direct<window_refresh>(c, self);
	call_virtual(c, screen(c, self), Window::refresh);
}

bool advisors_can_close(rc::Cpu& c, Form self) {
	if (const uint32_t shown = screen(c, self)) {
		if (!static_cast<uint8_t>(call_virtual(c, shown, F::can_close))) return false;
		call_virtual(c, screen(c, self), Window::close);
		rc::wr8(c.mem, globals::advisors_redraw, 1);
	}
	return true;
}

int32_t advisors_poll(rc::Cpu& c, Form self) {
	call(c, civ3_mp_poll, {});
	const uint32_t shown = screen(c, self);
	if (shown && current(c, self) != 6) call_virtual(c, shown, F::poll);
	return 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(advisors_refresh, civ3::ui::advisors_refresh);
CIV3_ADAPTER(advisors_can_close, civ3::ui::advisors_can_close);
CIV3_ADAPTER(advisors_poll, civ3::ui::advisors_poll);
