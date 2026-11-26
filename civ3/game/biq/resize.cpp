#include "civ3/guest/code.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/game/biq/native/leader.h"
#include "civ3/game/biq/native/map_objects.h"
// The scenario's resize functions of the other sections: each frees its
// section's array and allocates `count` records again, constructing them, and
// stores the count as given, even when it is not positive or the allocation
// fails. The compiler folds the CULT records' ratio to 100.
//
// Their records are constructed inline (TFRM's by its constructor). Those of
// LEAD and the map's sections, whose records have destructors, make their
// arrays with the C runtime's array iterators (records.h).

#include "records.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"


namespace {

using civ3::Scenario;
using rc::Cpu;
namespace biq = civ3::biq;

// The old array's delete. Returns eax as the original leaves it: the
// delete's result, or 0 without an array.
civ3::Word free_array(Cpu& c, civ3::gaddr<void> array) {
	if (!array) return 0u;
	civ3::direct<civ3::crt::operator_delete>(c, array);
	return civ3::previous_result(c);
}

// The records' destructor of CLNY, SLOC and UNIT: an empty function,
// which the iterator calls as a thiscall destructor of each record.
civ3::crt::ElementFunction record_destruct() {
	return civ3::code_of<&civ3::engine::biq_record_destruct>().as<void(civ3::gaddr<void>), civ3::Convention::thiscall>();
}

} // namespace

// CULT: each record nameless, a ratio of 1 to 1, 100 percent. Returns the
// array, or 0, or the old one's delete's result if it allocates none.
civ3::Word civ3::biq::resize_cultures(rc::Cpu& c, Scenario s, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::Word result = free_array(c, s.cultures().get());
	s.cultures() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const civ3::gaddr<void> array = civ3::direct<civ3::crt::operator_new>(c, n * civ3::elem_size<biq::Culture>);
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Culture r(c, (array + i * civ3::elem_size<biq::Culture>).as<biq::Culture>());
				r.unread() = 0;
				r.name() = "";
				r.propaganda_chance() = 0;
				r.ratio_numerator() = 1;
				r.ratio_denominator() = 1;
				r.ratio_percent() = 100;
				r.initial_resistance_chance() = 0;
				r.continued_resistance_chance() = 0;
			}
		}
		s.cultures().set(array.as<biq::Culture>());
	}
	s.culture_count() = static_cast<int32_t>(n);
	return result;
}

CIV3_ADAPTER(scenario_resize_cultures, civ3::biq::resize_cultures);

// DIFF: each record nameless and of no effect but a cost factor, quelled
// citizens of 1 and the percentages 100. Returns as CULT's.
civ3::Word civ3::biq::resize_difficulties(rc::Cpu& c, Scenario s, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::Word result = free_array(c, s.difficulties().get());
	s.difficulties() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const civ3::gaddr<void> array = civ3::direct<civ3::crt::operator_new>(c,
		                                                             n * civ3::elem_size<biq::Difficulty>);
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Difficulty r(c, (array + i * civ3::elem_size<biq::Difficulty>).as<biq::Difficulty>());
				r.unread() = 0;
				r.name() = "";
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
		s.difficulties().set(array.as<biq::Difficulty>());
	}
	s.difficulty_count() = static_cast<int32_t>(n);
	return result;
}

CIV3_ADAPTER(scenario_resize_difficulties, civ3::biq::resize_difficulties);

// ERAS: each record nameless, its researchers cleared, and unknown_108 1.
// Returns as CULT's.
civ3::Word civ3::biq::resize_eras(rc::Cpu& c, Scenario s, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::Word result = free_array(c, s.eras().get());
	s.eras() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const civ3::gaddr<void> array = civ3::direct<civ3::crt::operator_new>(c, n * civ3::elem_size<biq::Era>);
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Era r(c, (array + i * civ3::elem_size<biq::Era>).as<biq::Era>());
				r.unread() = 0;
				r.unknown_108() = 1;
				r.name() = "";
				r.civilopedia_entry() = "";
				civ3::direct<biq::era::clear_researchers>(c, r);
			}
		}
		s.eras().set(array.as<biq::Era>());
	}
	s.era_count() = static_cast<int32_t>(n);
	return result;
}

CIV3_ADAPTER(scenario_resize_eras, civ3::biq::resize_eras);

// ESPN: each record without text, performed by none and free. Returns the
// last record's civilopedia entry, as its strncpy leaves it, or as CULT's
// without records.
civ3::Word civ3::biq::resize_espionage(rc::Cpu& c, Scenario s, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::Word result = free_array(c, s.espionage().get());
	s.espionage() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const civ3::gaddr<void> array = civ3::direct<civ3::crt::operator_new>(c,
		                                                             n * civ3::elem_size<biq::Espionage>);
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Espionage r(c, (array + i * civ3::elem_size<biq::Espionage>).as<biq::Espionage>());
				r.unread() = 0;
				r.description() = "";
				r.name() = "";
				r.civilopedia_entry() = "";
				result = r.civilopedia_entry().ptr();
				r.performed_by() = 0;
				r.base_cost() = 0;
			}
		}
		s.espionage().set(array.as<biq::Espionage>());
	}
	s.espionage_count() = static_cast<int32_t>(n);
	return result;
}

CIV3_ADAPTER(scenario_resize_espionage, civ3::biq::resize_espionage);

