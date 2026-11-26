// Checks of the typed views (civ3/include/civ3/guest/view.h) on a small guest
// memory, and of the game's layouts, whose static_asserts compile here. Run
// with `ctest --test-dir build`.

#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include "civ3/engine/arena.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int g_fail = 0;
#define CHECK(cond)                                                     \
	do {                                                                \
		if (!(cond)) {                                                  \
			++g_fail;                                                   \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                               \
	} while (0)
#define CHECK_EQ(a, b)                                                                                    \
	do {                                                                                                  \
		const uint64_t va = static_cast<uint64_t>(a), vb = static_cast<uint64_t>(b);                      \
		if (va != vb) {                                                                                   \
			++g_fail;                                                                                     \
			std::printf("FAIL %s:%d: %s == %s (%llx != %llx)\n", __FILE__, __LINE__, #a, #b,             \
			            static_cast<unsigned long long>(va), static_cast<unsigned long long>(vb));         \
		}                                                                                                 \
	} while (0)

namespace {

using namespace civ3;

// The views' unit test makes them at fixed guest addresses and reads their
// addresses back, which only the backing does (it goes with the tester).
using detail::Backing;
template <class X> uint32_t addr_of(const X& x) { return Backing::addr(x); }
template <class P> P word(uint32_t a) { return Backing::word<P>(a); }
// A function object, so that no argument-dependent lookup completes a
// Ptr's pointee (a Ptr<Field<void>>'s Field<void>, which is no field).
constexpr struct {
	template <class P> void operator()(const P& p, uint32_t a) const { p.set(word<typename P::pointer>(a)); }
} set_raw;

enum class Kind : int16_t { none = 0, some = 7, many = -2 };

struct Inner;
struct Opaque;

struct InnerLayout {
	int16_t x;          // 0
	int16_t y;          // 2
	uint32_t flags;     // 4
};
static_assert(sizeof(InnerLayout) == 8);

struct Inner : View<Inner, InnerLayout> {
	using View::View;
	CIV3_FIELDS(x, y, flags)
};

struct OuterLayout {
	uint32_t vtable;                        // 0x00
	uint8_t byte;                           // 0x04
	int8_t sbyte;                           // 0x05
	uint16_t word;                          // 0x06
	int32_t count;                          // 0x08
	Kind kind;                              // 0x0c
	uint8_t pad0[2];
	float scale;                            // 0x10
	uint32_t pad1;
	double weight;                          // 0x18
	int64_t big;                            // 0x20
	gaddr<Inner> inner_ptr;                 // 0x28
	gaddr<gaddr<Inner>> inner_ptrs;         // 0x2c, an Inner*[]
	gaddr<int32_t> values;                  // 0x30, an int32_t[]
	gaddr<Opaque> opaque;                   // 0x34
	embed<Inner> inner;                     // 0x38
	embed<Inner> inners[3];                 // 0x40
	uint16_t grid[2][3];                    // 0x58
	char name[8];                           // 0x64
	char names[2][4];                       // 0x6c
	uint32_t tail[2];                       // 0x74
};
static_assert(offsetof(OuterLayout, scale) == 0x10);
static_assert(offsetof(OuterLayout, weight) == 0x18);
static_assert(offsetof(OuterLayout, inner_ptr) == 0x28);
static_assert(offsetof(OuterLayout, inner) == 0x38);
static_assert(offsetof(OuterLayout, inners) == 0x40);
static_assert(offsetof(OuterLayout, grid) == 0x58);
static_assert(offsetof(OuterLayout, name) == 0x64);
static_assert(offsetof(OuterLayout, names) == 0x6c);
static_assert(offsetof(OuterLayout, tail) == 0x74);
static_assert(sizeof(OuterLayout) == 0x80);

struct Outer : View<Outer, OuterLayout> {
	using View::View;
	CIV3_FIELDS(vtable, byte, sbyte, word, count, kind, scale, weight, big, inner_ptr, inner_ptrs, values, opaque,
	            inner, inners, grid, name, names, tail)
};

// The proxies each layout type gives.
static_assert(std::is_same_v<decltype(std::declval<Outer>().count()), Field<int32_t>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().kind()), Field<Kind>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().inner_ptr()), Ptr<Inner>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().inner_ptrs()), Ptr<Ptr<Inner>>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().values()), Ptr<Field<int32_t>>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().opaque()), Ptr<Opaque>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().inner()), const Inner>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().inners()), Array<Inner, 3>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().grid()), Array<Array<Field<uint16_t>, 3>, 2>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().name()), Text<8>>);
static_assert(std::is_same_v<decltype(std::declval<Outer>().names()), Array<Text<4>, 2>>);
static_assert(elem_size<Array<Array<Field<uint16_t>, 3>, 2>> == 12);
static_assert(elem_size<Outer> == sizeof(OuterLayout));

// What must not compile: assigning to a view an accessor returns (it would
// rebind a temporary handle), or an array to an array, or a text to a text
// (which copy nothing); and arithmetic on floats and enums.
template <class V> concept assigns_view = requires(V v) { v.inner() = v.inner(); };
template <class V> concept assigns_array = requires(V v) { v.inners() = v.inners(); };
template <class V> concept assigns_text = requires(V v) { v.name() = v.name(); };
template <class V> concept adds_float = requires(V v) { v.scale() += 1.0f; };
template <class V> concept adds_enum = requires(V v) { ++v.kind(); };
template <class V> concept points_ptr_at_field = requires(V v) { v.values() = v.count(); };
static_assert(!assigns_view<Outer> && !assigns_array<Outer> && !assigns_text<Outer>);
static_assert(!adds_float<Outer> && !adds_enum<Outer> && !points_ptr_at_field<Outer>);

