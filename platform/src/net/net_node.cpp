// Network session state machine, peer roster, build identity checks, and event dispatch.

#include "net_node.h"
#include "net_wire.h"

#include "net_identity.h"
#include "platform/clock.h"
#include "platform/host/config.h"
#include "platform/host/rounds.h"
#include "platform/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>

namespace platform::net {

namespace {

// DirectPlay connect timeout (14 retries * 200 ms); join (0x0047afa0) relies on this pacing.
constexpr uint64_t kJoinTimeoutUs = 15 * 200'000;
// DirectPlay default EnumHosts retry interval (0x0049a6e0) and host aging (0x0049b4e0).
constexpr uint64_t kEnumIntervalUs = 1'500'000;
// Time spent waiting for peers to acknowledge a goodbye on leave.
constexpr uint32_t kLeaveMs = 3000;

constexpr const char* kUncomparedAdvice =
	"\nTo play anyway, both players set AllowUncomparedBuilds=1 in the [Network] section of civ3remaster.ini. If "
	"the builds differ, the game can go out of step between the two machines.";

uint32_t now_ms() {
	using namespace std::chrono;
	return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

Guid make_instance() {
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
		if (p > 0 && p + kPorts < 65536) o.port_base = static_cast<uint16_t>(p);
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
	return !inputs_key.empty() && std::all_of(inputs_key.begin(), inputs_key.end(), [](char c) {
		return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
	});
}

Identity identity() {
	namespace id = platform::net::identity_of_build;
	Identity i;
	i.protocol = platform::net::wire::kProtocol;
	i.inputs_key = id::inputs_key;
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

Node::Node(NodeOptions options) : options_(std::move(options)) {}

Node::~Node() { stop(); }

Transport& Node::transport() {
	if (!transport_) transport_ = make_transport(*this, options_);
	return *transport_;
}

void Node::arrived(Arrival a) {
	std::lock_guard lk(inbox_lock_);
	inbox_.push_back(std::move(a));
}

uint16_t Node::port() { return transport_ ? transport_->port() : 0; }

Node::Member* Node::find(Player id) {
	for (auto& m : members_)
		if (m.id == id) return &m;
	return nullptr;
}

void Node::deliver(const Event& e) {
	if (listener_) listener_->event(e);
}

Result Node::start(Listener* listener) {
	std::lock_guard lk(lock_);
	if (listener_) return Result::already_started;
	listener_ = listener;
	next_ = 1;
	return Result::ok;
}

void Node::reset_session() {
	register_lan(false);
	role_ = Role::none;
	members_.clear();
	local_ = host_ = 0;
	description_ = {};
}

void Node::stop() {
	std::unique_lock lk(lock_);
	if (role_ == Role::hosting || role_ == Role::member) {
		lk.unlock();
		leave_quietly();
		lk.lock();
	}
	reset_session();
	finding_.reset();
	queue_.clear();
	local_info_ = {};
	listener_ = nullptr;
	lk.unlock();
	transport_.reset();
	std::lock_guard ilk(inbox_lock_);
	inbox_.clear();
}

void Node::register_lan(bool on) {
	if (!registered_.empty()) {
		std::error_code ec;
		std::filesystem::remove(registered_, ec);
		registered_.clear();
	}
	if (!on || options_.lan_dir.empty()) return;
	const uint16_t p = port();
	if (!p) return;
	std::error_code ec;
	std::filesystem::create_directories(options_.lan_dir, ec);
	registered_ = (std::filesystem::path(options_.lan_dir) / std::to_string(p)).string();
	std::ofstream(registered_).put('\n');
}

Result Node::host(const Description& description, const PlayerInfo& local) {
	platform::host::rounds::effect("net::host");
	std::unique_lock lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ != Role::none) return Result::in_session;
	if (!wire::fits(description) || !wire::fits(local)) return Result::not_allowed;
	description_ = description;
	if (description_.instance == Guid{}) description_.instance = make_instance();
	local_info_ = local;
	local_info_.local = local_info_.host = true;
	local_ = host_ = next_++;
	role_ = Role::hosting;
	const bool migrate = description_.flags & Description::migrate_host;
	const bool listening = transport().start_hosting(local_, migrate, local_info_);
	if (!listening) PLATFORM_WARN("net: hosting without a network: no other machine can join");
	else PLATFORM_INFO("net: hosting at port %u", port());
	members_ = {{local_, local_info_, {}}};
	register_lan(listening);
	Event created{Event::Kind::player_created};
	created.player = local_;
	deliver(created);
	return Result::ok;
}

void Node::query_round(uint64_t now) {
	Finding& f = *finding_;
	const uint32_t nonce = next_nonce_++;
	f.sent_us[nonce] = now;
	f.next_us = now + kEnumIntervalUs;
	std::erase_if(f.sent_us, [&](const auto& s) { return now - s.second > 3 * kEnumIntervalUs; });
	transport().send_query(f.at, nonce, f.application, f.query);
}

Result Node::find_hosts(const Guid& application, const std::optional<Address>& at, std::span<const uint8_t> query) {
	std::lock_guard lk(lock_);
	if (!listener_) return Result::not_started;
	Finding f;
	f.application = application;
	f.at = at;
	f.query.assign(query.begin(), query.end());
	finding_ = std::move(f);
	transport().start_finding();
	query_round(platform::clock::now_us());
	return Result::pending;
}

void Node::stop_finding() {
	std::lock_guard lk(lock_);
	finding_.reset();
	if (transport_) transport_->stop_finding();
}

Result Node::join(const Address& at, const PlayerInfo& local, std::span<const uint8_t> data, bool wait) {
	platform::host::rounds::effect("net::join");
	std::unique_lock lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ != Role::none) return Result::in_session;
	if (!wire::fits(local) || data.size() > wire::kMaxMessage) return Result::not_allowed;
	role_ = Role::joining;
	local_info_ = local;
	local_info_.local = true;
	local_info_.host = false;
	join_started_us_ = platform::clock::now_us();
	Address to = at;
	if (to.port >= 2302 && to.port < 2302 + kPorts)
		to.port = static_cast<uint16_t>(options_.port_base + (to.port - 2302));
	else if (!to.port) to.port = options_.port_base;
	auto message = wire::Writer{}
	                   .u8(uint8_t(wire::Kind::join))
	                   .identity(options_.identity)
	                   .u8(options_.allow_uncompared)
	                   .info(local_info_)
	                   .bytes(data)
	                   .b;
	if (!transport().start_join(to, std::move(message))) {
		Arrival a{Arrival::Kind::join_failed};
		a.result = Result::no_response;
		arrived(std::move(a));
	}
	if (!wait) return Result::pending;
	for (const uint32_t until = now_ms() + kLeaveMs + 2000; int32_t(now_ms() - until) < 0;) {
		{
			std::lock_guard ilk(inbox_lock_);
			const bool answered = std::any_of(inbox_.begin(), inbox_.end(), [](const Arrival& a) {
				return a.kind == Arrival::Kind::welcome || a.kind == Arrival::Kind::refused ||
				       a.kind == Arrival::Kind::join_failed;
			});
			if (answered) break;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
	}
	join_started_us_.reset();
	lk.unlock();
	take();
	lk.lock();
	struct Catch : Listener {
		Listener* inner = nullptr;
		Result result = Result::no_response;
		bool got = false;
		void event(const Event& e) override {
			if (e.kind == Event::Kind::join_result) result = e.result, got = true;
			inner->event(e);
		}
		Answer join_query(std::span<const uint8_t> d) override { return inner->join_query(d); }
		Answer find_query(std::span<const uint8_t> d) override { return inner->find_query(d); }
	} c;
	c.inner = listener_;
	listener_ = &c;
	std::deque<Queued> queued;
	queued.swap(queue_);
	for (auto& q : queued) {
		if (q.event) deliver(*q.event);
		else act(*q.arrival);
	}
	listener_ = c.inner;
	if (!c.got) {
		reset_session();
		Event e{Event::Kind::join_result};
		e.result = Result::no_response;
		deliver(e);
	}
	return c.result;
}

void Node::stop_joining() {
	std::lock_guard lk(lock_);
	if (role_ != Role::joining) {
		for (auto& q : queue_)
			if (q.event && q.event->kind == Event::Kind::join_result && q.due_us) {
				q.due_us = 0;
				q.event->result = Result::cancelled;
			}
		return;
	}
	role_ = Role::none;
	if (transport_) transport_->cancel_join();
	Queued q{0, Event{Event::Kind::join_result}, std::nullopt};
	q.event->result = Result::cancelled;
	queue_.push_back(std::move(q));
}

void Node::leave_quietly() {
	if (transport_) transport_->leave_session(kLeaveMs);
}

Result Node::leave() {
	platform::host::rounds::effect("net::leave");
	std::unique_lock lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ == Role::joining) {
		lk.unlock();
		stop_joining();
		return Result::ok;
	}
	if (role_ == Role::none) return Result::no_session;
	queue_.clear();
	{
		std::lock_guard ilk(inbox_lock_);
		inbox_.clear();
	}
	lk.unlock();
	leave_quietly();
	lk.lock();
	end_session(reason_normal, true);
	{
		std::lock_guard ilk(inbox_lock_);
		inbox_.clear();
	}
	return Result::ok;
}

void Node::end_session(uint32_t reason, bool with_events) {
	while (with_events && !members_.empty()) {
		Event destroyed{Event::Kind::player_destroyed};
		destroyed.player = members_.back().id;
		destroyed.reason = reason;
		deliver(destroyed);
		if (auto* m = find(destroyed.player)) members_.erase(members_.begin() + (m - members_.data()));
	}
	reset_session();
}

Result Node::send(Player to, std::span<const uint8_t> data, bool loopback) {
	platform::host::rounds::effect("net::send");
	std::lock_guard lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ != Role::hosting && role_ != Role::member) return Result::no_session;
	if (to != everyone && !find(to)) return Result::no_player;
	if (data.size() > wire::kMaxMessage) {
		PLATFORM_WARN("net: a message of %zu bytes is past the ceiling of %u: not sent", data.size(), wire::kMaxMessage);
		return Result::not_allowed;
	}
	const auto received = [&] {
		Event e{Event::Kind::received};
		e.player = local_;
		e.data.assign(data.begin(), data.end());
		return Queued{0, std::move(e), std::nullopt};
	};
	if (to == local_ || (to == everyone && loopback)) queue_.push_back(received());
	if (to == local_ || members_.size() < 2) return Result::ok;
	auto bytes = wire::Writer{}.u8(uint8_t(wire::Kind::send)).u32(to).bytes(data).b;
	transport().send_message(local_, std::move(bytes));
	return Result::ok;
}

std::vector<Player> Node::players() {
	std::lock_guard lk(lock_);
	std::vector<Player> ids;
	for (const auto& m : members_) ids.push_back(m.id);
	return ids;
}

std::optional<PlayerInfo> Node::player_info(Player player) {
	std::lock_guard lk(lock_);
	if (const auto* m = find(player)) return m->info;
	return std::nullopt;
}

Result Node::set_local_info(const PlayerInfo& info) {
	platform::host::rounds::effect("net::set_local_info");
	std::lock_guard lk(lock_);
	if (!listener_) return Result::not_started;
	if (!wire::fits(info)) return Result::not_allowed;
	const bool in = role_ == Role::hosting || role_ == Role::member;
	local_info_ = info;
	local_info_.local = in || role_ == Role::joining;
	local_info_.host = in && local_ == host_;
	if (auto* m = find(local_)) m->info = local_info_;
	if (in && members_.size() > 1) transport().send_info(role_ == Role::hosting, local_, local_info_);
	return Result::ok;
}

std::optional<Description> Node::description() {
	std::lock_guard lk(lock_);
	if (role_ != Role::hosting && role_ != Role::member) return std::nullopt;
	Description d = description_;
	d.players = static_cast<uint32_t>(members_.size());
	return d;
}

Result Node::set_description(const Description& description) {
	platform::host::rounds::effect("net::set_description");
	std::lock_guard lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ != Role::hosting && role_ != Role::member) return Result::no_session;
	if (local_ != host_) return Result::not_host;
	if (!wire::fits(description)) return Result::not_allowed;
	const Guid instance = description_.instance;
	description_ = description;
	description_.instance = instance;
	queue_.push_back({0, Event{Event::Kind::description_changed}, std::nullopt});
	if (members_.size() > 1) transport().send_description(description_);
	return Result::ok;
}

