// sound.dll replacement, part 2: AMB sound sets (create_sound type 5).
//
// An .amb file is a list of prgm/kmap/glbl chunks followed by a standard
// MIDI file. The original DLL sequences the MIDI part on its 30 ms timer and
// every note-on starts one WAV ("instrument") with a random pitch and volume
// from the note's program. Unit animations run their AMBs "externally
// clocked": the position is the animation frame times the ms per frame the
// exe writes into the object. This is a port of the original sequencer
// (FUN_1001fcc0 and friends), including its
// quirks, except for one deliberate fix: instruments are shared by resolved
// WAV path instead of by kmap name, so colliding kmap names no longer play
// another unit's sample.

#include "platform/log.h"
#include "platform/host/sound.h"

#include "platform/log.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <unordered_map>

namespace platform::host::snd {

namespace ambfile {

// ------------------------------------------------------------ file model

struct ProgramDef {
	int num = 0, flags = 0, smax = 0, smin = 0, vmax = 0, vmin = 0;
	std::string var; // kmap name
};

struct KmapItem {
	uint32_t hi = 0, lo = 0, voices = 1;
	std::string path; // as resolved by the loader
};

struct KmapDef {
	uint32_t flags = 0, pa = 0, pb = 0;
	std::string name;
	std::vector<KmapItem> items;
	int trailer = 0;
};

// A parsed .amb file, shared by every AMB object that loads it.
struct AmbFile {
	std::vector<ProgramDef> programs; // in file order
	std::vector<KmapDef> kmaps;
	std::vector<std::string> kmap_keys; // instrument cache keys, see instrument_key
	bool has_glbl = false;
	uint8_t end_mode = 0;
	uint32_t division = 0;
	std::vector<std::vector<uint8_t>> tracks;
};

struct Reader {
	const std::vector<uint8_t>& d;
	size_t o = 0;
	bool bad = false;
	uint32_t u32() {
		if (o + 4 > d.size()) {
			bad = true;
			o = d.size();
			return 0;
		}
		const uint32_t v = d[o] | d[o + 1] << 8 | d[o + 2] << 16 | static_cast<uint32_t>(d[o + 3]) << 24;
		o += 4;
		return v;
	}
	uint32_t be32() {
		const uint32_t v = u32();
		return __builtin_bswap32(v);
	}
	uint16_t be16() {
		if (o + 2 > d.size()) {
			bad = true;
			o = d.size();
			return 0;
		}
		const uint16_t v = static_cast<uint16_t>(d[o] << 8 | d[o + 1]);
		o += 2;
		return v;
	}
	std::string cstr() {
		std::string s;
		while (o < d.size() && d[o]) s.push_back(static_cast<char>(d[o++]));
		if (o < d.size()) ++o;
		else bad = true;
		return s;
	}
	std::string bytes(size_t n) {
		n = std::min(n, d.size() - o);
		std::string s(reinterpret_cast<const char*>(&d[o]), n);
		o += n;
		if (const size_t z = s.find('\0'); z != std::string::npos) s.resize(z);
		return s;
	}
	void skip(size_t n) { o = std::min(d.size(), o + n); }
};

// Name resolution of the loader when +0x58 bit 0 is set: the .amb's
// directory (up to and including the last backslash), then the name, or
// the part of it from its last backslash (which doubles the backslash).
std::string resolve_name(const std::string& amb_path, const std::string& name, bool relative) {
	if (!relative) return name;
	std::string dir;
	if (const size_t k = amb_path.rfind('\\'); k != std::string::npos) dir = amb_path.substr(0, k + 1);
	const size_t b = name.rfind('\\');
	if (b == std::string::npos || dir.empty()) return dir + name;
	return dir + name.substr(b);
}

// FUN_10004200's chunk walk, then the SMF reader (FUN_1001e110). Chunk sizes
// matter only where the original consults them.
uint32_t parse_amb(const std::string& path, bool relative, AmbFile& out) {
	const auto host = platform::vfs::to_host(path);
	std::vector<uint8_t> d;
	{
		std::ifstream in(host ? *host : std::filesystem::path(), std::ios::binary);
		if (!host || !in) return SND_FILE;
		d.assign(std::istreambuf_iterator<char>(in), {});
	}
	Reader r{d};
	for (;;) {
		if (r.o + 4 > d.size()) return SND_FILE;
		const std::string tag(reinterpret_cast<const char*>(&d[r.o]), 4);
		r.o += 4;
		if (tag == "MThd") {
			r.o -= 4;
			break;
		}
		if (tag == "prgm") {
			const uint32_t size = r.u32();
			ProgramDef p;
			uint32_t used;
			std::string name1;
			if (size == 0x1c) {
				const uint32_t nlen = r.u32();
				p.num = static_cast<int>(r.u32());
				p.flags = static_cast<int>((r.u32() & ~8u) | 0x10);
				p.smax = static_cast<int>(r.u32());
				p.smin = static_cast<int>(r.u32());
				p.vmax = static_cast<int>(r.u32());
				p.vmin = static_cast<int>(r.u32());
				name1 = r.bytes(nlen);
				used = nlen + 0x18;
			} else {
				p.num = static_cast<int>(r.u32());
				p.flags = static_cast<int>(r.u32());
				p.smax = static_cast<int>(r.u32());
				p.smin = static_cast<int>(r.u32());
				p.vmax = static_cast<int>(r.u32());
				p.vmin = static_cast<int>(r.u32());
				r.u32(); // always 250, unused
				name1 = r.cstr();
				used = static_cast<uint32_t>(name1.size()) + 1 + 0x1c;
			}
			if (used < size) p.var = r.cstr();
			if (p.num >= 0 && p.num < 128) out.programs.push_back(p);
		} else if (tag == "kmap") {
			const uint32_t size = r.u32();
			KmapDef k;
			k.flags = r.u32();
			k.pb = r.u32();
			k.pa = r.u32();
			k.name = r.cstr();
			uint32_t used = 12 + static_cast<uint32_t>(k.name.size()) + 1;
			const uint32_t count = r.u32();
			uint32_t isz = 0;
			if (k.flags & 6) {
				isz = r.u32();
				used += 4;
			}
			for (uint32_t i = 0; i < count && used < size && !r.bad; ++i) {
				KmapItem it;
				if (k.flags & 6) {
					const size_t start = r.o;
					it.hi = r.u32();
					it.lo = r.u32();
					it.voices = r.u32();
					r.o = std::min(d.size(), start + isz);
					used += isz;
				} else {
					const uint32_t a = r.u32(), b = r.u32();
					it.hi = std::max(a, b);
					it.lo = a;
					used += 8;
				}
				const std::string w = r.cstr();
				used += static_cast<uint32_t>(w.size()) + 1;
				it.path = resolve_name(path, w, relative);
				k.items.push_back(it);
			}
			if (size - used > 3) k.trailer = static_cast<int>(r.u32());
			out.kmaps.push_back(std::move(k));
		} else if (tag == "glbl") {
			r.u32();
			const uint32_t rs = r.u32();
			const size_t start = r.o;
			const uint32_t rec_size = rs >= 4 ? r.u32() : 0;
			const uint32_t rec_count = rs >= 8 ? r.u32() : 0;
			const uint32_t mode = rs >= 12 ? r.u32() : 0;
			r.o = std::min(d.size(), start + rs);
			out.has_glbl = true;
			out.end_mode = static_cast<uint8_t>(mode);
			r.skip(static_cast<size_t>(rec_size) * rec_count); // marker records: none in the shipped files
		} else if (tag == "trak" || tag == "ctrl" || tag == "chnl") {
			// Track transforms and channel settings: supported by the
			// original loader, absent from every shipped file.
			PLATFORM_WARN("sound: %s: '%s' chunk ignored", path.c_str(), tag.c_str());
			r.skip(r.u32());
		} else {
			return SND_FILE; // any unknown tag aborts the load
		}
		if (r.bad) return SND_FILE;
	}
	// SMF: header length, format and tag of each track chunk are not checked.
	r.o += 4;
	r.be32();
	r.be16();
	const uint32_t ntracks = r.be16();
	out.division = r.be16();
	for (uint32_t i = 0; i < ntracks && !r.bad; ++i) {
		r.u32();
		const uint32_t len = r.be32();
		const size_t n = std::min<size_t>(len, d.size() - r.o);
		out.tracks.emplace_back(d.begin() + static_cast<ptrdiff_t>(r.o), d.begin() + static_cast<ptrdiff_t>(r.o + n));
		r.o += n;
	}
	return r.bad && out.tracks.empty() ? SND_BAD_WAVE : SND_OK;
}

// ----------------------------------------------------------- instruments

// A kmap turned into playable waves (the original's Instrument, 0x21c).
struct Instrument {
	std::string name;
	uint32_t flags = 0;
	uint32_t rr_lo = 0, rr_hi = 0, rr = 0;
	int trailer = 0;
	WaveSound* key[128] = {};
	std::vector<std::unique_ptr<WaveSound>> waves;