// Guest memory, with the structures at odd addresses, so that every field
// is unaligned on the host.
std::vector<uint8_t> g_mem(0x10000);
constexpr uint32_t kOuter = 0x1001, kInner = 0x2003, kArray = 0x3005, kValues = 0x4007;

void scalars() {
	Outer o = Backing::place<Outer>(g_mem.data(), kOuter);
	o.count() = -5;
	CHECK_EQ(rc::rd32(g_mem.data(), kOuter + 8), 0xFFFFFFFBu);
	CHECK(o.count() == -5);
	const int32_t n = o.count();
	CHECK(n == -5);

	o.word() = 0xFFFF;
	o.word() += 2;
	CHECK_EQ(o.word().get(), 1u);
	o.word() *= 0xFFFF;  // 1 * 0xFFFF, and then a product beyond int
	o.word() *= 0xFFFF;
	CHECK_EQ(o.word().get(), 1u);
	o.count() = INT32_MAX;
	++o.count();
	CHECK(o.count() == INT32_MIN);
	CHECK(o.count()-- == INT32_MIN);
	CHECK(o.count() == INT32_MAX);
	o.sbyte() = -128;
	o.sbyte() -= 1;
	CHECK(o.sbyte() == 127);
	o.byte() = 0xF0;
	o.byte() |= 0x0F;
	o.byte() &= 0x3C;
	o.byte() ^= 0x01;
	CHECK_EQ(o.byte().get(), 0x3Du);
	CHECK_EQ(rc::rd8(g_mem.data(), kOuter + 4), 0x3Du);
	o.big() = INT64_MIN;
	o.big() -= 1;
	CHECK(o.big() == INT64_MAX);

	o.kind() = Kind::many;
	CHECK(o.kind() == Kind::many);
	CHECK_EQ(rc::rd16(g_mem.data(), kOuter + 0xc), 0xFFFEu);

	// Assigning a proxy assigns the value; the proxy stays where it was.
	Outer p = Backing::place<Outer>(g_mem.data(), kOuter + 0x200);
	p.count() = 42;
	Field<int32_t> f = o.count();
	f = p.count();
	CHECK(o.count() == 42);
	p.count() = 43;
	CHECK(f.get() == 42 && addr_of(f) == kOuter + 8);

	// swap exchanges the values, where std::swap's temporary would be a proxy.
	o.count() = 1;
	p.count() = 2;
	swap(o.count(), p.count());
	CHECK(o.count() == 2 && p.count() == 1);
	set_raw(o.inner_ptr(), 0x10);
	set_raw(p.inner_ptr(), 0x20);
	swap(o.inner_ptr(), p.inner_ptr());
	CHECK_EQ(addr_of(o.inner_ptr().get()), 0x20u);
	CHECK_EQ(addr_of(p.inner_ptr().get()), 0x10u);
	o.inner_ptr().set(0);
}

void floats() {
	Outer o = Backing::place<Outer>(g_mem.data(), kOuter);
	o.scale() = 1.5f;
	o.weight() = -0.25;
	CHECK(o.scale() == 1.5f);
	CHECK(o.weight().get() == -0.25);
	CHECK_EQ(rc::rd32(g_mem.data(), kOuter + 0x10), 0x3FC00000u);
	// A guest NaN goes through the x87 model's representation both ways, so
	// that its bits survive whatever the host does with NaN signs.
	rc::wr64(g_mem.data(), kOuter + 0x18, 0xFFF8000000000000ull);
	const double nan = o.weight();
	CHECK(std::isnan(nan));
	CHECK_EQ(std::bit_cast<uint64_t>(nan), std::bit_cast<uint64_t>(rc::rdf64(g_mem.data(), kOuter + 0x18)));
	o.weight() = nan;
	CHECK_EQ(rc::rd64(g_mem.data(), kOuter + 0x18), 0xFFF8000000000000ull);
	rc::wr32(g_mem.data(), kOuter + 0x10, 0x7FC00001u);
	const float fnan = o.scale();
	o.scale() = fnan;
	CHECK_EQ(rc::rd32(g_mem.data(), kOuter + 0x10), 0x7FC00001u);
}