std::vector<Address> Node::host_addresses() {
	const uint16_t p = port();
	std::lock_guard lk(lock_);
	if (role_ != Role::hosting || !p) return {};
	std::vector<Address> out;
	for (const auto& ip : own_addresses()) out.push_back({ip, p});
	return out;
}

uint64_t Node::next_due_us() {
	std::lock_guard lk(lock_);
	uint64_t due = UINT64_MAX;
	for (const auto& q : queue_) due = std::min(due, q.due_us);
	if (finding_) due = std::min(due, finding_->next_us);
	if (!options_.gated) {
		std::lock_guard ilk(inbox_lock_);
		if (!inbox_.empty()) due = std::min(due, platform::clock::now_us());
	}
	return due;
}

void Node::take() {
	if (transport_) transport_->sync();
	std::lock_guard lk(lock_);
	std::deque<Arrival> in;
	{
		std::lock_guard ilk(inbox_lock_);
		in.swap(inbox_);
	}
	for (auto& a : in) queue_.push_back({0, std::nullopt, std::move(a)});
}

void Node::dispatch() {
	std::lock_guard lk(lock_);
	if (!options_.gated) take();
	const uint64_t now = platform::clock::now_us();
	if (finding_ && finding_->next_us <= now) query_round(now);
	// Snapshot due items so events queued re-entrantly wait for the next dispatch.
	std::vector<Queued> due;
	for (auto it = queue_.begin(); it != queue_.end();) {
		if (it->due_us <= now) {
			due.push_back(std::move(*it));
			it = queue_.erase(it);
		} else {
			++it;
		}
	}
	for (auto& q : due) {
		if (!listener_) break;
		if (q.event) deliver(*q.event);
		else act(*q.arrival);
	}
}

