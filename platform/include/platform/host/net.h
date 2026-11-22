// What the platform's own parts ask of the network session
// (platform/net.h), besides the game's calls: the steps of a scripted
// session in deterministic mode (platform/src/autotest.cpp), and the build's
// identity that peers compare.
//
// In deterministic mode the game stops between the steps of its script or
// control socket, while what other machines send arrives at any time. So
// what arrives waits apart until a step begins (take), and a step ends only
// once what it sent has reached the transport of every machine it was sent
// to (flush): a session that steps each machine in turn is then the same
// however its processes and sockets were scheduled, as #88's multiplayer
// harness needs (tools/tester/crates/golden/src/mp.rs). Without deterministic
// mode what arrives reaches the queue at once, and neither call is needed.
#pragma once

#include <cstdint>
#include <string>

namespace platform::host::net {

// What a step may see: what arrived before it began.
void take();
// Waits, without the game's time passing, until what this machine sent
// (messages, joins, searches and their answers) has reached the transport of
// each machine it went to, or each has gone; an error after `timeout_ms` of
// the host's time.
bool flush(uint64_t timeout_ms, std::string& error);
// Leaves the session without the game's events, as a process that exits
// does (it does so at exit too): the others hear of a departure, not of a
// lost link. A script's quit does it before it answers.
void leave();
// Waits as flush does until the session has `players` players as this
// machine's transport knows them (other machines' departures noticed, the
// lost ones' at their timeout), or `timeout_ms` has passed.
bool wait_players(uint32_t players, uint64_t timeout_ms, std::string& error);

// The build's identity: the protocol's version, the inputs key of the source
// tree it was built from (CMakeLists.txt, "The build's identity") and the
// MD5s of the game binaries. A host refuses a machine with another, and both
// players are told what differs. A build whose key could not be taken (no
// bash or git where it was built) has the key "unknown": two such builds
// can't be told apart, so a host refuses one unless both players allow it
// ([Network] AllowUncomparedBuilds in civ3remaster.ini). CIV3R_NET_BUILD_KEY,
// a test aid, puts another inputs key in its place.
struct Identity {
	uint32_t protocol = 0;
	std::string inputs_key, exe_md5, jgl_md5;
	bool operator==(const Identity&) const = default;
	// Whether the key names a source tree, so that two builds can be compared.
	bool comparable() const;
};
Identity identity();
// What differs between this build's identity, `mine`, and `other`'s, in
// plain words, a line each, for a player; empty where they are the same.
// `other_is_host` says whose it is.
std::string identity_differences(const Identity& mine, const Identity& other, bool other_is_host);

} // namespace platform::host::net
