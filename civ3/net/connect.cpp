// A Direct IP session's join (civ3/include/civ3/net/mp_connect.h): the
// network layer's connect, its popup run until it ends, and the join tried
// again where it failed and nobody cancelled it.

#include "civ3/crt/format.h"
#include "civ3/net/state.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/literal.h"
#include "civ3/text.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_connect.h"
#include "civ3/net/setup_resets.h"
#include "civ3/ui/mp_joining.h"

#include <algorithm>
#include <string>
#include "civ3/guest/platform.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

CIV3_STRING(str_ip_logfile, "IPLogfile.txt");
CIV3_STRING(str_a_plus, "a+");
CIV3_STRING(str_ip_log_format, "IP is %s, name is %s\n");

} // namespace

} // namespace civ3::net

uint8_t civ3::MpJoining::connect_direct(const char* name, const char* address) {
	MpJoining* self = this;
	// The log's line, where the original's frame has it: 0x100 bytes below
	// the return address (0x0047af15). A line longer than that, of an
	// address and a name of 239 characters or more together, overruns the
	// original's frame and its return address; allocate enough room for the
	// full line instead.
	const std::string_view address_text = address;
	const std::string_view name_text = name;
	const uint32_t length = static_cast<uint32_t>(
	    std::string_view(net::str_ip_log_format.get()).size() - 4 + address_text.size() + name_text.size());
	const uint32_t line_at = std::max<uint32_t>(0x100, (length + 1 + 3) & ~3u);
	the_mp_session().clear_player_records();
	self->connect = net::connect(name, address, uint8_t{0}, self->attempts);
	self->attempts += 1;
	self->setup();
	if (CrtFile* const log = crt::fopen(net::str_ip_logfile.ptr(), net::str_a_plus.ptr());
	    log) {
		// The line is fprintf's format, as the original passes it, with no
		// arguments: a '%' of the name or the address converts what follows
		// the format's slot, the line's own bytes, with MSVC 6's
		// conversions, which only the compatibility formatting has.
		std::string storage(line_at, 0);
		char* const line = pointer_from_host<char>(storage.data());
		crt::format(line, net::str_ip_log_format.ptr(), address_text.data(), name_text.data());
		crt::print_line_format(log, static_cast<const char*>(line));
		crt::fclose(log);
	}
	ui::window_open(static_cast<Window*>(self), 0u);
	self->run(0, 0, 0);
	if (!self->connected && !self->cancelled) {
		net::cancel_connect();
		const uint8_t r = the_mp_joining().connect_direct(name, address);
		self->connected = r;
		return r;
	}
	if (self->cancelled) net::cancel_connect();
	return self->connected;
}

