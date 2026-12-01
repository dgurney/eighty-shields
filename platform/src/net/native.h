// Host services and synchronous game-thread callbacks used by the Rust session.
#pragma once
#include "platform/net.h"
#include "rust/cxx.h"

namespace platform::net::bridge {

struct Description;
struct Address;
struct BuildIdentity;
struct Answer;

class Callbacks {
public:
	virtual void created(uint32_t player) const = 0;
	virtual void destroyed(uint32_t player, Reason reason) const = 0;
	virtual void received(uint32_t player, rust::Slice<const uint8_t> data) const = 0;
	virtual void changed() const = 0;
	virtual void found(Description, Address, uint32_t rtt, rust::Vec<uint8_t>) const = 0;
	virtual void joined(Result, uint32_t player, rust::Slice<const uint8_t>) const = 0;
	virtual void ended(Reason) const = 0;
	virtual void migrated(uint32_t player) const = 0;
	virtual Answer query(bool joining, rust::Slice<const uint8_t>) const = 0;
	virtual void warn_build(BuildIdentity, Result, bool other_is_host) const = 0;

protected:
	~Callbacks() = default;
};

uint64_t game_time_us();
std::array<uint8_t, 16> instance_guid();
void log_message(rust::Str message, bool warning);

} // namespace platform::net::bridge
