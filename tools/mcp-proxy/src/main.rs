#![forbid(unsafe_code)]
//! Keep the harness's MCP session alive across game restarts. Discovery and
//! initialization are local. Only a tool call needs a running game.

use std::error::Error as StdError;
use std::net::{Ipv4Addr, SocketAddrV4};
use std::time::Duration;

use civ3_mcp_tools::Tools;
use http_body_util::{BodyExt, Full};
use hyper::Request;
use hyper::body::Bytes;
use hyper::client::conn::http1;
use hyper_util::rt::TokioIo;
use rmcp::handler::server::router::tool::ToolRouter;
use rmcp::model::{
	CallToolRequest, CallToolRequestParams, CallToolResponse, CallToolResult, ClientRequest,
	ContentBlock, DiscoverRequest, GetMeta, Implementation, JsonRpcRequest as RpcRequest,
	ProtocolVersion, RequestId, RequestMetaObject, ServerConfig, ServerJsonRpcMessage as Answer,
	ServerResult,
};
use rmcp::service::RequestContext;
use rmcp::transport::{async_rw::JsonRpcMessageCodec as RpcCodec, stdio_pipes};
use rmcp::{ErrorData, RoleServer, ServerHandler, ServiceExt, tool_handler};
use tokio::net::TcpStream;
use tokio::time::timeout;
use tokio_util::bytes::BytesMut;
use tokio_util::codec::{Decoder, Encoder};
use tokio_util::task::AbortOnDropHandle;

type Error = Box<dyn StdError + Send + Sync>;

struct Proxy {
	address: SocketAddrV4,
	tools: ToolRouter<Tools>,
}

fn failed(message: String) -> CallToolResponse {
	CallToolResult::error(vec![ContentBlock::text(message)]).into()
}

#[tool_handler(router = self.tools)]
impl ServerHandler for Proxy {
	fn get_info(&self) -> ServerConfig {
		civ3_mcp_tools::server_info()
	}

	async fn call_tool(
		&self,
		request: CallToolRequestParams,
		context: RequestContext<RoleServer>,
	) -> Result<CallToolResponse, ErrorData> {
		if !self.tools.has_route(&request.name) {
			return Err(ErrorData::invalid_params(
				format!("unknown tool: {}", request.name),
				None,
			));
		}
		tokio::select! {
			() = context.ct.cancelled() => Ok(failed("cancelled by the client".into())),
			answer = self.forward(request) => answer,
		}
	}
}

impl Proxy {
	async fn forward(&self, params: CallToolRequestParams) -> Result<CallToolResponse, ErrorData> {
		let address = self.address;
		let mut game = match Game::connect(address).await {
			Ok(game) => game,
			Err(reason) => {
				return Ok(failed(format!(
					"Game MCP unavailable at http://{address}/mcp ({reason}). Start the development build with CIV3R_MCP={}.",
					address.port()
				)));
			}
		};
		// Once sent, input may have taken effect even if the answer was lost.
		let input = params.name == "input";
		match game.post(CallToolRequest::new(params).into(), 1).await {
			Ok(Answer::Response(response)) => match response.result {
				ServerResult::CallToolResult(result) => Ok(result.into()),
				_ => Ok(failed(format!("Unexpected tool result from {address}"))),
			},
			Ok(Answer::Error(error)) => Err(error.error),
			Ok(_) => Ok(failed(format!("Unexpected MCP response from {address}"))),
			Err(error) => {
				let warning = if input {
					" Check the game state before repeating input."
				} else {
					""
				};
				Ok(failed(format!(
					"Lost the game's reply from {address} ({error}).{warning}"
				)))
			}
		}
	}
}

// A new connection for each call. Dropping it on cancellation lets the game
// abandon any remaining steps, including input.
struct Game {
	address: SocketAddrV4,
	sender: http1::SendRequest<Full<Bytes>>,
	_driver: AbortOnDropHandle<Result<(), hyper::Error>>,
}

impl Game {
	async fn connect(address: SocketAddrV4) -> Result<Self, Error> {
		timeout(Duration::from_millis(250), Self::discover(address)).await?
	}

	async fn discover(address: SocketAddrV4) -> Result<Self, Error> {
		let stream = TcpStream::connect(address).await?;
		let (sender, connection) = http1::handshake(TokioIo::new(stream)).await?;
		let mut game = Self {
			address,
			sender,
			_driver: AbortOnDropHandle::new(tokio::spawn(connection)),
		};
		// The port can belong to another application. Check the server on
		// this same socket before sending input or allowing a long wait.
		let answer = game.post(DiscoverRequest::default().into(), 0).await?;
		if let Answer::Response(response) = answer
			&& let ServerResult::DiscoverResult(info) = response.result
			&& info
				.server_info()
				.is_some_and(|server| server.name == civ3_mcp_tools::SERVER_NAME)
		{
			return Ok(game);
		}
		Err("expected the Eighty Shields MCP server".into())
	}

	async fn post(&mut self, mut message: ClientRequest, id: i64) -> Result<Answer, Error> {
		let version = ProtocolVersion::V_2026_07_28;
		let mut request = Request::post("/mcp")
			.header("Host", self.address.to_string())
			.header("Content-Type", "application/json")
			.header("Accept", "application/json, text/event-stream")
			.header("MCP-Protocol-Version", version.as_str())
			.header("Mcp-Method", message.method());
		if let ClientRequest::CallToolRequest(call) = &message {
			request = request.header("Mcp-Name", call.params.name.as_ref());
		}
		*message.get_meta_mut() = RequestMetaObject::with_client_context(
			version,
			Implementation::from_build_env(),
			Default::default(),
		);
		let mut body = BytesMut::new();
		RpcCodec::new().encode(RpcRequest::new(RequestId::Number(id), message), &mut body)?;
		self.sender.ready().await?;
		let response = self
			.sender
			.send_request(request.body(Full::new(body.freeze()))?)
			.await?;
		if !response.status().is_success() {
			return Err(format!("HTTP {}", response.status()).into());
		}
		let mut bytes = BytesMut::from(response.into_body().collect().await?.to_bytes());
		RpcCodec::new()
			.decode_eof(&mut bytes)?
			.ok_or_else(|| "empty response".into())
	}
}

#[tokio::main(flavor = "current_thread")]
async fn main() -> Result<(), Error> {
	let port = match std::env::args().nth(1) {
		Some(port) => port.parse()?,
		None => 7303,
	};
	let proxy = Proxy {
		address: SocketAddrV4::new(Ipv4Addr::LOCALHOST, port),
		tools: Tools::tool_router(),
	};
	proxy.serve(stdio_pipes()).await?.waiting().await?;
	Ok(())
}