	bool busy() const {
		for (const auto& w : waves) {
			if (engine().is_active(w.get())) return true;
			for (const auto& c : w->copies)
				if (engine().is_active(c.get())) return true;
		}
		return false;
	}
};

struct Program {
	ProgramDef def;
	std::shared_ptr<Instrument> ins;
};

// What Load reads and builds before taking the engine lock.
struct AmbLoad {
	std::string path;
	std::shared_ptr<const AmbFile> file;
	std::vector<std::unique_ptr<Program>> programs;
};

} // namespace ambfile

using namespace ambfile;

namespace {

// Parsed files and instruments are only touched by guest calls on the main
// thread, before Engine::mx is taken; instruments' waves are new until an
// AMB that uses them is installed under the lock.
std::map<std::pair<std::string, bool>, std::weak_ptr<const AmbFile>> g_files;

// Shared by content (resolved paths), not by name: the fix for the
// original's name collisions.
std::map<std::string, std::shared_ptr<Instrument>> g_instruments;
// The original's lookup by name, kept for programs whose kmap is not in
// their own file (GalleyAttack.amb's "Bow" and "Arrow").
std::unordered_map<std::string, std::weak_ptr<Instrument>> g_by_name;

std::string instrument_key(const KmapDef& k) {
	std::string s = k.name + '\x01' + std::to_string(k.flags) + ',' + std::to_string(k.pa) + ',' + std::to_string(k.pb) + ',' +
	                std::to_string(k.trailer);
	for (const auto& it : k.items) {
		const auto h = platform::vfs::to_host(it.path);
		s += '\x01' + std::to_string(it.hi) + ',' + std::to_string(it.lo) + ',' + std::to_string(it.voices) + ',' +
		     (h ? h->string() : it.path);
	}
	return s;
}

// FUN_10022720 / FUN_1001b2c0: one wave per item (plus copies for extra
// voices), keys lo..hi mapped to it. Missing WAVs leave their keys silent.
std::shared_ptr<Instrument> make_instrument(const KmapDef& k) {
	auto ins = std::make_shared<Instrument>();
	ins->name = k.name;
	ins->flags = k.flags;
	ins->trailer = k.trailer;
	if (k.flags & 1) {
		ins->rr_lo = std::min(k.pa, k.pb);
		ins->rr_hi = std::max(k.pa, k.pb);
		ins->rr = ins->rr_lo;
	}
	for (const auto& it : k.items) {
		auto w = std::make_unique<WaveSound>();
		w->instrument = true;
		if (w->install(read_wave(it.path)) != SND_OK) continue;
		w->set_fade_down(static_cast<uint32_t>(k.trailer));
		for (uint32_t v = 1; v < std::min<uint32_t>(it.voices, 4); ++v) {
			auto c = std::make_unique<WaveSound>();
			c->instrument = true;
			if (c->install(read_wave(it.path)) != SND_OK) break;
			c->set_fade_down(static_cast<uint32_t>(k.trailer));
			w->copies.push_back(std::move(c));
		}
		for (uint32_t key = it.lo; key <= std::min<uint32_t>(it.hi, 127); ++key) ins->key[key] = w.get();
		ins->waves.push_back(std::move(w));
	}
	return ins;
}

// FUN_1001b010: stop every wave of an instrument (and its copies).
void stop_instrument(Instrument& ins) {
	Engine& en = engine();
	auto stop = [&](WaveSound* w) {
		if (!en.is_active(w)) return;
		en.remove_active(w);
		w->ef &= ~WaveSound::EF_ACTIVE;
		if (!w->is_static()) en.notify_stopped(w);
		else {
			w->set_volume(w->volume);
			w->rewind();
		}
	};
	for (const auto& w : ins.waves) {
		for (const auto& c : w->copies) stop(c.get());
		stop(w.get());
	}
}

uint32_t g_seed = 0; // DAT_100b4058, shared by every AMB

// FUN_10029400.
uint32_t rnd(uint32_t n) {
	g_seed = g_seed * 0x19660Du + 0x3C6EF35Fu;
	return (g_seed >> 16) * (n & 0xFFFF) >> 16;
}

} // namespace

// ================================================================ AmbSound

class AmbSound {
public:
	enum : uint32_t { AC_LOADED = 0x1, AC_ACTIVE = 0x2, AC_STOP_REQ = 0x4, AC_STOPPED = 0x8, AC_STARTED = 0x20, AC_RESET = 0x400 };
	enum : uint32_t { F_PLAYING_LIST = 0x2, F_START = 0x4, F_STOPPING = 0x8, F_FINISHING = 0x10, F_DYING = 0x40, F_LOOP = 0x200, F_HOLD = 0x400, F_ONCE = 0x800 };

