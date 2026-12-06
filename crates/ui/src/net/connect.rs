//! A Direct IP session's join: the network layer's connect, its popup run
//! until it ends, and the join tried again where it failed and nobody
//! cancelled it.

use civ3_base::crt::format::{Arg, print_line_format, sprintf};
use civ3_base::crt::streams::{fclose, fopen};
use civ3_base::string;
use civ3_engine::regions::WindowId;

use crate::mp_joining::MpJoining;
use crate::mp_setup_screen::MpSession;
use crate::state::UiCx;

string!(str_ip_logfile = b"IPLogfile.txt");
string!(str_a_plus = b"a+");
string!(str_ip_log_format = b"IP is %s, name is %s\n");

impl MpJoining {
	/// (0x0047aea0, mp_connect_direct) The session at `address` joined as
	/// `name`: the players' records emptied, the layer's connect on this
	/// attempt's port, the popup set up, the line "IP is <address>, name is
	/// <name>" added to IPLogfile.txt, and the popup run; where it ended
	/// without a connection and nobody cancelled it, the join cancelled and
	/// tried again (the joining popup's). Whether it connected.
	pub fn connect_direct(cx: &mut UiCx<'_>, id: WindowId, name: &[u8], address: &[u8]) -> u8 {
		// The log's line, which the original makes in 0x100 bytes of its
		// frame below its return address (0x0047af15): an address and a
		// name of 239 characters or more together overrun it there; the
		// line is made whole instead.
		let session = cx.ui.mp_session.id;
		MpSession::clear_player_records(cx, session);
		let attempts = cx.ui.windows.part::<MpJoining>(id).attempts;
		let connect = crate::net::layer::connect(cx, name, address, 0, attempts) as i32;
		let joining = cx.ui.windows.part_mut::<MpJoining>(id);
		joining.connect = connect;
		joining.attempts += 1;
		MpJoining::setup(cx, id);
		if let Some(mut log) = fopen(str_ip_logfile.get(), str_a_plus.get()) {
			// The line is fprintf's format, as the original passes it, with
			// no arguments: a '%' of the name or the address converts what
			// follows the format's slot, the line's own bytes, with MSVC 6's
			// conversions.
			let line = sprintf(
				str_ip_log_format.get(),
				&[Arg::Text(Some(address)), Arg::Text(Some(name))],
			);
			print_line_format(&mut log, &line);
			fclose(log);
		}
		crate::controls::window::window_open(cx, id, 0);
		crate::dispatch::run(cx, id, 0, None, None);
		let joining = cx.ui.windows.part::<MpJoining>(id);
		if joining.connected == 0 && joining.cancelled == 0 {
			crate::net::layer::cancel_connect(cx);
			let again = cx.ui.mp_connecting.id;
			let r = MpJoining::connect_direct(cx, again, name, address);
			cx.ui.windows.part_mut::<MpJoining>(id).connected = r;
			return r;
		}
		if joining.cancelled != 0 {
			crate::net::layer::cancel_connect(cx);
		}
		cx.ui.windows.part::<MpJoining>(id).connected
	}
}