void pointers() {
	uint8_t* m = g_mem.data();
	Outer o = Backing::place<Outer>(m, kOuter);
	Inner in = Backing::place<Inner>(m, kInner);
	CHECK(!o.inner_ptr());
	o.inner_ptr() = in;
	CHECK(o.inner_ptr());
	CHECK_EQ(rc::rd32(m, kOuter + 0x28), kInner);
	o.inner_ptr()->x() = 11;
	(*o.inner_ptr()).y() = -12;
	CHECK(in.x() == 11 && in.y() == -12);
	CHECK(*o.inner_ptr() == in);

	// An Inner*[] behind a pointer, indexed like the C pointer.
	rc::wr32(m, kArray, 0);
	rc::wr32(m, kArray + 4, kInner);
	set_raw(o.inner_ptrs(), kArray);
	CHECK(!o.inner_ptrs()[0]);
	CHECK(o.inner_ptrs()[1]->y() == -12);
	o.inner_ptrs()[0] = o.inner_ptrs()[1];
	CHECK_EQ(rc::rd32(m, kArray), kInner);
	o.inner_ptrs()[1] = nullptr;
	CHECK_EQ(rc::rd32(m, kArray + 4), 0u);

	set_raw(o.values(), kValues);
	o.values()[2] = 7;
	*o.values() = -1;
	CHECK_EQ(rc::rd32(m, kValues + 8), 7u);
	CHECK_EQ(rc::rd32(m, kValues), 0xFFFFFFFFu);
	// A negative index wraps as the guest's address arithmetic does.
	set_raw(o.values(), kValues + 8);
	CHECK(o.values()[static_cast<uint32_t>(-2)] == -1);

	// An opaque pointee: only its address.
	set_raw(o.opaque(), 0x1234);
	CHECK_EQ(addr_of(o.opaque().get()), 0x1234u);
	Ptr<Inner> q = o.inner_ptr();
	q = o.opaque().get() ? Ptr<Inner>(o.inner_ptr()) : q;
	CHECK_EQ(addr_of(q), kOuter + 0x28);
}

void aggregates() {
	uint8_t* m = g_mem.data();
	Outer o = Backing::place<Outer>(m, kOuter);
	const Inner in = o.inner();
	CHECK_EQ(addr_of(in), kOuter + 0x38);
	o.inner().flags() = 0xA5A5A5A5;
	CHECK_EQ(rc::rd32(m, kOuter + 0x3c), 0xA5A5A5A5u);
	o.inners()[2].y() = 3;
	CHECK_EQ(rc::rd16(m, kOuter + 0x40 + 2 * 8 + 2), 3u);
	CHECK(o.inners()[2] == Backing::place<Inner>(m, kOuter + 0x50));
	o.grid()[1][2] = 0xBEEF;
	CHECK_EQ(rc::rd16(m, kOuter + 0x58 + 1 * 6 + 2 * 2), 0xBEEFu);
	o.tail()[1] = 9;
	CHECK_EQ(rc::rd32(m, kOuter + 0x78), 9u);
	CHECK(elem_size<Outer> == 0x80);
}

void texts() {
	uint8_t* m = g_mem.data();
	Outer o = Backing::place<Outer>(m, kOuter);
	std::memset(m + kOuter + 0x64, 'x', 8);
	CHECK(o.name().get() == "xxxxxxxx");
	o.name() = "Rome";
	CHECK(o.name().get() == "Rome");
	CHECK(std::memcmp(m + kOuter + 0x64, "Rome\0\0\0\0", 8) == 0);
	// Seven bytes and a NUL, as the original's strncpy of N - 1 and its NUL.
	m[kOuter + 0x6c] = 'z';
	o.name() = "Babylonia";
	CHECK(std::memcmp(m + kOuter + 0x64, "Babylon\0", 8) == 0);
	// A plain strncpy: eight bytes or more are the first eight, with no NUL.
	o.name().strncpy("Babylonia");
	CHECK(std::memcmp(m + kOuter + 0x64, "Babyloni", 8) == 0);
	CHECK_EQ(m[kOuter + 0x6c], 'z');
	CHECK(o.name().get() == "Babyloni");
	o.name().strncpy("Ur");
	CHECK(std::memcmp(m + kOuter + 0x64, "Ur\0\0\0\0\0\0", 8) == 0);
	o.name().strncpy("Babylonia");
	CHECK_EQ(o.name().bytes()[3].get(), 'y');
	o.names()[1] = "ab";
	o.names()[0] = o.names()[1].get();
	CHECK(o.names()[0].get() == "ab" && o.names()[1].get() == "ab");
	// To the source's NUL, as strncpy.
	o.name() = std::string_view("a\0bc", 4);
	CHECK(std::memcmp(m + kOuter + 0x64, "a\0\0\0\0\0\0\0", 8) == 0);
	o.name().strncpy("Babylonia");
	// From itself: the overlap is handled.
	o.name() = o.name().get().substr(2);
	CHECK(o.name().get() == "byloni");
}

void views() {
	uint8_t* m = g_mem.data();
	Outer a = Backing::place<Outer>(m, kOuter), b = Backing::place<Outer>(m, kOuter), z = Backing::place<Outer>(m, 0);
	CHECK(a == b);
	CHECK(!(a == z));
	CHECK(a && !z);
	b = z;  // a view is a handle: assigning one rebinds it
	CHECK(b == z);
	rc::Cpu c;
	c.mem = m;
	CHECK(Outer(c, word<gaddr<Outer>>(kOuter)) == a);
}

