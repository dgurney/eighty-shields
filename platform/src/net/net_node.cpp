// Adapter between the game's C++ listener and the Rust session.

#include "net_node.h"
#include "civ3-net/src/bridge.rs.h"

#include "build_stamp.h"
#include "platform/clock.h"
#include "platform/host/config.h"
#include "platform/host/rounds.h"
#include "platform/log.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <random>
#include <string_view>

namespace platform::net {

namespace {

constexpr const char* kUncomparedAdvice =
	"\nTo play anyway, both players set AllowUncomparedBuilds=1 in the [Network] section of civ3remaster.ini. If "
	"the builds differ, the game can go out of step between the two machines.";

Guid make_instance() {
	static std::mutex lock;
	std::lock_guard guard(lock);
	static std::mt19937 rng{platform::clock::deterministic() ? 0x4e455438u : std::random_device{}()};
	Guid g;
	for (size_t i = 0; i < g.size(); i += 4) {
		const uint32_t r = rng();
		for (size_t k = 0; k < 4; ++k) g[i + k] = static_cast<uint8_t>(r >> (8 * k));
	}
	g[7] = static_cast<uint8_t>((g[7] & 0x0f) | 0x40); // UUID v4
	g[8] = static_cast<uint8_t>((g[8] & 0x3f) | 0x80);
	return g;
}

} // namespace

NodeOptions options_from_environment() {
	NodeOptions o;
	if (const char* v = std::getenv("CIV3R_NET_PORT"); v && *v) {
		const unsigned long p = std::strtoul(v, nullptr, 10);
		if (p > 0 && p <= 65536u - kPorts) o.port_base = static_cast<uint16_t>(p);
	}
	if (const char* v = std::getenv("CIV3R_NET_LAN"); v && *v) o.lan_dir = v;
	if (const char* v = std::getenv("CIV3R_NET_TIMEOUT_MS"); v && *v)
		o.timeout_ms = static_cast<uint32_t>(std::strtoul(v, nullptr, 10));
	o.gated = platform::clock::deterministic();
	o.identity = host::net::identity();
	o.allow_uncompared = platform::host::config().allow_uncompared_builds;
	return o;
}

} // namespace platform::net

namespace platform::host::net {

bool Identity::comparable() const {
	return platform::net::bridge::comparable_key({reinterpret_cast<const uint8_t*>(inputs_key.data()), inputs_key.size()});
}

Identity identity() {
	Identity i;
	i.protocol = platform::net::bridge::protocol_version();
	i.inputs_key = std::string(platform::build_stamp::inputs_key());
	if (const char* v = std::getenv("CIV3R_NET_BUILD_KEY"); v && *v) i.inputs_key = v;
	return i;
}

std::string identity_differences(const Identity& mine, const Identity& other, bool other_is_host) {
	const char* whose = other_is_host ? "The host's" : "The other player's";
	std::string out;
	char b[512];
	if (other.protocol != mine.protocol) {
		std::snprintf(b, sizeof b, "%s build speaks version %u of the network protocol, this one version %u.\n", whose,
		              other.protocol, mine.protocol);
		out += b;
	}
	if (other.inputs_key != mine.inputs_key || !mine.comparable()) {
		if (other.comparable() && mine.comparable())
			std::snprintf(b, sizeof b, "%s build was made from other source code (inputs key %s; this one's is %s).\n",
			              whose, other.inputs_key.c_str(), mine.inputs_key.c_str());
		else
			std::snprintf(b, sizeof b,
			              "%s build %s the source code it was made from, and this one %s, so they can't be compared "
			              "(the inputs key is taken with bash and git as the build is made).\n",
			              whose, other.comparable() ? "knows" : "doesn't know", mine.comparable() ? "does" : "doesn't");
		out += b;
	}
	return out;
}

} // namespace platform::host::net

