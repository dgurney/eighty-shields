// The scenario's resize functions of the other sections (docs/re/bic.md,
// "The other sections"): each frees its section's array and allocates
// `count` records again, constructing them, and stores the count as given,
// even when it is not positive or the allocation fails. The code is the same
// in both releases but for scheduling and the CULT records' ratio, which
// GOG's compiler folds to 100 where Steam's calls _ftol.
//
// Their records are constructed inline (TFRM's by its constructor), under an
// exception registration in ERAS's and TFRM's. Each calls at the original's
// depth with the registers the original holds there, which the callees save.
// Those of LEAD and the map's sections, whose records have destructors, make
// their arrays with the C runtime's array iterators (records.h).

#include "records.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(biq_era_clear_researchers);
CIV3_HAND_WRITTEN(biq_worker_job_construct);

namespace {

using civ3::Holding;
using civ3::Scenario;
using rc::Cpu;
namespace biq = civ3::biq;

// The old array's delete at `depth`. Returns eax as the original leaves it:
// the delete's result, or 0 without an array.
uint32_t free_array(Cpu& c, uint32_t depth, uint32_t array) {
	if (!array) return 0;
	civ3::direct<civ3::crt::operator_delete>(c, depth, array);
	return c.eax;
}

} // namespace

// CULT: each record nameless, a ratio of 1 to 1, 100 percent. Returns the
// array, or 0, or the old one's delete's result if it allocates none.
CIV3_THISCALL(scenario_resize_cultures, 1) {
	constexpr uint32_t depth = 0x14;
	const Scenario s(c, c.ecx);
	const uint32_t n = A(0);
	const Holding esi(c, &Cpu::esi, s.addr), ebx(c, &Cpu::ebx, 0);
	uint32_t result = free_array(c, depth, s.cultures().get());
	s.cultures() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const Holding ebp(c, &Cpu::ebp, n);
		const uint32_t array = civ3::direct<civ3::crt::operator_new>(c, depth, n * civ3::elem_size<biq::Culture>).addr;
		result = array;
		if (array) {
			const Holding ebp_1(c, &Cpu::ebp, 1);
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Culture r(c, array + i * civ3::elem_size<biq::Culture>);
				const Holding esi_r(c, &Cpu::esi, r.addr + 0x43), edi(c, &Cpu::edi, n - i);
				r.unread() = 0;
				civ3::direct<civ3::crt::strncpy>(c, depth + 4, r.name().addr, civ3::globals::ansi_empty, 0x3f);
				r.name().bytes()[0x3f] = 0;
				r.propaganda_chance() = 0;
				r.ratio_numerator() = 1;
				r.ratio_denominator() = 1;
#ifdef CIV3_RELEASE_GOG
				r.ratio_percent() = 100;
#else
				// fild, fmul by 100.0f and fadd 0.5f, which _ftol truncates.
				rc::fpush(c, static_cast<double>(r.ratio_numerator().get()));
				rc::farith(c, 0, rc::ldf32(c.mem, civ3::globals::float_100), '*', false);
				rc::farith(c, 0, rc::ldf32(c.mem, civ3::globals::float_half), '+', false);
				r.ratio_percent() = static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c, depth + 4));
#endif
				r.initial_resistance_chance() = 0;
				r.continued_resistance_chance() = 0;
			}
		}
		s.cultures().set(array);
	}
	s.culture_count() = static_cast<int32_t>(n);
	return result;
}