std::vector<std::string> Node::told() {
	std::lock_guard lk(lock_);
	return told_text_;
}

void Node::sever() {
	if (transport_) transport_->sever();
	{
		std::lock_guard lk(lock_);
		reset_session();
	}
	stop();
}

void Node::tell_player(const std::string& title, const std::string& message) {
	PLATFORM_WARN("net: %s: %s", title.c_str(), message.c_str());
	told_text_.push_back(message);
	if (options_.gated) return;
	if (const char* v = std::getenv("CIV3R_HEADLESS"); v && *v && std::string(v) != "0") return;
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, title.c_str(), message.c_str(), nullptr);
}

void Node::act(Arrival& a) {
	using K = Arrival::Kind;
	switch (a.kind) {
	case K::join_request:
	case K::find_query:
	case K::refused_peer: act_as_host(a); return;
	case K::welcome: {
		if (role_ != Role::joining) return;
		role_ = Role::member;
		local_ = a.you;
		host_ = a.host;
		description_ = a.description;
		members_.clear();
		for (auto& m : a.members) {
			Member mm{m.id, m.info, m.address};
			mm.info.local = m.id == local_;
			mm.info.host = m.id == host_;
			if (m.id == local_) mm.info = local_info_;
			members_.push_back(std::move(mm));
		}
		for (auto& m : members_) next_ = std::max(next_, m.id + 1);
		local_info_.host = false;
		PLATFORM_INFO("net: joined as player %u, of %zu players", local_, members_.size());
		const std::vector<Member> created = members_;
		for (const auto& m : created) {
			Event e{Event::Kind::player_created};
			e.player = m.id;
			deliver(e);
		}
		Event done{Event::Kind::join_result};
		done.result = Result::ok;
		done.player = local_;
		done.data = std::move(a.data);
		deliver(done);
		return;
	}
	case K::refused: {
		if (role_ != Role::joining) return;
		role_ = Role::none;
		if (a.result == Result::other_build || a.result == Result::uncompared_build) {
			const std::string why = host::net::identity_differences(options_.identity, a.identity, true);
			if (std::find(told_.begin(), told_.end(), a.identity) == told_.end()) {
				told_.push_back(a.identity);
				if (a.result == Result::uncompared_build)
					tell_player("Civ3 Remaster: builds that can't be compared",
					            "This game's host turned this player away: neither build knows the source code it was "
					            "made from, so they may be different builds.\n\n" +
					                why + kUncomparedAdvice);
				else
					tell_player("Civ3 Remaster: another build",
					            "This game's host runs another build of Civ3 Remaster, so this one can't join it.\n\n" +
					                why + "\nBoth players need the same build, made from the same source code.");
			}
		}
		Event e{Event::Kind::join_result};
		e.result = a.result;
		e.data = std::move(a.data);
		deliver(e);
		return;
	}
	case K::join_failed: {
		if (role_ != Role::joining) return;
		role_ = Role::none;
		Event e{Event::Kind::join_result};
		e.result = a.result;
		const uint64_t due = join_started_us_ ? *join_started_us_ + kJoinTimeoutUs : 0;
		if (due > platform::clock::now_us()) queue_.push_back({due, std::move(e), std::nullopt});
		else deliver(e);
		return;
	}
	case K::joined: {
		if (role_ != Role::member || find(a.member.id)) return;
		Member m{a.member.id, a.member.info, a.member.address};
		m.info.local = m.info.host = false;
		members_.push_back(std::move(m));
		next_ = std::max(next_, a.member.id + 1);
		Event e{Event::Kind::player_created};
		e.player = a.member.id;
		deliver(e);
		return;
	}
	case K::left: {
		if (!find(a.player) || a.player == local_) return;
		Event e{Event::Kind::player_destroyed};
		e.player = a.player;
		e.reason = a.reason;
		deliver(e);
		if (auto* m = find(a.player)) members_.erase(members_.begin() + (m - members_.data()));
		return;
	}
	case K::migrated: {
		if (role_ != Role::member && role_ != Role::hosting) return;
		host_ = a.player;
		for (auto& m : members_) m.info.host = m.id == host_;
		local_info_.host = local_ == host_;
		if (local_ == host_) {
			role_ = Role::hosting;
			register_lan(true);
		}
		PLATFORM_INFO("net: player %u hosts now", host_);
		Event e{Event::Kind::host_migrated};
		e.player = host_;
		deliver(e);
		return;
	}
	case K::ended: {
		if (role_ != Role::member) return;
		end_session(a.reason == reason_connection_lost ? reason_connection_lost : reason_session_terminated, true);
		Event e{Event::Kind::session_ended};
		e.reason = a.reason;
		deliver(e);
		return;
	}
	case K::received: {
		if ((role_ != Role::hosting && role_ != Role::member) || !find(a.player)) return;
		Event e{Event::Kind::received};
		e.player = a.player;
		e.data = std::move(a.data);
		deliver(e);
		return;
	}
	case K::info:
		if (auto* m = find(a.player); m && a.player != local_) {
			const bool host = m->info.host;
			m->info = a.info;
			m->info.host = host;
			m->info.local = false;
		}
		return;
	case K::description: {
		if (role_ != Role::member) return;
		description_ = a.description;
		deliver(Event{Event::Kind::description_changed});
		return;
	}
	case K::find_answer: {
		if (!finding_) return;
		const auto sent = finding_->sent_us.find(a.nonce);
		if (sent == finding_->sent_us.end()) return;
		if (finding_->application != Guid{} && a.description.application != finding_->application) return;
		Event e{Event::Kind::host_found};
		e.found.description = std::move(a.description);
		e.found.host = a.address;
		e.found.round_trip_ms = static_cast<uint32_t>((platform::clock::now_us() - sent->second) / 1000);
		e.data = std::move(a.data);
		deliver(e);
		return;
	}
	}
}

