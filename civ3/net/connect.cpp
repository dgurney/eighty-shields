// A Direct IP session's join (civ3/include/civ3/net/mp_connect.h): the
// network layer's connect, its popup run until it ends, and the join tried
// again where it failed and nobody cancelled it.

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/mp_connect.h"
#include "civ3/ui/controls.h"

CIV3_RECOMPILED(mp_player_records_clear);
CIV3_RECOMPILED(mp_connect);
CIV3_RECOMPILED(mp_connecting_set_up);
CIV3_RECOMPILED(fprintf);

namespace civ3::net {

namespace {

constexpr uint32_t cancel_async_operation = 0x14; // IDirectPlay8Peer's vtable
constexpr uint32_t dpncancel_connect = 1;

} // namespace

uint32_t cancel_connect(rc::Cpu& c) {
	const uint32_t peer = rc::rd32(c.mem, globals::dplay_peer);
	return call_indirect(c, rc::rd32(c.mem, rc::rd32(c.mem, peer) + cancel_async_operation), {peer, 0, dpncancel_connect});
}

uint8_t connect_direct(rc::Cpu& c, MpConnecting self, gaddr<const char> name, gaddr<const char> address) {
	// The log's line, where the original's frame has it.
	constexpr uint32_t line_at = 0x100;
	call_method(c, civ3_mp_player_records_clear, globals::mp_session);
	self.connect_result() = call_at(c, line_at, civ3_mp_connect, {name.addr, address.addr, 0, static_cast<uint32_t>(self.attempts().get())});
	self.attempts() += 1;
	call_method(c, civ3_mp_connecting_set_up, self.addr);
	if (const gaddr<CrtFile> log = direct_at<crt::fopen>(c, line_at, gaddr<const char>(globals::str_ip_logfile),
	                                                      gaddr<const char>(globals::str_a_plus));
	    log.addr) {
		// The line is fprintf's format, as the original passes it.
		const uint32_t line = c.esp - line_at;
		crt::format(c, line, globals::str_ip_log_format, crt::string_arg(c, address.addr), crt::string_arg(c, name.addr));
		call_at(c, line_at, civ3_fprintf, {log.addr, line});
		direct_at<crt::fclose>(c, line_at, log);
	}
	direct_at<ui::window_open>(c, line_at, Window(c.mem, self.addr), 0u);
	self.call_virtual(c, Window::run, {0, 0, 0});
	if (!self.connected() && !self.cancelled()) {
		direct<cancel_connect>(c);
		const uint8_t r = direct<connect_direct>(c, MpConnecting(c.mem, globals::mp_connecting), name, address);
		self.connected() = r;
		return r;
	}
	if (self.cancelled()) direct<cancel_connect>(c);
	return self.connected();
}

} // namespace civ3::net

CIV3_ADAPTER(mp_connect_direct, civ3::net::connect_direct);
CIV3_ADAPTER(dplay_cancel_connect, civ3::net::cancel_connect);
