//! A Direct IP session's join: the network layer's connect, its popup run
//! until it ends, and the join tried again where it failed and nobody
//! cancelled it.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::crt::streams::{fclose, fopen, put_text};
use civ3_engine::regions::WindowId;

use crate::mp_joining::ConnectionWindow;
use crate::mp_setup_screen::NetSetupWindow;
use crate::state::UiCx;

const STR_IP_LOGFILE: &[u8] = b"IPLogfile.txt";
const STR_A_PLUS: &[u8] = b"a+";
const STR_IP_LOG_FORMAT: &[u8] = b"IP is %s, name is %s\n";

impl ConnectionWindow {
	/// (0x0047aea0, mp_connect_direct) The session at `address` joined as
	/// `name`: the players' records emptied, the layer's connect on this
	/// attempt's port, the popup set up, the line "IP is <address>, name is
	/// <name>" added to IPLogfile.txt, and the popup run; where it ended
	/// without a connection and nobody cancelled it, the join cancelled and
	/// tried again (the joining popup's). Whether it connected.
	pub fn show_ip(cx: &mut UiCx<'_>, id: WindowId, name: &[u8], address: &[u8]) -> u8 {
		// The log's line, which the original makes in 0x100 bytes of its
		// frame below its return address (0x0047af15): an address and a
		// name of 239 characters or more together overrun it there; the
		// line is made whole instead.
		NetSetupWindow::initialize_players(cx);
		let attempts = cx.ui.windows.part::<ConnectionWindow>(id).attempts;
		let connect =
			crate::net::layer::join_game_by_address(cx, name, address, 0, attempts) as i32;
		let joining = cx.ui.windows.part_mut::<ConnectionWindow>(id);
		joining.connect = connect;
		joining.attempts += 1;
		ConnectionWindow::initialize(cx, id);
		if let Some(mut log) = fopen(STR_IP_LOGFILE, STR_A_PLUS) {
			let line = sprintf(
				STR_IP_LOG_FORMAT,
				&[Arg::Text(Some(address)), Arg::Text(Some(name))],
			);
			put_text(&mut log, &line);
			fclose(log);
		}
		crate::controls::window::window_show(cx, id, 0);
		crate::dispatch::set_modal(cx, id, 0, None, None);
		let joining = cx.ui.windows.part::<ConnectionWindow>(id);
		if joining.connected == 0 && joining.cancelled == 0 {
			crate::net::layer::cancel_connect(cx);
			let again = cx.ui.connection_window.id;
			let r = ConnectionWindow::show_ip(cx, again, name, address);
			cx.ui.windows.part_mut::<ConnectionWindow>(id).connected = r;
			return r;
		}
		if joining.cancelled != 0 {
			crate::net::layer::cancel_connect(cx);
		}
		cx.ui.windows.part::<ConnectionWindow>(id).connected
	}
}