void Node::act_as_host(Arrival& a) {
	using K = Arrival::Kind;
	Transport& t = transport();
	if (a.kind == K::refused_peer) {
		if (std::find(told_.begin(), told_.end(), a.identity) != told_.end()) {
			PLATFORM_WARN("net: refused a machine with another build again");
			return;
		}
		told_.push_back(a.identity);
		const std::string why = host::net::identity_differences(options_.identity, a.identity, false);
		if (a.result == Result::uncompared_build)
			tell_player("Civ3 Remaster: builds that can't be compared",
			            "A player tried to join this game and was turned away: neither build knows the source code it "
			            "was made from, so they may be different builds.\n\n" +
			                why + kUncomparedAdvice);
		else
			tell_player("Civ3 Remaster: another build",
			            "A player with another build of Civ3 Remaster tried to join this game and was turned away.\n\n" +
			                why + "\nBoth players need the same build, made from the same source code.");
		return;
	}
	if (a.kind == K::find_query) {
		if (role_ != Role::hosting) return;
		if (a.description.application != Guid{} && a.description.application != description_.application) return;
		const Listener::Answer answer = listener_->find_query(a.data);
		if (!answer.accept) return;
		Description d = description_;
		d.players = static_cast<uint32_t>(members_.size());
		t.send_answer(a.address, a.nonce, std::move(d), answer.reply);
		return;
	}
	// Let the game's handler accept or reject the join (INDICATE_CONNECT, 0x0049b9c0).
	const uint32_t link = a.link;
	const auto refuse = [&](Result r, const std::vector<uint8_t>& reply) {
		auto bytes =
		    wire::Writer{}.u8(uint8_t(wire::Kind::refuse)).u32(uint32_t(r)).bytes(reply).identity(options_.identity).b;
		t.refuse_link(link, std::move(bytes));
	};
	if (role_ != Role::hosting) return refuse(Result::no_session, {});
	if (description_.max_players && members_.size() >= description_.max_players) return refuse(Result::session_full, {});
	const Listener::Answer answer = listener_->join_query(a.data);
	if (!answer.accept) return refuse(Result::not_allowed, answer.reply);
	const Player id = next_++;
	Member m{id, a.info, a.address};
	m.info.local = m.info.host = false;
	members_.push_back(m);
	Description d = description_;
	d.players = static_cast<uint32_t>(members_.size());
	wire::Writer w;
	w.u8(uint8_t(wire::Kind::welcome)).u32(id).u32(local_).description(d).u32(static_cast<uint32_t>(members_.size()));
	for (const auto& mm : members_) w.u32(mm.id).info(mm.info).address(mm.address);
	w.bytes(answer.reply);
	auto joined = wire::Writer{}.u8(uint8_t(wire::Kind::joined)).u32(id).info(m.info).address(m.address).b;
	t.accept_link(link, id, Arrival::Member{id, m.info, m.address}, std::move(w.b), std::move(joined));
	PLATFORM_INFO("net: player %u joined", id);
	Event e{Event::Kind::player_created};
	e.player = id;
	deliver(e);
}

bool Node::flush(uint64_t timeout_ms, std::string& error) {
	if (!transport_) return true;
	const bool ok = transport_->flush(timeout_ms);
	if (!ok) error = "what this machine sent did not reach the others within " + std::to_string(timeout_ms) + " ms";
	return ok;
}

bool Node::wait_players(uint32_t players, uint64_t timeout_ms, std::string& error) {
	if (!transport_) {
		if (players == 0) return true;
		error = "no session";
		return false;
	}
	uint32_t actual = 0;
	const bool ok = transport_->wait_players(players, timeout_ms, actual);
	if (!ok)
		error = "the session has " + std::to_string(actual) + " players, not " + std::to_string(players) +
		        ", after " + std::to_string(timeout_ms) + " ms";
	return ok;
}

} // namespace platform::net