namespace platform::net {

namespace bridge {

uint64_t game_time_us() { return platform::clock::now_us(); }
Guid instance_guid() { return make_instance(); }
void log_message(rust::Str message, bool warning) {
	const std::string text(message);
	platform::log(warning ? LogLevel::warn : LogLevel::info, "net: %s", text.c_str());
}

} // namespace bridge

namespace {

using Bytes = rust::Slice<const uint8_t>;

template <typename C>
rust::Vec<uint8_t> copy_bytes(const C& input) {
	rust::Vec<uint8_t> out;
	out.reserve(input.size());
	for (auto b : input) out.push_back(static_cast<uint8_t>(b));
	return out;
}

bridge::PlayerInfo to_rust(const PlayerInfo& i) { return {copy_bytes(i.name), copy_bytes(i.data), i.local, i.host}; }
bridge::Address to_rust(const Address& a) { return {copy_bytes(a.host), a.port}; }
bridge::Description to_rust(const Description& d) {
	return {d.migrate_host, d.instance, d.application, d.max_players, d.players, copy_bytes(d.name),
	        copy_bytes(d.password), copy_bytes(d.reserved), copy_bytes(d.application_reserved)};
}
Address from_rust(const bridge::Address& a) { return {{a.host.begin(), a.host.end()}, a.port}; }
Description from_rust(const bridge::Description& d) {
	return {d.migrate_host, d.instance, d.application, d.max_players, d.players, {d.name.begin(), d.name.end()},
	        {d.password.begin(), d.password.end()}, {d.reserved.begin(), d.reserved.end()},
	        {d.application_reserved.begin(), d.application_reserved.end()}};
}

} // namespace

struct Node::Impl final : bridge::Callbacks {
	explicit Impl(NodeOptions o)
		: options(std::move(o)), session(bridge::new_session({
		      options.port_base, copy_bytes(options.name), copy_bytes(options.lan_dir), options.timeout_ms,
		      options.gated, options.allow_uncompared, {options.identity.protocol, copy_bytes(options.identity.inputs_key)}
		  })) {}

	NodeOptions options;
	rust::Box<bridge::Session> session;
	// Every entry to the Rust session is serialized, including entries from
	// process shutdown. Listener calls can enter it again on the same thread.
	std::recursive_mutex lock;
	Listener* listener = nullptr;
	mutable std::vector<std::string> warnings;

	void deliver(const Event& e) const { if (listener) listener->event(e); }
	void created(Player id) const override {
		Event e{Event::Kind::player_created};
		e.player = id;
		deliver(e);
	}
	void destroyed(Player id, Reason why) const override {
		Event e{Event::Kind::player_destroyed};
		e.player = id;
		e.reason = why;
		deliver(e);
	}
	void received(Player id, Bytes bytes) const override {
		Event e{Event::Kind::received};
		e.player = id;
		e.data.assign(bytes.begin(), bytes.end());
		deliver(e);
	}
	void changed() const override { deliver(Event{Event::Kind::description_changed}); }
	void found(bridge::Description d, bridge::Address at, uint32_t rtt, rust::Vec<uint8_t> reply) const override {
		Event e{Event::Kind::host_found};
		e.found = {from_rust(d), from_rust(at), rtt};
		e.data.assign(reply.begin(), reply.end());
		deliver(e);
	}
	void joined(Result why, Player id, Bytes reply) const override {
		Event e{Event::Kind::join_result};
		e.result = why;
		e.player = id;
		e.data.assign(reply.begin(), reply.end());
		deliver(e);
	}
	void ended(Reason why) const override {
		Event e{Event::Kind::session_ended};
		e.reason = why;
		deliver(e);
	}
	void migrated(Player id) const override {
		Event e{Event::Kind::host_migrated};
		e.player = id;
		deliver(e);
	}
	bridge::Answer query(bool joining, Bytes bytes) const override {
		if (!listener) return {};
		const std::span data(bytes.data(), bytes.size());
		const auto a = joining ? listener->join_query(data) : listener->find_query(data);
		return {a.accept, copy_bytes(a.reply)};
	}
	void warn_build(bridge::BuildIdentity other, Result result, bool host) const override {
		const host::net::Identity peer{other.protocol, {other.key.begin(), other.key.end()}};
		const std::string why = host::net::identity_differences(options.identity, peer, host);
		const char* title;
		std::string message;
		if (result == Result::uncompared_build) {
			title = "Civ3 Remaster: builds that can't be compared";
			message = host ? "This game's host turned this player away: " :
			                 "A player tried to join this game and was turned away: ";
			message += "neither build knows the source code it was made from, so they may be different builds.\n\n";
			message += why + kUncomparedAdvice;
		} else {
			title = "Civ3 Remaster: another build";
			message = host ? "This game's host runs another build of Civ3 Remaster, so this one can't join it.\n\n" :
			                 "A player with another build of Civ3 Remaster tried to join this game and was turned away.\n\n";
			message += why + "\nBoth players need the same build, made from the same source code.";
		}
		PLATFORM_WARN("net: %s: %s", title, message.c_str());
		warnings.push_back(message);
		if (options.gated) return;
		if (const char* v = std::getenv("CIV3R_HEADLESS"); v && *v && std::string_view(v) != "0") return;
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, title, message.c_str(), nullptr);
	}
};

Node::Node(NodeOptions options) : impl_(std::make_unique<Impl>(std::move(options))) {}
Node::~Node() { stop(); }

