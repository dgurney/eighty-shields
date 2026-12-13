#![forbid(unsafe_code)]
//! The game's MCP server (the Model Context Protocol), for agents that test
//! or experiment with the game. rmcp serves its tools over HTTP at
//! 127.0.0.1, on a thread of its own and without sessions, for revision
//! 2026-07-28 and the older ones rmcp still speaks. A tool call becomes a
//! `Call` that the game's thread takes from `Server` as its window's pump
//! runs (civ3-autotest's engine) and answers once done: the server never
//! reaches the game's state, and the game's thread never waits for the
//! server.

#[cfg(test)]
mod tests;

use std::net::{Ipv4Addr, SocketAddr, TcpListener};
use std::sync::{Arc, mpsc};
use std::time::Duration;

use civ3_core::log::{Level, log};
use rmcp::transport::streamable_http_server::{
	StreamableHttpServerConfig, StreamableHttpService, session::local::LocalSessionManager,
};
use tokio_util::sync::CancellationToken;

pub use civ3_mcp_tools::{Action, Area, Button, Call, Part, Reply, Request, Wait};

/// The running server, which stops when dropped.
pub struct Server {
	calls: mpsc::Receiver<Call>,
	address: SocketAddr,
	stop: CancellationToken,
}

impl Server {
	pub fn address(&self) -> SocketAddr {
		self.address
	}

	/// The next call, if one is waiting.
	pub fn take(&self) -> Option<Call> {
		self.calls.try_recv().ok()
	}

	/// The next call, waiting up to `timeout` for one.
	pub fn wait(&self, timeout: Duration) -> Option<Call> {
		self.calls.recv_timeout(timeout).ok()
	}
}

impl Drop for Server {
	fn drop(&mut self) {
		self.stop.cancel();
	}
}

/// The endpoint's path.
const PATH: &str = "/mcp";

/// Serves at 127.0.0.1:`port` (0 for any free port), or says why it cannot.
pub fn start(port: u16) -> Result<Server, String> {
	let listener = TcpListener::bind((Ipv4Addr::LOCALHOST, port))
		.and_then(|listener| listener.set_nonblocking(true).map(|()| listener))
		.map_err(|error| format!("cannot listen on 127.0.0.1:{port}: {error}"))?;
	let address = listener
		.local_addr()
		.map_err(|error| format!("cannot listen on 127.0.0.1:{port}: {error}"))?;
	let runtime = tokio::runtime::Builder::new_current_thread()
		.enable_all()
		.build()
		.map_err(|error| format!("cannot start its runtime: {error}"))?;
	let (sender, calls) = mpsc::channel();
	let stop = CancellationToken::new();
	let serving = stop.clone();
	std::thread::Builder::new()
		.name(String::from("mcp"))
		.spawn(move || runtime.block_on(serve(listener, sender, serving)))
		.map_err(|error| format!("cannot start its thread: {error}"))?;
	log(
		Level::Info,
		format_args!("MCP: serving at http://{address}{PATH}"),
	);
	Ok(Server {
		calls,
		address,
		stop,
	})
}

async fn serve(listener: TcpListener, calls: mpsc::Sender<Call>, stop: CancellationToken) {
	let listener = match tokio::net::TcpListener::from_std(listener) {
		Ok(listener) => listener,
		Err(error) => {
			log(Level::Error, format_args!("MCP: {error}"));
			return;
		}
	};
	// Every request is answered on its own, as JSON. Browsers' pages may call
	// only from this machine: the Origin check stops another site's page
	// whose name resolves here (DNS rebinding), and rmcp's Host check
	// likewise.
	let config = StreamableHttpServerConfig::default()
		.with_legacy_session_mode(false)
		.with_json_response(true)
		.with_sse_keep_alive(None)
		.with_allowed_origins(["http://localhost:*", "http://127.0.0.1:*", "http://[::1]:*"])
		.with_cancellation_token(stop.child_token());
	let service = StreamableHttpService::new(
		move || Ok(civ3_mcp_tools::Tools::new(calls.clone())),
		Arc::new(LocalSessionManager::default()),
		config,
	);
	let router = axum::Router::new().route_service(PATH, service);
	if let Err(error) = axum::serve(listener, router)
		.with_graceful_shutdown(stop.cancelled_owned())
		.await
	{
		log(Level::Error, format_args!("MCP: {error}"));
	}
}