// DIFF: each record nameless and of no effect but a cost factor, quelled
// citizens of 1 and the percentages 100. Returns as CULT's.
CIV3_THISCALL(scenario_resize_difficulties, 1) {
	constexpr uint32_t depth = 0x14;
	const Scenario s(c, c.ecx);
	const uint32_t n = A(0);
	const Holding esi(c, &Cpu::esi, s.addr), ebx(c, &Cpu::ebx, 0);
	uint32_t result = free_array(c, depth, s.difficulties().get());
	s.difficulties() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const Holding edi(c, &Cpu::edi, n);
		const uint32_t array = civ3::direct<civ3::crt::operator_new>(c, depth,
		                                                             n * civ3::elem_size<biq::Difficulty>).addr;
		result = array;
		if (array) {
			const Holding edi_100(c, &Cpu::edi, 100);
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Difficulty r(c, array + i * civ3::elem_size<biq::Difficulty>);
				const Holding esi_r(c, &Cpu::esi, r.addr + 0x43), ebp(c, &Cpu::ebp, n - i);
				r.unread() = 0;
				civ3::direct<civ3::crt::strncpy>(c, depth + 4, r.name().addr, civ3::globals::ansi_empty, 0x3f);
				r.name().bytes()[0x3f] = 0;
				r.content_citizens() = 0;
				r.max_government_transition() = 0;
				r.ai_defensive_start_units() = 0;
				r.ai_offensive_start_units() = 0;
				r.extra_start_unit_1() = 0;
				r.extra_start_unit_2() = 0;
				r.additional_free_support() = 0;
				r.bonus_per_city() = 0;
				r.barbarian_attack_bonus() = 0;
				r.cost_factor() = 1;
				r.optimal_cities_percent() = 100;
				r.ai_trade_rate() = 100;
				r.corruption_percent() = 100;
				r.quelled_citizens() = 1;
			}
		}
		s.difficulties().set(array);
	}
	s.difficulty_count() = static_cast<int32_t>(n);
	return result;
}

// ERAS: each record nameless, its researchers cleared, and unknown_108 1.
// Returns as CULT's.
CIV3_THISCALL(scenario_resize_eras, 1) {
	constexpr uint32_t depth = 0x20;
	const Scenario s(c, c.ecx);
	const uint32_t n = A(0);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::scenario_resize_eras_unwind);
	const Holding esi(c, &Cpu::esi, s.addr), ebx(c, &Cpu::ebx, 0);
	uint32_t result = free_array(c, depth, s.eras().get());
	s.eras() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const Holding edi(c, &Cpu::edi, n);
		const uint32_t array = civ3::direct<civ3::crt::operator_new>(c, depth, n * civ3::elem_size<biq::Era>).addr;
		result = array;
		registration.state(0);
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Era r(c, array + i * civ3::elem_size<biq::Era>);
				const Holding esi_r(c, &Cpu::esi, r.name().addr), edi_r(c, &Cpu::edi, r.addr),
					ebp(c, &Cpu::ebp, n - i);
				r.unread() = 0;
				r.unknown_108() = 1;
				civ3::direct<civ3::crt::strncpy>(c, depth + 4, r.name().addr, civ3::globals::ansi_empty, 0x3f);
				r.name().bytes()[0x3f] = 0;
				civ3::direct<civ3::crt::strncpy>(c, depth + 0x10, r.civilopedia_entry().addr, civ3::globals::ansi_empty,
				                                 0x1f);
				r.civilopedia_entry().bytes()[0x1f] = 0;
				civ3::method_at(c, depth + 4, civ3_biq_era_clear_researchers, r.addr);
			}
		}
		s.eras().set(array);
	}
	s.era_count() = static_cast<int32_t>(n);
	return result;
}