	struct Track {
		const std::vector<uint8_t>* data = nullptr;
		uint32_t ofs = 0;       // +0x40
		uint32_t ended = 0;     // +0x34 bit 1
		uint8_t flags38 = 0;    // bit 3 enabled, bit 1 muted
		uint8_t running = 0;    // +0x30
		uint32_t channel = 0x10; // +0x48
		uint32_t last_tick = 0; // +0x4c
		uint32_t tick_ofs = 0;  // +0x50
		WaveSound* held[128] = {};
		int pitch_ofs = 0, vel_ofs = 0;
		const uint8_t* ptr() const { return data && ofs < data->size() ? data->data() + ofs : nullptr; }
		size_t left() const { return data && ofs < data->size() ? data->size() - ofs : 0; }
	};
	struct Channel {
		int cc7 = 127, program = 0, cc10 = 64;
	};
	std::shared_ptr<Sound> sound;
	uint32_t ac = 0;    // the track container's flags (+0xac)
	uint32_t f214 = F_LOOP;
	int seq_vol = 127;  // +0x730
	int volume = 127, pan = 0;
	uint32_t bpm = 120; // +0x718
	double mspt = 0;    // +0x728
	double pos = 0;     // +0x720
	int tick = 0;       // +0x71c
	uint32_t frame = 0; // +0x740
	int key_sig = 0;    // +0x73c
	// The constructor (FUN_1001f8a0) sets 120 bpm while the division is still
	// the container's default, 120 (FUN_1001d7b0); a file without a tempo
	// event keeps that rate.
	uint32_t division = 120;
	uint32_t field34 = 0, field38 = 1000;
	std::string path;
	std::shared_ptr<const AmbFile> file;
	std::vector<Track> tracks;
	Channel ch[17];
	std::unique_ptr<Program> prog[128];

	bool sync() const { return sound->wave_flags & 2; }
	uint32_t ms_per_frame() const { return static_cast<uint32_t>(sound->pitch); }
	bool playing() const { return ((ac & AC_STARTED) && !(ac & AC_STOPPED)) || (f214 & F_STOPPING); }

