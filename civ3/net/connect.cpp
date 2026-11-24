// A Direct IP session's join (civ3/include/civ3/net/mp_connect.h): the
// network layer's connect, its popup run until it ends, and the join tried
// again where it failed and nobody cancelled it.

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_connect.h"
#include "civ3/net/setup_resets.h"
#include "civ3/ui/controls.h"

#include <algorithm>
#include <cstring>

CIV3_HAND_WRITTEN(mp_joining_setup);

namespace civ3::net {

uint8_t connect_direct(rc::Cpu& c, MpConnecting self, gaddr<const char> name, gaddr<const char> address) {
	// The log's line, where the original's frame has it: 0x100 bytes below
	// the return address (0x0047af15). A line longer than that, of an
	// address and a name of 239 characters or more together, overruns the
	// original's frame and its return address; the rewrite's frame is then
	// as deep as the line, the calls below it (docs/re/departures.md, "The
	// Direct IP log line past its frame").
	const uint32_t length = static_cast<uint32_t>(std::strlen(ptr(c, globals::str_ip_log_format)) - 4 +
	                                              std::strlen(ptr(c, address.addr)) + std::strlen(ptr(c, name.addr)));
	const uint32_t line_at = std::max<uint32_t>(0x100, (length + 1 + 3) & ~3u);
	direct<player_records_clear>(c, the_mp_session(c));
	self.connect_result() = direct_at<connect>(c, line_at, name, address, uint8_t{0}, self.attempts().get());
	self.attempts() += 1;
	call_method(c, civ3_mp_joining_setup, self.addr);
	if (const gaddr<CrtFile> log = direct_at<crt::fopen>(c, line_at, gaddr<const char>(globals::str_ip_logfile),
	                                                      gaddr<const char>(globals::str_a_plus));
	    log.addr) {
		// The line is fprintf's format, as the original passes it, with no
		// arguments: a '%' of the name or the address converts what follows
		// the format's slot, the line's own bytes, with MSVC 6's
		// conversions, which only the compatibility formatting has.
		const uint32_t line = c.esp - line_at;
		crt::format(c, line, globals::str_ip_log_format, crt::string_arg(c, address.addr), crt::string_arg(c, name.addr));
		crt::print_list(c, line_at, log.addr, line, line);
		direct_at<crt::fclose>(c, line_at, log);
	}
	direct_at<ui::window_open>(c, line_at, Window(c.mem, self.addr), 0u);
	self.call_virtual(c, Window::run_slot, {0, 0, 0});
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