// EXPR: each record nameless, of 1 hit point and no retreat bonus. Returns
// as ESPN's, the last record's name.
civ3::Word civ3::biq::resize_experience(rc::Cpu& c, Scenario s, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::Word result = free_array(c, s.experience().get());
	s.experience() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const civ3::gaddr<void> array =
			civ3::direct<civ3::crt::operator_new>(c, n * civ3::elem_size<biq::Experience>);
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::Experience r(c, (array + i * civ3::elem_size<biq::Experience>).as<biq::Experience>());
				r.unread() = 0;
				r.name() = "";
				result = r.name().ptr();
				r.base_hit_points() = 1;
				r.retreat_bonus() = 0;
			}
		}
		s.experience().set(array.as<biq::Experience>());
	}
	s.experience_count() = static_cast<int32_t>(n);
	return result;
}

CIV3_ADAPTER(scenario_resize_experience, civ3::biq::resize_experience);

// TFRM: each record by its constructor. Returns the last record, as the
// constructor leaves it, or as CULT's without records.
civ3::Word civ3::biq::resize_worker_jobs(rc::Cpu& c, Scenario s, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::Word result = free_array(c, s.worker_jobs().get());
	s.worker_jobs() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const civ3::gaddr<void> array =
			civ3::direct<civ3::crt::operator_new>(c, n * civ3::elem_size<biq::WorkerJob>);
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::WorkerJob r(c, (array + i * civ3::elem_size<biq::WorkerJob>).as<biq::WorkerJob>());
				result = civ3::direct<biq::worker_job::construct>(c, r).ptr();
			}
		}
		s.worker_jobs().set(array.as<biq::WorkerJob>());
	}
	s.worker_job_count() = static_cast<int32_t>(n);
	return result;
}

CIV3_ADAPTER(scenario_resize_worker_jobs, civ3::biq::resize_worker_jobs);

// WSIZ: each record nameless, 100 by 100 for 8 civilizations 1 apart, 16
// cities and a tech rate of 1000. Returns as CULT's.
civ3::Word civ3::biq::resize_world_sizes(rc::Cpu& c, Scenario s, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::Word result = free_array(c, s.world_sizes().get());
	s.world_sizes() = nullptr;
	if (static_cast<int32_t>(n) > 0) {
		const civ3::gaddr<void> array = civ3::direct<civ3::crt::operator_new>(c,
		                                                             n * civ3::elem_size<biq::WorldSize>);
		result = array;
		if (array) {
			for (uint32_t i = 0; i < n; ++i) {
				const biq::WorldSize r(c, (array + i * civ3::elem_size<biq::WorldSize>).as<biq::WorldSize>());
				r.unread() = 0;
				r.optimal_cities() = 16;
				r.tech_rate() = 1000;
				r.name() = "";
				r.height() = 100;
				r.civ_distance() = 1;
				r.civ_count() = 8;
				r.width() = 100;
			}
		}
		s.world_sizes().set(array.as<biq::WorldSize>());
	}
	s.world_size_count() = static_cast<int32_t>(n);
	return result;
}

CIV3_ADAPTER(scenario_resize_world_sizes, civ3::biq::resize_world_sizes);

// CITY, CLNY, LEAD, SLOC and UNIT: the records destroyed and constructed by
// the array iterators (biq::resize_array); CLNY's, SLOC's and UNIT's
// destructor is an empty function.
uint32_t civ3::biq::resize_cities(rc::Cpu& c, Scenario s, int32_t count) {
	return biq::resize_array(c, s.cities(), s.city_count(), count, civ3::code_of<&civ3::game::biq_city_construct>(),
	                         civ3::code_of<&civ3::game::biq_city_destruct>());
}

CIV3_ADAPTER(scenario_resize_cities, civ3::biq::resize_cities);

uint32_t civ3::biq::resize_colonies(rc::Cpu& c, Scenario s, int32_t count) {
	return biq::resize_array(c, s.colonies(), s.colony_count(), count, civ3::code_of<&civ3::game::biq_colony_construct>(),
	                         record_destruct());
}

CIV3_ADAPTER(scenario_resize_colonies, civ3::biq::resize_colonies);

uint32_t civ3::biq::resize_leaders(rc::Cpu& c, Scenario s, int32_t count) {
	return biq::resize_array(c, s.leaders(), s.leader_count(), count, civ3::code_of<&civ3::game::biq_leader_construct>(),
	                         civ3::code_of<&civ3::game::biq_leader_destruct>());
}

CIV3_ADAPTER(scenario_resize_leaders, civ3::biq::resize_leaders);

uint32_t civ3::biq::resize_start_locations(rc::Cpu& c, Scenario s, int32_t count) {
	return biq::resize_array(c, s.start_locations(), s.start_location_count(), count,
	                         civ3::code_of<&civ3::game::biq_start_location_construct>(), record_destruct());
}

CIV3_ADAPTER(scenario_resize_start_locations, civ3::biq::resize_start_locations);

uint32_t civ3::biq::resize_units(rc::Cpu& c, Scenario s, int32_t count) {
	return biq::resize_array(c, s.units(), s.unit_count(), count, civ3::code_of<&civ3::game::biq_unit_construct>(),
	                         record_destruct());
}

CIV3_ADAPTER(scenario_resize_units, civ3::biq::resize_units);