// The game's views, on guest memory of their own.
void game_views() {
	std::vector<uint8_t> big(0x48000);
	uint8_t* m = big.data();
	constexpr uint32_t kScenario = 0x100, kBuildings = 0x30000, kSave = 0x38001;
	Scenario s = Backing::place<Scenario>(m, kScenario);
	CHECK_EQ(addr_of(s.map()), kScenario + 0x3e64);
	s.map().width() = 160;
	s.map().wrap_flags() = 5;
	CHECK_EQ(rc::rd32(m, kScenario + 0x3e64 + 0x168), 160u);
	CHECK(s.map().wrap_flags() & Map::wraps_x);
	CHECK(!(s.map().wrap_flags() & Map::wraps_y));
	s.map().tile_count() = 0x8000;
	CHECK(s.map().tile_count() > 0x7fff);  // unsigned, as the original compares it

	s.building_count() = 3;
	set_raw(s.buildings(), kBuildings);
	CHECK_EQ(addr_of(s.buildings()[2]), kBuildings + 2 * 0x110);
	std::memcpy(m + kBuildings + 0x110 + 0x44, "Barracks", 9);
	CHECK(Backing::place<Text<32>>(m, addr_of(s.buildings()[1]) + 0x44).get() == "Barracks");
	CHECK_EQ(biq::Building::tag, fourcc("BLDG"));
	CHECK_EQ(fourcc("BLDG"), 0x47444c42u);

	s.version().major() = 12;
	s.version().title() = "Conquests";
	CHECK_EQ(rc::rd32(m, kScenario + 0x8cc + 0xc), 12u);
	CHECK(std::memcmp(m + kScenario + 0x8cc + 0x294, "Conquests", 10) == 0);
	CHECK_EQ(addr_of(s.io().fourcc()), kScenario + 8);
	s.io().fourcc() = fourcc("BIC ");
	CHECK_EQ(rc::rd32(m, kScenario + 8), 0x20434942u);

	// A BIQ file's header holds the VER# record from its length on.
	BiqHeader h = Backing::place<BiqHeader>(m, 0x20000);
	h.length() = 0x2d0;
	CHECK_EQ(h.version().unread().get(), 0x2d0u);
	CHECK_EQ(addr_of(h.version().title()), 0x20000u + 0x2a0);

	// A saved game's header, at an odd address: its fields are unaligned in
	// the file too.
	SaveHeader sh = Backing::place<SaveHeader>(m, kSave);
	std::memcpy(m + kSave, "CIV3\0\x1a\x18\0\0\0\x0a\0\0\0", 14);
	CHECK(sh.magic().get() == "CIV3");
	CHECK(sh.end_of_text() == SaveHeader::end_of_text_mark);
	CHECK(sh.major() == SaveHeader::current_major && sh.minor() == SaveHeader::current_minor);
	CHECK_EQ(addr_of(sh.guid()[15]), kSave + 0x1d);

	Game g = Backing::place<Game>(m, 0x10000);
	g.random().state() = 0x881934d4;
	CHECK_EQ(rc::rd32(m, 0x10000 + 0x5c), 0x881934d4u);
	CHECK_EQ(addr_of(g.date().io().fourcc()), 0x10000u + 0x370 + 8);
	CHECK(addr_of(g.flags()) == 0x10000 + 0x24);

	// A tile: its base's fields, its DataIO and its own, and the vtable's
	// slots by byte offset.
	Tile t = Backing::place<Tile>(m, 0x20100);
	t.landmass() = 9;
	t.version() = Tile::current_version;
	t.flags()[Tile::terrain] = Tile::ocean << 12;
	t.connected_city()[31] = -1;
	t.seen_overlays()[1] = Tile::road | Tile::irrigation;
	CHECK_EQ(rc::rd16(m, 0x20100 + 0x1e), 9u);
	CHECK_EQ(rc::rd8(m, 0x20100 + 0x20), 6u);
	CHECK_EQ(rc::rd32(m, 0x20100 + 0x2c), 0xd000u);
	CHECK_EQ(rc::rd16(m, 0x20100 + 0x6e + 62), 0xffffu);
	CHECK_EQ(rc::rd8(m, 0x20100 + 0xaf), 9u);
	CHECK_EQ(addr_of(t.io().fourcc()), 0x20100u + 0x3c + 8);
	CHECK_EQ(addr_of(t.effect()), 0x20100u + 0xd8);
	CHECK_EQ(Tile::get_landmass_slot, 0xb8u);
	CHECK_EQ(Tile::has_camp_slot, 0x1cu);
	CHECK_EQ(Tile::reset_slot, 0x12cu);
	CHECK_EQ(Tile::slot_count, 77u);

	// A player: the fields the path search reads, the arrays of structures
	// and of lists, the records after the block, and the vtable's slots.
	constexpr uint32_t kPlayers = 0x40001;
	const Array<Player, Player::count> players = Backing::place<Array<Player, Player::count>>(m, kPlayers);
	const Player p = players[0];
	p.id() = 7;
	p.at_war()[4] = 1;
	CHECK_EQ(rc::rd32(m, kPlayers + 0x1c), 7u);
	CHECK_EQ(rc::rd8(m, kPlayers + 0xd34), 1u);
	CHECK(p.is_at_war_with(4) && !p.is_at_war_with(5));
	p.relations()[1][18] = -2;
	CHECK_EQ(rc::rd32(m, kPlayers + 0x1b0 + 0x4c + 0x48), 0xfffffffeu);
	p.lists()[31].count() = 3;
	CHECK_EQ(rc::rd32(m, kPlayers + 0x161c + 0x1f0 + 4), 3u);
	CHECK_EQ(addr_of(p.lists_1ed0()[0].head()), kPlayers + 0x1ed8);
	CHECK_EQ(addr_of(p.espionage()[1].kind()), kPlayers + 0x1884 + 0x28);
	CHECK_EQ(addr_of(p.culture().io().fourcc()), kPlayers + 0x181c + 8);
	CHECK_EQ(addr_of(p.research_goals().items()[255]), kPlayers + 0x18d0 + 0x3fc);
	CHECK_EQ(addr_of(p.hash().mask()), kPlayers + 0x20e0);
	p.password() = "abc";
	CHECK(p.password().get() == "abc");
	CHECK_EQ(addr_of(p.tech_acquired_second_source()), kPlayers + 0xcd);
	players[1].id() = 1;
	CHECK_EQ(addr_of(players[1]), kPlayers + 0x20e4);
	CHECK_EQ(rc::rd32(m, kPlayers + 0x20e4 + 0x1c), 1u);
	CHECK_EQ(Player::run_unit_orders, 0x60u);
	CHECK_EQ(Player::compare_races_slot, 0xa8u);
	CHECK_EQ(Player::slot_count, 43u);
	CHECK_EQ(Player::base_slot_count, 41u);

	// A unit: its fields, its escorters' vector, its animation at the end,
	// and the list that finds it by id through the item at 0x1c.
	constexpr uint32_t kUnit = 0x24001, kUnits = 0x25001, kEntries = 0x26001;
	Unit u = Backing::place<Unit>(m, kUnit);
	// The battle's units are pointers to such units.
	constexpr uint32_t kFighter = 0x47800;
	Fighter f = Backing::place<Fighter>(m, kFighter);
	set_raw(f.defender(), kUnit);
	f.defence_direction() = 5;
	f.defender_y() = -3;
	CHECK_EQ(rc::rd32(m, kFighter + 0x4), kUnit);
	CHECK_EQ(rc::rd32(m, kFighter + 0x10), 5u);
	CHECK_EQ(rc::rd32(m, kFighter + 0x20), 0xfffffffdu);
	CHECK_EQ(addr_of(*f.defender()), kUnit);
	u.id() = 3;
	u.goto_x() = -1;
	u.captive_type() = -1;
	u.captive_race() = -1;
	u.path()[0xff] = -8;
	u.name().set("Ike");
	set_raw(u.escorters().first(), addr_of(u.escorters()));
	u.record_version() = Unit::current_record_version;
	CHECK_EQ(rc::rd32(m, kUnit + 0x20), 3u);
	CHECK_EQ(rc::rd32(m, kUnit + 0xb0), 0xffffffffu);
	CHECK_EQ(rc::rd16(m, kUnit + 0x1ea), 0xffffu);
	CHECK_EQ(rc::rd8(m, kUnit + 0x1ec), 0xffu);
	CHECK_EQ(rc::rd8(m, kUnit + 0x1bf), 0xf8u);
	CHECK_EQ(rc::rd8(m, kUnit + 0x76), static_cast<uint32_t>('e'));
	CHECK_EQ(rc::rd32(m, kUnit + 0x220), kUnit + 0x1f8);
	CHECK_EQ(rc::rd32(m, kUnit + 0x1f0), 2u);
	CHECK_EQ(addr_of(u.escorters().io().fourcc()), kUnit + 0x1f8 + 8);
	CHECK_EQ(addr_of(u.animation().vtable()), kUnit + 0x27c);
	u.animation().direction() = 6;
	u.animation().queued_kind() = Animation::idle;
	set_raw(u.animation().info(), 0x30000);
	u.animation().holds_art() = 1;
	CHECK_EQ(rc::rd32(m, kUnit + 0x284), 6u);
	CHECK_EQ(rc::rd32(m, kUnit + 0x288), 1u);
	CHECK_EQ(rc::rd32(m, kUnit + 0x360), 0x30000u);
	CHECK_EQ(rc::rd8(m, kUnit + 0x38d), 1u);
	CHECK_EQ(Unit::take_turn_slot, 0x54u);
	CHECK_EQ(Unit::standing_orders_slot, 0x58u);
	CHECK_EQ(Unit::slot_count, 28u);
	IdList units = Backing::place<IdList>(m, kUnits);
	set_raw(units.slots(), kEntries);
	units.last() = 4;
	rc::wr32(m, kEntries + 3 * 8 + 4, kUnit + IdList::item_base);
	CHECK(find_unit(units, 3) == u);
	CHECK(!find_unit(units, 2));
	CHECK(!find_unit(units, 5));
	CHECK(!find_unit(units, -1));
	CHECK_EQ(addr_of(units.slots()[3].next_free()), kEntries + 3 * 8);

	// A city: its fields, its parts by their DataIOs, its citizens' list and
	// the queue, and the lookup by id through a list's slots.
	constexpr uint32_t kCity = 0x3a001, kSlots = 0x3c000;
	City city = Backing::place<City>(m, kCity);
	city.owner() = 31;
	city.y() = -2;
	city.order().type() = City::unit;
	city.queue()[8].id() = 7;
	city.population().size() = 12;
	city.improvements().bits()[10] = 0x80;
	set_raw(city.timers(), 0x3d000);
	city.extra_shields() = 3;
	city.name().set("Persepolis");
	CHECK_EQ(rc::rd8(m, kCity + 0x28), 31u);
	CHECK_EQ(rc::rd16(m, kCity + 0x26), 0xfffeu);
	CHECK_EQ(rc::rd32(m, kCity + 0x50), 2u);
	CHECK_EQ(rc::rd32(m, kCity + 0x1fc + 8 * 8), 7u);
	CHECK_EQ(rc::rd32(m, kCity + 0x138), 12u);
	CHECK_EQ(rc::rd8(m, kCity + 0x274 + 0x1c + 10), 0x80u);
	CHECK_EQ(rc::rd32(m, kCity + 0x37c), 0x3d000u);
	CHECK_EQ(rc::rd32(m, kCity + 0x3b8), 3u);
	CHECK_EQ(rc::rd8(m, kCity + 0x1e0), static_cast<uint8_t>('P'));
	CHECK_EQ(addr_of(city.buildings().io().fourcc()), kCity + 0xa8 + 8);
	CHECK_EQ(addr_of(city.ctpg().year()), kCity + 0x388 + 0x24);
	CHECK_EQ(addr_of(city.founded().io()), kCity + 0x2fc);
	CHECK_EQ(addr_of(city.animation().vtable()), kCity + 0x3bc);
	set_raw(city.citizens().slots(), kSlots);
	city.citizens().last() = 1;
	set_raw(city.citizens().slots()[1].item(), kCity + IdList::item_base);
	CHECK_EQ(addr_of(city.citizens().object(1)), kCity);
	CHECK_EQ(addr_of(city.citizens().object(0)), 0u);
	CHECK_EQ(addr_of(city.citizens().object(2)), 0u);
	CHECK_EQ(addr_of(city.citizens().object(-1)), 0u);
	CHECK_EQ(rc::rd32(m, kSlots + 8 + 4), kCity + 0x1c);
	IdList cities = Backing::place<IdList>(m, 0x3e800);
	set_raw(cities.slots(), kSlots);
	cities.last() = 1;
	CHECK(find_city(cities, 1) == city);
	CHECK(!find_city(cities, 0));
	CHECK(!find_city(cities, 2));
	CHECK(!find_city(cities, -1));
	cities.slots().set(0);
	CHECK(!find_city(cities, 1));
	Citizen citizen = Backing::place<Citizen>(m, 0x3e000);
	citizen.index() = 4;
	CHECK_EQ(rc::rd32(m, 0x3e000 + 0x138), 4u);
	CHECK_EQ(City::read, 0x0cu);
	CHECK_EQ(City::is_metropolis_slot, 0x60u);
	CHECK_EQ(City::slot_count, 28u);
	// The rules' records of group 2: fields through the scenario's arrays,
	// arrays in place, a government's relations and a civilization's lists
	// through their pointers, and the vtables' slots.
	constexpr uint32_t kGovernment = 0x31000, kCivilization = 0x32000, kNames = 0x33000, kTech = 0x33800,
		kCitizen = 0x33900;
	const biq::Building b = s.buildings()[1];
	b.required_resources()[1] = -1;
	b.flags() |= biq::Building::center_of_empire;
	b.format() = biq::Building::current_format;
	CHECK_EQ(rc::rd32(m, kBuildings + 0x110 + 0xe8), 0xffffffffu);
	CHECK_EQ(rc::rd32(m, kBuildings + 0x110 + 0xec), 1u);
	CHECK_EQ(addr_of(b.unit_frequency()), kBuildings + 0x110 + 0x10c);
	set_raw(s.techs(), kTech);
	s.techs()[0].prerequisites()[3] = 7;
	s.techs()[0].format() = biq::Tech::current_format;
	CHECK_EQ(rc::rd32(m, kTech + 0x64), 7u);
	CHECK_EQ(rc::rd32(m, kTech + 0x70), 1u);
	set_raw(s.citizens(), kCitizen);
	s.citizens()[0].plural() = "Laborers";
	s.citizens()[0].construction() = 2;
	CHECK(std::memcmp(m + kCitizen + 0x48, "Laborers", 9) == 0);
	CHECK_EQ(rc::rd32(m, kCitizen + 0x7c), 2u);
	set_raw(s.governments(), kGovernment);
	const biq::Government gv = s.governments()[0];
	gv.ruler_titles()[3][1] = "Queen";
	set_raw(gv.relations(), kNames);
	gv.relations()[2].resistance_modifier() = -5;
	gv.war_weariness() = 2;
	s.default_government() = 1;
	s.transition_government() = 0;
	CHECK(std::memcmp(m + kGovernment + 0x8c + 3 * 0x40 + 0x20, "Queen", 6) == 0);
	CHECK_EQ(rc::rd32(m, kNames + 2 * 0xc + 8), 0xfffffffbu);
	CHECK_EQ(rc::rd32(m, kGovernment + 0x1e4), 2u);
	CHECK_EQ(rc::rd32(m, kScenario + 0x868), 1u);
	CHECK_EQ(rc::rd32(m, kScenario + 0x8c8), 0u);
	CHECK_EQ(biq::Government::deleting_destructor, 0u);
	set_raw(s.civilizations(), kCivilization);
	const biq::Civilization cv = s.civilizations()[0];
	cv.reverse_animations()[3] = "Art\\Flics\\Xe_D02.flc";
	set_raw(cv.city_names(), kNames + 0x100);
	cv.city_names()[1].text() = "Pasargadae";
	set_raw(cv.scientific_leaders(), kNames + 0x200);
	cv.scientific_leaders()[2].text() = "AL-Farghani";
	cv.free_techs()[1] = 1;
	cv.format() = biq::Civilization::current_format;
	CHECK(std::memcmp(m + kCivilization + 0x4fc + 3 * 0x104, "Art\\Flics\\Xe_D02.flc", 21) == 0);
	CHECK(std::memcmp(m + kNames + 0x100 + 24, "Pasargadae", 11) == 0);
	CHECK(std::memcmp(m + kNames + 0x200 + 64, "AL-Farghani", 12) == 0);
	CHECK_EQ(rc::rd32(m, kCivilization + 0x93c), 1u);
	CHECK_EQ(rc::rd32(m, kCivilization + 0x964), 3u);
	CHECK_EQ(addr_of(s.civilizations()[1]), kCivilization + 0x974);
	CHECK_EQ(biq::Civilization::get_free_tech_slot, 0x1cu);
	CHECK_EQ(biq::Civilization::effective_aggression_slot, 0x20u);
	// The rules' records, as the scenario's arrays hold them, with values of
	// conquests.biq: the second unit type, the hills and the first resource.
	set_raw(s.unit_types(), 0x28000);
	const biq::UnitType worker = s.unit_types()[1];
	CHECK_EQ(addr_of(worker), 0x28000u + 0x138);
	worker.name() = "Worker";
	worker.shield_cost() = 10;
	worker.movement() = 1;
	worker.ai_strategies() = 1u << biq::UnitType::terraform;
	worker.actions()[biq::UnitType::worker_actions] = 0x1fffd;
	worker.worker_strength() = 1.0f;
	worker.stealth_targets().count() = 2;
	set_raw(worker.stealth_targets().items().last(), 0x29000);
	worker.air_defence() = 3;
	CHECK(std::memcmp(m + 0x28138 + 8, "Worker", 7) == 0);
	CHECK_EQ(rc::rd32(m, 0x28138 + 0x54), 10u);
	CHECK_EQ(rc::rd32(m, 0x28138 + 0x70), 1u);
	CHECK_EQ(rc::rd32(m, 0x28138 + 0x8c), 0x1000u);
	CHECK_EQ(rc::rd32(m, 0x28138 + 0xb0), 0x1fffdu);
	CHECK_EQ(rc::rd32(m, 0x28138 + 0x12c), 0x3f800000u);
	CHECK_EQ(rc::rd32(m, 0x28138 + 0xfc), 2u);
	CHECK_EQ(rc::rd32(m, 0x28138 + 0x108), 0x29000u);
	CHECK_EQ(rc::rd32(m, 0x28138 + 0x134), 3u);
	CHECK_EQ(addr_of(worker.ignore_movement_cost()[13]), 0x28138u + 0xcd);
	CHECK_EQ(biq::UnitType::tag, fourcc("PRTO"));

	set_raw(s.terrains(), 0x2a000);
	const biq::Terrain hills = s.terrains()[biq::Terrain::hills];
	CHECK_EQ(addr_of(hills), 0x2a000u + 5 * 0xf0);
	hills.defence_bonus() = 50;
	hills.movement_cost() = 2;
	hills.landmark_movement_cost() = 2;
	hills.resource_count() = 26;
	set_raw(hills.resource_bits(), 0x2b000);
	hills.resource_bits()[3] = 0x02;
	hills.flags() = biq::Terrain::impassable_by_wheeled_flag;
	hills.disease_strength() = biq::Terrain::default_disease_strength;
	CHECK_EQ(rc::rd32(m, 0x2a4b0 + 0x58), 50u);
	CHECK_EQ(rc::rd32(m, 0x2a4b0 + 0x5c), 2u);
	CHECK_EQ(rc::rd32(m, 0x2a4b0 + 0xa0), 2u);
	CHECK_EQ(rc::rd32(m, 0x2a4b0 + 0x60), 26u);
	CHECK_EQ(rc::rd8(m, 0x2b003), 2u);
	CHECK_EQ(rc::rd32(m, 0x2a4b0 + 0xe8), 2u);
	CHECK_EQ(rc::rd32(m, 0x2a4b0 + 0xec), 50u);

	set_raw(s.resources(), 0x2c000);
	const biq::Resource horses = s.resources()[0];
	horses.name() = "Horses";
	horses.type() = biq::Resource::strategic;
	horses.required_tech() = 4;
	horses.commerce() = 1;
	CHECK(std::memcmp(m + 0x2c000 + 4, "Horses", 7) == 0);
	CHECK_EQ(rc::rd32(m, 0x2c000 + 0x3c), 2u);
	CHECK_EQ(rc::rd32(m, 0x2c000 + 0x4c), 4u);
	CHECK_EQ(rc::rd32(m, 0x2c000 + 0x58), 1u);
	CHECK_EQ(addr_of(s.resources()[25]), 0x2c000u + 25 * 0x5c);
	s.base_unit_type_count() = 124;
	CHECK_EQ(rc::rd32(m, kScenario + 0x874), 124u);
	// The scenario's GAME and RULE objects, and records of the other
	// sections behind its pointers.
	CHECK_EQ(addr_of(s.game_setup()), kScenario + 0xbc8);
	CHECK_EQ(addr_of(s.rules()), kScenario + 0x3cdc);
	s.game_setup().plague_name() = "Black Death";
	s.game_setup().alliance_wars()[1][2] = 1;
	s.game_setup().mp_unit_time() = 1;
	CHECK(std::memcmp(m + kScenario + 0xbc8 + 0x1a73, "Black Death", 12) == 0);
	CHECK_EQ(rc::rd32(m, kScenario + 0xbc8 + 0x1a04 + 4 * 7), 1u);
	CHECK_EQ(rc::rd32(m, kScenario + 0xbc8 + 0x30fc), 1u);
	s.rules().culture_level_count() = 6;
	set_raw(s.rules().culture_level_names(), 0x31000);
	s.rules().culture_level_names()[5].text() = "Glorious";
	s.rules().city_level_max_size()[2] = 1000;
	s.rules().city_level_names()[2] = "Metropolis";
	CHECK(std::memcmp(m + 0x31000 + 5 * 64, "Glorious", 9) == 0);
	CHECK_EQ(rc::rd32(m, kScenario + 0x3cdc + 0x108), 1000u);
	CHECK(std::memcmp(m + kScenario + 0x3cdc + 0x48, "Metropolis", 11) == 0);
	CHECK_EQ(addr_of(s.rules().upgrade_cost()), kScenario + 0x3cdc + 0x134);
	s.first_human_player() = -1;
	CHECK_EQ(rc::rd32(m, kScenario + 0x86c), 0xffffffffu);

	set_raw(s.leaders(), 0x32000);
	set_raw(s.leaders()[1].start_units(), 0x33000);
	s.leaders()[1].start_units()[2].unit_type() = 7;
	CHECK_EQ(rc::rd32(m, 0x32000 + 0x6c + 0x34), 0x33000u);
	CHECK_EQ(rc::rd32(m, 0x33000 + 2 * 8 + 4), 7u);
	set_raw(s.difficulties(), 0x34000);
	s.difficulties()[7].quelled_citizens() = 1;
	CHECK_EQ(rc::rd32(m, 0x34000 + 7 * 0x7c + 0x78), 1u);
	set_raw(s.eras(), 0x35000);
	s.eras()[3].researcher_names()[4] = "Contractors";
	CHECK(std::memcmp(m + 0x35000 + 3 * 0x10c + 0x64 + 4 * 32, "Contractors", 12) == 0);
	CHECK_EQ(addr_of(s.experience()[1]) - addr_of(s.experience()[0]), 0x2cu);
	CHECK_EQ(addr_of(s.espionage()[1]) - addr_of(s.espionage()[0]), 0xecu);
	CHECK_EQ(addr_of(s.cultures()[1]) - addr_of(s.cultures()[0]), 0x5cu);
	CHECK_EQ(addr_of(s.worker_jobs()[1]) - addr_of(s.worker_jobs()[0]), 0x74u);
	CHECK_EQ(addr_of(s.world_sizes()[1]) - addr_of(s.world_sizes()[0]), 0x54u);
	set_raw(s.units(), 0x36000);
	s.units()[1].custom_name() = "Ieyasu";
	s.units()[1].use_civ_king() = 1;
	CHECK(std::memcmp(m + 0x36000 + 0x7c + 0x3c, "Ieyasu", 7) == 0);
	CHECK_EQ(rc::rd32(m, 0x36000 + 0x7c + 0x78), 1u);
	set_raw(s.cities(), 0x37000);
	s.cities()[1].name() = "Chunking";
	s.cities()[1].border_level() = 3;
	CHECK(std::memcmp(m + 0x37000 + 0x48 + 2, "Chunking", 9) == 0);
	CHECK_EQ(rc::rd32(m, 0x37000 + 0x48 + 0x40), 3u);
	CHECK_EQ(addr_of(s.colonies()[2].improvement()) - addr_of(s.colonies().get()), 2u * 0x14 + 0x10);
	CHECK_EQ(addr_of(s.start_locations()[3].y()) - addr_of(s.start_locations().get()), 3u * 0x10 + 0xc);
	CHECK_EQ(biq::Leader::tag, fourcc("LEAD"));
	CHECK_EQ(biq::GameSetup::tag, fourcc("GAME"));

	rc::Cpu c;
	c.mem = m;
	CHECK_EQ(addr_of(the_city_list(c)), globals::city_list);
	CHECK_EQ(addr_of(the_map(c)), globals::map);
	CHECK_EQ(addr_of(the_fighter(c)), globals::fighter);
	CHECK_EQ(addr_of(the_scenario(c)), globals::scenario);
	CHECK_EQ(addr_of(the_game(c)), globals::game);
	CHECK_EQ(addr_of(save_major(c)), globals::save_major);
	CHECK_EQ(addr_of(the_unit_list(c)), globals::unit_list);
	CHECK_EQ(addr_of(the_players(c)[0]), globals::players);
	CHECK_EQ(addr_of(player(c, 31)), globals::players + 31 * 0x20e4);
}

} // namespace

int main() {
	scalars();
	floats();
	pointers();
	aggregates();
	texts();
	views();
	game_views();
	if (g_fail) {
		std::printf("%d check(s) failed\n", g_fail);
		return 1;
	}
	std::printf("view_test: all checks passed\n");
	return 0;
}