// ESPN: each record without text, performed by none and free. Returns the
// last record's civilopedia entry, as its strncpy leaves it, or as CULT's
// without records.
CIV3_THISCALL(scenario_resize_espionage, 1) {
	constexpr uint32_t depth = 0x10;
	const Scenario s(c, c.ecx);
	const uint32_t n = A(0);
	const Holding edi(c, &Cpu::edi, s.addr), ebx(c, &Cpu::ebx, 0);
	uint32_t result = free_array(c, depth, s.espionage().get());
	s.espionage() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const Holding ebp(c, &Cpu::ebp, n);
		const uint32_t array = civ3::direct<civ3::crt::operator_new>(c, depth + 4,
		                                                             n * civ3::elem_size<biq::Espionage>).addr;
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Espionage r(c, array + i * civ3::elem_size<biq::Espionage>);
				const Holding esi(c, &Cpu::esi, r.addr + 0x83), edi_i(c, &Cpu::edi, n - i);
				r.unread() = 0;
				civ3::direct<civ3::crt::strncpy>(c, depth + 4, r.description().addr, civ3::globals::ansi_empty, 0x7f);
				r.description().bytes()[0x7f] = 0;
				civ3::direct<civ3::crt::strncpy>(c, depth + 0x10, r.name().addr, civ3::globals::ansi_empty, 0x3f);
				r.name().bytes()[0x3f] = 0;
				result = civ3::direct<civ3::crt::strncpy>(c, depth + 0x1c, r.civilopedia_entry().addr,
				                                          civ3::globals::ansi_empty, 0x1f).addr;
				r.civilopedia_entry().bytes()[0x1f] = 0;
				r.performed_by() = 0;
				r.base_cost() = 0;
			}
		}
		s.espionage().set(array);
	}
	s.espionage_count() = static_cast<int32_t>(n);
	return result;
}

// EXPR: each record nameless, of 1 hit point and no retreat bonus. Returns
// as ESPN's, the last record's name.
CIV3_THISCALL(scenario_resize_experience, 1) {
	constexpr uint32_t depth = 0x10;
	const Scenario s(c, c.ecx);
	const uint32_t n = A(0);
	const Holding edi(c, &Cpu::edi, s.addr), ebx(c, &Cpu::ebx, 0);
	uint32_t result = free_array(c, depth, s.experience().get());
	s.experience() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const Holding ebp(c, &Cpu::ebp, n);
		const uint32_t array =
			civ3::direct<civ3::crt::operator_new>(c, depth + 4, n * civ3::elem_size<biq::Experience>).addr;
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Experience r(c, array + i * civ3::elem_size<biq::Experience>);
				const Holding esi(c, &Cpu::esi, r.addr + 0x23), edi_i(c, &Cpu::edi, n - i);
				r.unread() = 0;
				result = civ3::direct<civ3::crt::strncpy>(c, depth + 4, r.name().addr, civ3::globals::ansi_empty,
				                                          0x1f).addr;
				r.name().bytes()[0x1f] = 0;
				r.base_hit_points() = 1;
				r.retreat_bonus() = 0;
			}
		}
		s.experience().set(array);
	}
	s.experience_count() = static_cast<int32_t>(n);
	return result;
}

// TFRM: each record by its constructor. Returns the last record, as the
// constructor leaves it, or as CULT's without records.
CIV3_THISCALL(scenario_resize_worker_jobs, 1) {
	constexpr uint32_t depth = 0x1c;
	const Scenario s(c, c.ecx);
	const uint32_t n = A(0);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::scenario_resize_worker_jobs_unwind);
	const Holding ebp(c, &Cpu::ebp, s.addr), esi(c, &Cpu::esi, 0);
	uint32_t result = free_array(c, depth, s.worker_jobs().get());
	s.worker_jobs() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const Holding edi(c, &Cpu::edi, n);
		const uint32_t array =
			civ3::direct<civ3::crt::operator_new>(c, depth + 4, n * civ3::elem_size<biq::WorkerJob>).addr;
		result = array;
		registration.state(0);
		if (array) {
			const Holding ebx(c, &Cpu::ebx, array);
			for (uint32_t i = 0; i < n; ++i) {
				const uint32_t r = array + i * civ3::elem_size<biq::WorkerJob>;
				const Holding esi_r(c, &Cpu::esi, r), ebp_i(c, &Cpu::ebp, n - i);
				result = civ3::method_at(c, depth + 4, civ3_biq_worker_job_construct, r);
			}
		}
		s.worker_jobs().set(array);
	}
	s.worker_job_count() = static_cast<int32_t>(n);
	return result;
}

