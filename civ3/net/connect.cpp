// A Direct IP session's join (civ3/include/civ3/net/mp_connect.h): the
// network layer's connect, its popup run until it ends, and the join tried
// again where it failed and nobody cancelled it.

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/literal.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_connect.h"
#include "civ3/net/setup_resets.h"
#include "civ3/ui/mp_joining.h"

#include <algorithm>
#include <string>
#include "civ3/guest/platform.h"

namespace civ3::net {

namespace {

CIV3_STRING(str_ip_logfile, "IPLogfile.txt");
CIV3_STRING(str_a_plus, "a+");
CIV3_STRING(str_ip_log_format, "IP is %s, name is %s\n");

} // namespace

uint8_t connect_direct(MpJoining self, gaddr<const char> name, gaddr<const char> address) {
	// The log's line, where the original's frame has it: 0x100 bytes below
	// the return address (0x0047af15). A line longer than that, of an
	// address and a name of 239 characters or more together, overruns the
	// original's frame and its return address; the rewrite's frame is then
	// as deep as the line, the calls below it (docs/re/departures.md, "The
	// Direct IP log line past its frame").
	const std::string_view address_text = Bytes(address).str();
	const std::string_view name_text = Bytes(name).str();
	const uint32_t length = static_cast<uint32_t>(
	    std::string_view(str_ip_log_format.get()).size() - 4 + address_text.size() + name_text.size());
	const uint32_t line_at = std::max<uint32_t>(0x100, (length + 1 + 3) & ~3u);
	player_records_clear(the_mp_session());
	self.connect() = connect(name, address, uint8_t{0}, self.attempts().get());
	self.attempts() += 1;
	ui::mp_joining_setup(self);
	if (const gaddr<CrtFile> log = crt::fopen(str_ip_logfile.ptr(), str_a_plus.ptr());
	    log) {
		// The line is fprintf's format, as the original passes it, with no
		// arguments: a '%' of the name or the address converts what follows
		// the format's slot, the line's own bytes, with MSVC 6's
		// conversions, which only the compatibility formatting has.
		std::string storage(line_at, 0);
		const gaddr<char> line = pointer_from_host<char>(storage.data());
		crt::format(line, str_ip_log_format.ptr(), address_text.data(), name_text.data());
		crt::print_line_format(log, line.as<const char>());
		crt::fclose(log);
	}
	ui::window_open(self.as<Window>(), 0u);
	self.form().window().run(0, 0, 0);
	if (!self.connected() && !self.cancelled()) {
		cancel_connect();
		const uint8_t r = connect_direct(the_mp_joining(), name, address);
		self.connected() = r;
		return r;
	}
	if (self.cancelled()) cancel_connect();
	return self.connected();
}

} // namespace civ3::net