Result Node::start(Listener* listener) {
	std::lock_guard guard(impl_->lock);
	if (impl_->listener) return Result::already_started;
	impl_->listener = listener;
	impl_->session->start();
	return Result::ok;
}
void Node::stop() {
	std::lock_guard guard(impl_->lock);
	impl_->session->stop();
	impl_->listener = nullptr;
}
Result Node::host(const Description& desc, const PlayerInfo& info) {
	platform::host::rounds::effect("net::host");
	std::lock_guard guard(impl_->lock);
	return impl_->listener ? impl_->session->host(*impl_, to_rust(desc), to_rust(info)) : Result::not_started;
}
Result Node::find_hosts(const Guid& app, const std::optional<Address>& at, std::span<const uint8_t> data) {
	std::lock_guard guard(impl_->lock);
	return impl_->listener ? impl_->session->find(app, at.has_value(), at ? to_rust(*at) : bridge::Address{}, Bytes(data))
	                       : Result::not_started;
}
void Node::stop_finding() {
	std::lock_guard guard(impl_->lock);
	impl_->session->stop_finding();
}
Result Node::join(const Address& at, const PlayerInfo& info, std::span<const uint8_t> data, bool wait) {
	platform::host::rounds::effect("net::join");
	std::lock_guard guard(impl_->lock);
	return impl_->listener ? impl_->session->join(*impl_, to_rust(at), to_rust(info), Bytes(data), wait) : Result::not_started;
}
void Node::stop_joining() {
	std::lock_guard guard(impl_->lock);
	impl_->session->stop_joining();
}
Result Node::leave() {
	platform::host::rounds::effect("net::leave");
	std::lock_guard guard(impl_->lock);
	return impl_->listener ? impl_->session->leave(*impl_) : Result::not_started;
}
Result Node::send(Player to, std::span<const uint8_t> data, bool loopback) {
	platform::host::rounds::effect("net::send");
	std::lock_guard guard(impl_->lock);
	return impl_->listener ? impl_->session->send(to, Bytes(data), loopback) : Result::not_started;
}
std::vector<Player> Node::players() {
	std::lock_guard guard(impl_->lock);
	const auto ids = impl_->session->players();
	return {ids.begin(), ids.end()};
}
std::optional<PlayerInfo> Node::player_info(Player id) {
	std::lock_guard guard(impl_->lock);
	bridge::PlayerInfo i;
	if (!impl_->session->player_info(id, i)) return {};
	return PlayerInfo{{i.name.begin(), i.name.end()}, {i.data.begin(), i.data.end()}, i.local, i.host};
}
Result Node::set_local_info(const PlayerInfo& i) {
	platform::host::rounds::effect("net::set_local_info");
	std::lock_guard guard(impl_->lock);
	return impl_->listener ? impl_->session->set_info(to_rust(i)) : Result::not_started;
}
std::optional<Description> Node::description() {
	std::lock_guard guard(impl_->lock);
	bridge::Description d{};
	if (!impl_->session->description(d)) return {};
	return from_rust(d);
}
Result Node::set_description(const Description& d) {
	platform::host::rounds::effect("net::set_description");
	std::lock_guard guard(impl_->lock);
	return impl_->listener ? impl_->session->set_description(to_rust(d)) : Result::not_started;
}
std::vector<Address> Node::host_addresses() {
	std::lock_guard guard(impl_->lock);
	std::vector<Address> out;
	for (const auto& a : impl_->session->addresses()) out.push_back(from_rust(a));
	return out;
}
void Node::dispatch() {
	std::lock_guard guard(impl_->lock);
	if (impl_->listener) impl_->session->dispatch(*impl_);
}
uint64_t Node::next_due_us() {
	std::lock_guard guard(impl_->lock);
	return impl_->session->next_due_us();
}
void Node::take() {
	std::lock_guard guard(impl_->lock);
	impl_->session->take();
}
void Node::leave_quietly() {
	std::lock_guard guard(impl_->lock);
	impl_->session->stop();
	impl_->listener = nullptr;
}
bool Node::flush(uint64_t ms, std::string& error) {
	std::lock_guard guard(impl_->lock);
	if (impl_->session->flush(ms)) return true;
	error = "what this machine sent did not reach the others within " + std::to_string(ms) + " ms";
	return false;
}
bool Node::wait_players(uint32_t count, uint64_t ms, std::string& error) {
	std::lock_guard guard(impl_->lock);
	const auto failure = impl_->session->wait_players(count, ms);
	if (failure.empty()) return true;
	error.assign(failure.data(), failure.size());
	return false;
}
uint16_t Node::port() {
	std::lock_guard guard(impl_->lock);
	return impl_->session->port();
}
std::vector<std::string> Node::told() {
	std::lock_guard guard(impl_->lock);
	return impl_->warnings;
}
void Node::sever() {
	std::lock_guard guard(impl_->lock);
	impl_->session->sever();
	impl_->listener = nullptr;
}

} // namespace platform::net