// WSIZ: each record nameless, 100 by 100 for 8 civilizations 1 apart, 16
// cities and a tech rate of 1000. Returns as CULT's.
CIV3_THISCALL(scenario_resize_world_sizes, 1) {
	constexpr uint32_t depth = 0x14;
	const Scenario s(c, c.ecx);
	const uint32_t n = A(0);
	const Holding esi(c, &Cpu::esi, s.addr), ebx(c, &Cpu::ebx, 0);
	uint32_t result = free_array(c, depth, s.world_sizes().get());
	s.world_sizes() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const Holding ebp(c, &Cpu::ebp, n);
		const uint32_t array = civ3::direct<civ3::crt::operator_new>(c, depth,
		                                                             n * civ3::elem_size<biq::WorldSize>).addr;
		result = array;
		if (array) {
			const Holding ebp_100(c, &Cpu::ebp, 100);
			for (uint32_t i = 0; i < n; ++i) {
				const biq::WorldSize r(c, array + i * civ3::elem_size<biq::WorldSize>);
				const Holding esi_r(c, &Cpu::esi, r.addr + 8), edi(c, &Cpu::edi, n - i);
				r.unread() = 0;
				r.optimal_cities() = 16;
				r.tech_rate() = 1000;
				civ3::direct<civ3::crt::strncpy>(c, depth + 4, r.name().addr, civ3::globals::ansi_empty, 0x1f);
				r.name().bytes()[0x1f] = 0;
				r.height() = 100;
				r.civ_distance() = 1;
				r.civ_count() = 8;
				r.width() = 100;
			}
		}
		s.world_sizes().set(array);
	}
	s.world_size_count() = static_cast<int32_t>(n);
	return result;
}

// CITY, CLNY, LEAD, SLOC and UNIT: the records destroyed and constructed by
// the array iterators (biq::resize_array); CLNY's, SLOC's and UNIT's
// destructor is an empty function.
CIV3_THISCALL(scenario_resize_cities, 1) {
	const Scenario s(c, c.ecx);
	return biq::resize_array(c, s.addr, s.cities().addr, s.city_count().addr, static_cast<int32_t>(A(0)),
	                         civ3::elem_size<biq::City>, civ3::entries::biq_city_construct,
	                         civ3::entries::biq_city_destruct, civ3::entries::scenario_resize_cities_unwind);
}

CIV3_THISCALL(scenario_resize_colonies, 1) {
	const Scenario s(c, c.ecx);
	return biq::resize_array(c, s.addr, s.colonies().addr, s.colony_count().addr, static_cast<int32_t>(A(0)),
	                         civ3::elem_size<biq::Colony>, civ3::entries::biq_colony_construct,
	                         civ3::entries::biq_record_destruct, civ3::entries::scenario_resize_colonies_unwind);
}

CIV3_THISCALL(scenario_resize_leaders, 1) {
	const Scenario s(c, c.ecx);
	return biq::resize_array(c, s.addr, s.leaders().addr, s.leader_count().addr, static_cast<int32_t>(A(0)),
	                         civ3::elem_size<biq::Leader>, civ3::entries::biq_leader_construct,
	                         civ3::entries::biq_leader_destruct, civ3::entries::scenario_resize_leaders_unwind);
}

CIV3_THISCALL(scenario_resize_start_locations, 1) {
	const Scenario s(c, c.ecx);
	return biq::resize_array(c, s.addr, s.start_locations().addr, s.start_location_count().addr,
	                         static_cast<int32_t>(A(0)), civ3::elem_size<biq::StartLocation>,
	                         civ3::entries::biq_start_location_construct, civ3::entries::biq_record_destruct,
	                         civ3::entries::scenario_resize_start_locations_unwind);
}

CIV3_THISCALL(scenario_resize_units, 1) {
	const Scenario s(c, c.ecx);
	return biq::resize_array(c, s.addr, s.units().addr, s.unit_count().addr, static_cast<int32_t>(A(0)),
	                         civ3::elem_size<biq::Unit>, civ3::entries::biq_unit_construct,
	                         civ3::entries::biq_record_destruct, civ3::entries::scenario_resize_units_unwind);
}