	AmbSound() { set_tempo(120); }
	void load(AmbLoad l);
	uint32_t play();
	void set_tempo(uint32_t b);
	void rewind_track(Track& t);
	uint32_t reset_track(Track& t);
	uint32_t event(Track& t, uint32_t* len);
	uint32_t note_on(const uint8_t* p, uint32_t chn, Track& t);
	uint32_t note_off(const uint8_t* p, uint32_t chn, Track& t);
	uint32_t meta(const uint8_t* p, size_t avail, Track& t);
	void advance(double dt);
	void on_finished();
	void stop_handler();
	void reset_all();
	void stop_voices();
};

namespace {

std::unordered_map<Sound*, std::unique_ptr<AmbSound>> g_ambs;
bool g_sweep = false; // an AMB died: unused instruments may be freed

// The object and its guest header go; instruments may still be sounding
// and are freed by amb_collect_instruments once idle.
void destroy(AmbSound* s) {
	Engine& en = engine();
	for (auto& c : en.midi_cmds)
		if (c.amb == s) c.amb = nullptr;
	en.seqs.erase(std::remove(en.seqs.begin(), en.seqs.end(), s), en.seqs.end());
	auto* sound = s->sound.get();
	en.released_sounds.push_back(std::move(s->sound));
	g_ambs.erase(sound);
	g_sweep = true;
}

// FUN_1001eb30: big-endian variable-length quantity.
uint32_t varlen(const uint8_t* p, size_t avail, uint32_t* n) {
	uint32_t v = 0;
	*n = 0;
	uint8_t b;
	do {
		b = *n < avail ? p[*n] : 0;
		v = v << 7 | (b & 0x7f);
		++*n;
	} while ((b & 0x80) && *n < 5);
	return v;
}

// FUN_1001edc0.
uint32_t track_skip(AmbSound::Track& t, uint32_t n) {
	const uint64_t o = uint64_t{t.ofs} + n;
	if (o > t.data->size()) return 0x22;
	if (o == t.data->size()) t.ended = 1;
	t.ofs = static_cast<uint32_t>(o);
	return 0;
}

} // namespace

// FUN_100222e0.
void AmbSound::set_tempo(uint32_t b) {
	const uint32_t old = bpm;
	bpm = b;
	mspt = 1000.0 / (static_cast<double>(division) * b * static_cast<double>(0.016666668f));
	pos = static_cast<double>(static_cast<uint32_t>(pos * (static_cast<double>(old) / b)));
}

// FUN_1001ecb0.
void AmbSound::rewind_track(Track& t) {
	t.ofs = 0;
	t.tick_ofs = 0;
	t.ended = 0;
	t.flags38 &= static_cast<uint8_t>(~4);
	t.last_tick = 0;
	t.channel = 0x10;
	t.running = 0;
}

// FUN_100209f0: clears held notes and runs the leading delta-0 events that
// are not note-ons or program changes (track names, controllers, tempo).
uint32_t AmbSound::reset_track(Track& t) {
	if (t.ended) return 0x29;
	std::fill(std::begin(t.held), std::end(t.held), nullptr);
	for (;;) {
		const uint8_t* p = t.ptr();
		if (!p) return 0;
		uint32_t n;
		const uint32_t delta = varlen(p, t.left(), &n);
		const uint8_t st = t.left() > 1 ? p[1] : 0;
		if (delta != 0 || (st & 0xf0) == 0x90 || (st & 0xf0) == 0xc0) return 0;
		track_skip(t, n);
		uint32_t len = 0;
		if (event(t, &len) == 0x29) return 0x29;
		track_skip(t, len);
	}
}

// FUN_10020c70: one event at the track position; *len gets its size.
uint32_t AmbSound::event(Track& t, uint32_t* len) {
	const uint8_t* p = t.ptr();
	if (!p) return SND_PARAM;
	size_t avail = t.left();
	uint32_t status, chn;
	if (!(p[0] & 0x80)) {
		chn = t.channel;
		status = t.running & 0xf0;
	} else if ((p[0] & 0xf0) == 0xf0) {
		status = p[0];
		chn = 0;
		*len = 1;
		++p;
		--avail;
	} else {
		t.running = p[0];
		t.channel = p[0] & 0xf;
		chn = t.channel;
		status = p[0] & 0xf0;
		*len = 1;
		++p;
		--avail;
	}
	if (avail < (status == 0xc0 || status == 0xe0 ? 1u : 2u)) return SND_UNSUPPORTED; // truncated track
	switch (status) {
	case 0x90:
		if (p[1]) {
			*len += note_on(p, chn, t);
			return 0;
		}
		[[fallthrough]];
	case 0x80:
		*len += note_off(p, chn, t);
		return 0;
	case 0xb0: {
		// FUN_100217d0: CC7 volume (re-applied to held notes), CC10 pan.
		Channel& c = ch[std::min<uint32_t>(chn, 16)];
		if (p[0] == 7) {
			c.cc7 = p[1];
			if (!(t.flags38 & 1) && t.channel == chn) {
				for (WaveSound* w : t.held) {
					if (!w) continue;
					if (!w->is_static()) w->set_volume(p[1]);
					else
						for (auto& i : w->inst) {
							if (!i.on) continue;
							const int v = (i.velocity * p[1] >> 7) * seq_vol >> 7;
							i.vol16 = v ? (v + 1) << 9 : 0;
						}
				}
			}
		} else if (p[0] == 10) {
			c.cc10 = p[1];
		}
		*len += 2;
		return 0;
	}
	case 0xc0:
		ch[std::min<uint32_t>(chn, 16)].program = p[0];
		[[fallthrough]];
	case 0xe0: // consumes one byte, like the original
		*len += 1;
		return 0;
	case 0xff: {
		const uint32_t n = meta(p, avail, t);
		*len += n;
		return p[0] == 0x2f ? 0x29 : 0;
	}
	default:
		return SND_UNSUPPORTED;
	}
}

// FUN_10021ff0: meta events. Returns the bytes after the 0xff.
uint32_t AmbSound::meta(const uint8_t* p, size_t avail, Track& t) {
	uint32_t nl;
	const uint32_t n = varlen(p + 1, avail - 1, &nl);
	const uint8_t* d = p + 1 + nl;
	const size_t dlen = avail > 1 + nl ? avail - 1 - nl : 0;
	switch (p[0]) {
	case 0x2f:
		t.ended = 1;
		if ((t.flags38 & 2)) rewind_track(t);
		break;
	case 0x51:
		if (dlen >= 3) {
			const uint32_t us = static_cast<uint32_t>(d[0]) << 16 | d[1] << 8 | d[2];
			if (us) set_tempo(static_cast<uint32_t>(static_cast<double>(60000000.0f) / us));
		}
		break;
	case 0x59:
		if (dlen >= 1) key_sig = static_cast<int8_t>(d[0]);
		break;
	default:
		break;
	}
	return n + nl + 1;
}

// FUN_100219c0: a note-on starts one sample voice (midiOut is never open).
uint32_t AmbSound::note_on(const uint8_t* p, uint32_t chn, Track& t) {
	Channel& c = ch[std::min<uint32_t>(chn, 16)];
	const int cc7 = (t.flags38 & 1) ? 0 : c.cc7;
	bool use_vel = true;
	Program* pr = prog[c.program & 0x7f].get();
	uint32_t key = p[0];
	if (!pr || t.held[key & 0x7f] || !pr->ins) return 2;
	Instrument& ins = *pr->ins;
	if (ins.flags & 1) {
		if (++ins.rr > ins.rr_hi) ins.rr = ins.rr_lo;
		key = ins.rr;
	}
	WaveSound* w = ins.key[key & 0x7f];
	if (ins.flags & 8) use_vel = false;
	if (!w || !w->loaded()) return 2;
	if (w->playing() && !w->is_static() && !w->copies.empty()) {
		for (auto& cp : w->copies) {
			if (!cp->playing()) {
				w = cp.get();
				break;
			}
		}
	}
	if (pr->def.flags & 8) t.held[p[0] & 0x7f] = w;
	w->last_key = p[0] + 1;
	int cents = 0;
	if (pr->def.flags & 1) cents = static_cast<int>(rnd(static_cast<uint32_t>(pr->def.smax - pr->def.smin)) & 0xffff) + pr->def.smin;
	if (!(pr->def.flags & 0x10)) {
		const int unity = w->pcm ? w->pcm->unity_note : 60;
		cents = t.pitch_ofs + (static_cast<int>(p[0]) - unity) * 100 + cents;
	}
	w->set_pitch(cents);
	int k = -1;
	if (w->is_static()) {
		k = 0;
		while (k < 16 && (w->mask >> k & 1)) ++k;
		if (k > 15) return 2;
	}
	if (w->pcm && w->pcm->has_loop) {
		w->set_loop(true);
		if (k >= 0) w->inst[k].loop = true;
	}
	if (w->ef & WaveSound::EF_FADING) w->ef &= ~WaveSound::EF_FADING;
	uint32_t base = static_cast<uint32_t>(cc7);
	if (use_vel) {
		const uint32_t vel = static_cast<uint32_t>(static_cast<int8_t>(p[1]) + t.vel_ofs);
		base = vel * static_cast<uint32_t>(cc7) / 127 * static_cast<uint32_t>(seq_vol) / 127;
	}
	int vol = static_cast<int>(base);
	if (pr->def.flags & 2) {
		const int r = static_cast<int>(rnd(static_cast<uint32_t>(pr->def.vmax - pr->def.vmin)) & 0xffff) + pr->def.vmin;
		vol += seq_vol * r / 127;
	}
	PLATFORM_TRACE("sound: AMB note %u prog %d -> %s cents %d vol %d", p[0], pr->def.num,
	         w->pcm ? "wav" : "?", cents, vol);
	if (k >= 0) {
		// FUN_1003a060 / FUN_1003a4e0 / FUN_10036050 on instance k.
		Instance& in = w->inst[k];
		in = Instance{};
		in.on = true;
		in.loop = (w->ef & WaveSound::EF_LOOP) || (w->pcm && w->pcm->has_loop);
		in.ratio = w->ratio;
		in.pan = std::clamp(c.cc10 - 63, -64, 63);
		in.vol16 = vol ? (vol + 1) << 9 : 0;
		in.velocity = use_vel ? static_cast<int>(static_cast<int8_t>(p[1]) + t.vel_ofs) : 0;
		in.delay_ms = w->start_delay;
		w->mask |= static_cast<uint16_t>(1u << k);
		w->ef &= ~WaveSound::EF_DONE;
	} else {
		w->set_pan(c.cc10 - 63);
		w->set_volume(vol);
	}
	if (!(w->ef & WaveSound::EF_ACTIVE)) {
		w->ef |= WaveSound::EF_ACTIVE;
		engine().add_active(w);
	}
	return 2;
}

// FUN_10021e90: only programs with flags bit 3 release their note.
uint32_t AmbSound::note_off(const uint8_t* p, uint32_t chn, Track& t) {
	Program* pr = prog[ch[std::min<uint32_t>(chn, 16)].program & 0x7f].get();
	WaveSound* w = t.held[p[0] & 0x7f];
	if (!w || !pr || !(pr->def.flags & 8)) return 2;
	t.held[p[0] & 0x7f] = nullptr;
	w->last_key = 0;
	if (!w->is_static()) {
		if (pr->ins) {
			w->set_fade_down(static_cast<uint32_t>(pr->ins->trailer));
			w->ef |= WaveSound::EF_FADING;
		} else {
			w->start_fade();
		}
	} else {
		for (auto& i : w->inst)
			if (i.on) i.on = false;
		w->mask = 0;
	}
	return 2;
}

// FUN_10022640 (slot 46): rewound, frame 0.
void AmbSound::on_finished() {
	for (auto& t : tracks) rewind_track(t);
	ac &= 0xffffff63u;
	frame = 0;
	f214 &= ~0x18u;
}

void AmbSound::reset_all() {
	for (auto& t : tracks) reset_track(t);
	ac |= AC_RESET;
	pos = 0;
	tick = 0;
}

// Programs 0..126: the original's loop runs 127 times (0x100211e1).
void AmbSound::stop_voices() {
	for (int i = 0; i < 127; ++i)
		if (prog[i] && prog[i]->ins && engine().wave_dev) stop_instrument(*prog[i]->ins);
}

// FUN_10021180 with param 0, as every command passes it: in sync mode the
// triggered samples finish on their own.
void AmbSound::stop_handler() {
	if (!sync()) stop_voices();
	ac &= ~AC_STOP_REQ;
	frame = 0;
	f214 |= F_STOPPING;
	ac &= ~AC_ACTIVE;
	ac |= AC_STOPPED;
}

// FUN_1001fcc0.
void AmbSound::advance(double dt) {
	bool rewound = false, any = false;
	double p = pos;
	if (sync()) {
		p = static_cast<double>(ms_per_frame()) * static_cast<double>(frame);
		rewound = p < pos;
	}
	if (mspt == 0.0) return;
	f214 &= ~F_START;
	if (!sync()) p = static_cast<double>(static_cast<uint32_t>(dt)) + pos;
	pos = p;
	tick = static_cast<int>(pos / mspt + 0.5);
	if (!rewound) {
		for (auto& t : tracks) {
			if ((t.flags38 & 2) && !(t.flags38 & 4)) continue;
			if (!(t.flags38 & 8)) continue;
			for (int n = 0; n < 10 && !t.ended && !(ac & AC_STOPPED); ++n) {
				any = true;
				const uint8_t* q = t.ptr();
				if (!q) continue;
				uint32_t nl;
				const uint32_t delta = varlen(q, t.left(), &nl);
				const uint32_t at = t.tick_ofs + t.last_tick + delta;
				if (pos <= static_cast<double>(static_cast<int32_t>(at)) * mspt) break;
				track_skip(t, nl);
				uint32_t len = 0;
				if (event(t, &len) == 0x29) break;
				track_skip(t, len);
				t.last_tick += delta;
			}
		}
	}
	if (!any && !(ac & (AC_STOP_REQ | AC_STOPPED)) && !(f214 & F_HOLD)) {
		if (f214 & F_LOOP) {
			on_finished();
			reset_all();
		} else if (f214 & F_ONCE) {
			if (ac & 1) engine().post(MidiCmd{2, this});
			f214 &= ~F_PLAYING_LIST;
			reset_all();
			on_finished();
		}
	} else if (ac & AC_STOPPED) {
		if (ac & 0x200) {
			if (ac & 1) engine().post(MidiCmd{2, this});
			on_finished();
			f214 &= ~F_PLAYING_LIST;
			engine().post(MidiCmd{3, this});
		} else {
			on_finished();
			f214 &= ~(F_PLAYING_LIST | F_STOPPING);
			reset_all();
		}
	}
}

// Slot 7 Play (FUN_10020fe0).
uint32_t AmbSound::play() {
	if (playing() || (ac & (AC_STOP_REQ | AC_STARTED))) return SND_ALREADY_PLAYING;
	frame = 0;
	ac &= ~AC_STOPPED;
	ac |= AC_ACTIVE;
	f214 |= F_START;
	for (auto& t : tracks) reset_track(t);
	ac |= AC_RESET;
	pos = 0;
	tick = 0;
	engine().post(MidiCmd{1, this});
	ac &= ~AC_STOPPED;
	return SND_OK;
}

namespace {

// Slot 4 Load (FUN_10004200), the file part: parsed files are cached, and
// instruments are shared between AMB objects.
uint32_t prepare_load(const std::string& path, bool relative, AmbLoad& out) {
	const std::string key = platform::vfs::absolute(path);
	std::shared_ptr<const AmbFile> f;
	if (auto it = g_files.find({key, relative}); it != g_files.end()) f = it->second.lock();
	if (!f) {
		auto nf = std::make_shared<AmbFile>();
		if (const uint32_t e = parse_amb(path, relative, *nf); e != SND_OK) {
			PLATFORM_DEBUG("sound: cannot load AMB %s (error %#x)", path.c_str(), e);
			return e;
		}
		for (const auto& k : nf->kmaps) nf->kmap_keys.push_back(instrument_key(k));
		f = nf;
		g_files[{key, relative}] = f;
	}
	std::unordered_map<std::string, std::shared_ptr<Instrument>> own;
	for (size_t i = 0; i < f->kmaps.size(); ++i) {
		const KmapDef& k = f->kmaps[i];
		auto& slot = g_instruments[f->kmap_keys[i]];
		if (!slot) slot = make_instrument(k);
		if (!own.count(k.name)) own[k.name] = slot;
		auto& byname = g_by_name[k.name];
		if (byname.expired()) byname = slot;
	}
	for (const auto& pd : f->programs) {
		auto pr = std::make_unique<Program>();
		pr->def = pd;
		if (auto it = own.find(pd.var); it != own.end()) pr->ins = it->second;
		else if (auto bn = g_by_name.find(pd.var); bn != g_by_name.end()) pr->ins = bn->second.lock();
		out.programs.push_back(std::move(pr));
	}
	out.path = path;
	out.file = std::move(f);
	return SND_OK;
}

} // namespace

// Slot 4 Load, the object part (under the lock).
void AmbSound::load(AmbLoad l) {
	if (ac & AC_LOADED) PLATFORM_WARN("sound: AMB loaded twice (%s)", l.path.c_str());
	path = std::move(l.path);
	file = std::move(l.file);
	for (auto& pr : l.programs) {
		const int num = pr->def.num;
		prog[num] = std::move(pr);
	}
	if (file->has_glbl) {
		if (file->end_mode & 1) f214 = (f214 & ~0xc00u) | F_LOOP;
		else if (file->end_mode & 2) f214 = (f214 & ~0xa00u) | F_HOLD;
		else if (file->end_mode & 4) f214 = (f214 & ~0x600u) | F_ONCE;
	}
	division = file->division;
	tracks.clear();
	tracks.resize(file->tracks.size());
	for (size_t i = 0; i < tracks.size(); ++i) {
		tracks[i].data = &file->tracks[i];
		rewind_track(tracks[i]);
	}
	ac |= AC_LOADED;
	reset_all();
	for (auto& t : tracks) t.flags38 |= 8;
}

// =================================================== engine entry points

void amb_command(AmbSound* s, int type) {
	Engine& en = engine();
	switch (type) {
	case 1: // FUN_1000a7c0 case 1
		if (!(s->ac & AmbSound::AC_STARTED)) {
			s->ac |= AmbSound::AC_STARTED;
			en.seqs.push_back(s);
		}
		break;
	case 2: // stop; the OnFinished message follows at once
		en.seqs.erase(std::remove(en.seqs.begin(), en.seqs.end(), s), en.seqs.end());
		s->stop_handler();
		s->ac &= ~AmbSound::AC_STARTED;
		if (!(s->ac & 0x100)) {
			s->f214 |= AmbSound::F_FINISHING;
			s->on_finished();
		}
		break;
	case 3: // release
	case 4: // delete (0x7ef: destroyed on the sound thread)
		en.seqs.erase(std::remove(en.seqs.begin(), en.seqs.end(), s), en.seqs.end());
		s->stop_handler();
		s->ac &= ~AmbSound::AC_STARTED;
		destroy(s);
		break;
	default:
		break;
	}
}

void amb_tick(AmbSound* s, double dt) {
	if (s->ac & AmbSound::AC_STARTED) s->advance(dt);
}

void amb_collect_instruments() {
	if (!g_sweep) return;
	g_sweep = false;
	for (auto it = g_instruments.begin(); it != g_instruments.end();) {
		if (it->second.use_count() > 1) ++it;
		else if (it->second->busy()) {
			g_sweep = true; // unused but still sounding: try again on the next call
			++it;
		} else {
			it = g_instruments.erase(it);
		}
	}
	for (auto it = g_files.begin(); it != g_files.end();) {
		if (it->second.expired()) it = g_files.erase(it);
		else ++it;
	}
}

void amb_shutdown_all() {
	Engine& en = engine();
	en.seqs.clear();
	for (auto& [g, s] : g_ambs) s->ac &= ~AmbSound::AC_STARTED;
}

namespace {
constexpr char kAmb[] = "AMB";
#define AMB_SELF SND_SELF(s, g_ambs, kAmb, SND_UNSUPPORTED)

uint32_t a_dtor(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	SND_SELF(s, g_ambs, kAmb, 0);
	destroy(s);
	return 0;
}
uint32_t a_set38(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slots 2, 21
	AMB_SELF;
	if (!args.value) return SND_PARAM;
	s->field38 = args.value;
	self.fade_time = args.value;
	return SND_OK;
}
uint32_t a_load(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 4
	// The exe writes the relative-names bit (+0x58 bit 0) before Load.
	const bool relative = self.wave_flags & 1;
	const std::string path = args.filename ? args.filename : "";
	AmbLoad l;
	const uint32_t r = prepare_load(path, relative, l);
	AMB_SELF;
	PLATFORM_DEBUG("sound: AMB load %s -> %#x", path.c_str(), r);
	if (r == SND_OK) s->load(std::move(l));
	return r;
}
uint32_t a_release(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	if (!engine().midi_dev) return SND_NOT_LOADED;
	engine().post(MidiCmd{3, s});
	return SND_OK;
}
uint32_t a_play(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	const uint32_t r = s->play();
	PLATFORM_DEBUG("sound: AMB play %s (sync %d, %u ms/frame) -> %#x", s->path.c_str(), s->sync(),
	         s->ms_per_frame(), r);
	return r;
}
uint32_t a_stop(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	if (!(s->ac & AmbSound::AC_LOADED)) return SND_NOT_PLAYING;
	if (engine().midi_dev) engine().post(MidiCmd{2, s});
	return SND_OK;
}
uint32_t a_stop_req(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 10 (FUN_100212e0)
	AMB_SELF;
	if (!(s->ac & AmbSound::AC_STOP_REQ) && s->playing()) {
		s->ac |= AmbSound::AC_STOP_REQ | AmbSound::AC_STOPPED;
		if (engine().midi_dev) engine().post(MidiCmd{2, s});
	}
	return SND_OK;
}
uint32_t a_set38_stop(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 11: slot 21, then slot 10
	a_set38(self, args);
	return a_stop_req(self, args);
}
uint32_t a_set_volume(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	const int v = std::clamp(static_cast<int>(args.value), 0, 127);
	s->volume = v;
	s->seq_vol = v;
	self.volume = static_cast<uint32_t>(v) & 0x7f;
	return 0;
}
uint32_t a_set_pan(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	s->pan = std::clamp(static_cast<int>(args.value), -64, 63);
	self.pan = static_cast<uint32_t>(s->pan);
	return 0;
}
uint32_t a_set_active(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	s->ac = (s->ac & ~AmbSound::AC_ACTIVE) | (args.value & 1) << 1;
	return 0;
}
uint32_t a_set34(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	s->field34 = args.value;
	self.delay = args.value;
	return 0;
}
uint32_t a_set_type(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	self.type = args.value;
	return 0;
}
uint32_t a_get_active(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	return (s->ac >> 1) & 1;
}
uint32_t a_is_playing(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	return s->playing() ? 1 : 0;
}
uint32_t a_is_loaded(Sound& self, [[maybe_unused]] const MethodArgs& args) { // +0x44 bit 0, which the AMB loader never sets
	AMB_SELF;
	return (self.flags & 1) ? 0xFFFFFFFF : 0;
}
uint32_t a_get_tick(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	return static_cast<uint32_t>(s->tick);
}
uint32_t a_get_type(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	return self.type;
}
uint32_t a_list_add(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	s->f214 |= AmbSound::F_PLAYING_LIST;
	return 0;
}
uint32_t a_list_remove(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	s->f214 &= ~AmbSound::F_PLAYING_LIST;
	return 0;
}
uint32_t a_set_tempo(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	if (args.value) s->set_tempo(args.value);
	return 0;
}
uint32_t a_track_count(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	return static_cast<uint32_t>(s->tracks.size());
}
uint32_t a_on_finished(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	s->on_finished();
	return 0;
}
uint32_t a_key_sig(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	return static_cast<uint32_t>(s->key_sig);
}
uint32_t a_set_ext_pos(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	if (self.wave_flags & 2) s->frame = args.value;
	return 0;
}
uint32_t a_get_ext_pos(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	AMB_SELF;
	return s->frame;
}

} // namespace

std::span<const Method> amb_methods() {
	static constexpr Method methods[] = {
	    a_dtor, unreached<kAmb, 1, 0>, a_set38, constant<SND_UNSUPPORTED>,
	    a_load, a_release, unreached<kAmb, 6, SND_NOT_PLAYING>, a_play,
	    a_stop, unreached<kAmb, 9, 0>, a_stop_req, a_set38_stop,
	    constant<SND_NOT_LOADED>, constant<0>, constant<SND_NOT_PLAYING>, constant<0>,
	    a_set_volume, a_set_pan, a_set_active, a_set34,
	    a_set_type, a_set38, a_get_active, a_is_playing,
	    a_is_loaded, constant<0>, constant<0>, constant<SND_UNSUPPORTED>,
	    constant<0>, a_get_tick, a_get_type, a_list_add,
	    a_list_remove, a_set_tempo, unreached<kAmb, 34, SND_UNSUPPORTED>, unreached<kAmb, 35, SND_UNSUPPORTED>,
	    unreached<kAmb, 36, SND_UNSUPPORTED>, unreached<kAmb, 37, SND_UNSUPPORTED>, unreached<kAmb, 38, SND_UNSUPPORTED>, unreached<kAmb, 39, SND_UNSUPPORTED>,
	    unreached<kAmb, 40, SND_UNSUPPORTED>, unreached<kAmb, 41, SND_UNSUPPORTED>, unreached<kAmb, 42, SND_UNSUPPORTED>, unreached<kAmb, 43, SND_UNSUPPORTED>,
	    unreached<kAmb, 44, SND_UNSUPPORTED>, a_track_count, a_on_finished, unreached<kAmb, 47, SND_UNSUPPORTED>,
	    unreached<kAmb, 48, SND_UNSUPPORTED>, unreached<kAmb, 49, SND_UNSUPPORTED>, unreached<kAmb, 50, SND_UNSUPPORTED>, unreached<kAmb, 51, SND_UNSUPPORTED>,
	    unreached<kAmb, 52, SND_UNSUPPORTED>, unreached<kAmb, 53, SND_UNSUPPORTED>, unreached<kAmb, 54, SND_UNSUPPORTED>, unreached<kAmb, 55, SND_UNSUPPORTED>,
	    unreached<kAmb, 56, SND_UNSUPPORTED>, unreached<kAmb, 57, SND_UNSUPPORTED>, unreached<kAmb, 58, SND_UNSUPPORTED>, unreached<kAmb, 59, SND_UNSUPPORTED>,
	    unreached<kAmb, 60, SND_UNSUPPORTED>, unreached<kAmb, 61, SND_UNSUPPORTED>, unreached<kAmb, 62, SND_UNSUPPORTED>, unreached<kAmb, 63, SND_UNSUPPORTED>,
	    unreached<kAmb, 64, SND_UNSUPPORTED>, unreached<kAmb, 65, SND_UNSUPPORTED>, unreached<kAmb, 66, SND_UNSUPPORTED>, unreached<kAmb, 67, SND_UNSUPPORTED>,
	    unreached<kAmb, 68, SND_UNSUPPORTED>, unreached<kAmb, 69, SND_UNSUPPORTED>, unreached<kAmb, 70, SND_UNSUPPORTED>, unreached<kAmb, 71, SND_UNSUPPORTED>,
	    unreached<kAmb, 72, SND_UNSUPPORTED>, unreached<kAmb, 73, SND_UNSUPPORTED>, unreached<kAmb, 74, SND_UNSUPPORTED>, a_key_sig,
	    a_set_ext_pos, a_get_ext_pos};
	static_assert(std::size(methods) == 78);
	return methods;
}

void amb_create(std::shared_ptr<Sound> sound) {
	auto sequence = std::make_unique<AmbSound>();
	sequence->sound = sound;
	g_ambs.emplace(sound.get(), std::move(sequence));
}

// delete_sound on an AMB: asynchronous while the timer runs.
bool amb_delete(Sound& sound) {
	auto it = g_ambs.find(&sound);
	if (it == g_ambs.end()) return false;
	Engine& en = engine();
	if (en.midi_dev && en.running()) en.post(MidiCmd{4, it->second.get()});
	else {
		destroy(it->second.get());
		en.collect();
	}
	return true;
}

} // namespace platform::host::snd
