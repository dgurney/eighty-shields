set(slots_default ON)
if(CMAKE_HOST_WIN32)
	set(slots_default OFF)
endif()
option(CIV3_BUILD_SLOTS "Limit build and heavy test jobs across checkouts" ${slots_default})
if(NOT CIV3_BUILD_SLOTS)
	return()
endif()
if(NOT CMAKE_HOST_UNIX)
	message(FATAL_ERROR "CIV3_BUILD_SLOTS requires a Unix build host")
endif()

# The launcher (tools/slot), which cargo builds for the host as the build is
# configured, also where the game is cross-compiled. It is kept in the user's
# cache under the hash of its sources, which checkouts at the same sources
# share.
set(slot_dir "${CMAKE_SOURCE_DIR}/tools/slot")
file(GLOB_RECURSE slot_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false RELATIVE "${slot_dir}" "${slot_dir}/*")
list(SORT slot_sources)
set(slot_key "${CMAKE_HOST_SYSTEM_NAME};${CMAKE_HOST_SYSTEM_PROCESSOR}")
foreach(source IN LISTS slot_sources)
	file(SHA256 "${slot_dir}/${source}" source_key)
	string(APPEND slot_key ";${source};${source_key}")
endforeach()
string(SHA256 slot_key "${slot_key}")
set(CIV3_SLOT "${CIV3_CACHE_ROOT}/civ3-slot-${slot_key}")
if(NOT EXISTS "${CIV3_SLOT}")
	file(MAKE_DIRECTORY "${CIV3_CACHE_ROOT}")
	find_program(slot_cargo cargo REQUIRED NO_CMAKE_FIND_ROOT_PATH)
	mark_as_advanced(slot_cargo)
	string(RANDOM LENGTH 16 slot_tag)
	set(slot_target "${CIV3_SLOT}.tmp-${slot_tag}")
	# Without debug information, which would make it ten times the size.
	execute_process(COMMAND "${slot_cargo}" build --quiet --release --locked
		--config "profile.release.strip=\"debuginfo\"" --manifest-path "${slot_dir}/Cargo.toml"
		--bin civ3-slot --target-dir "${slot_target}"
		RESULT_VARIABLE slot_result)
	if(slot_result STREQUAL "0")
		file(RENAME "${slot_target}/release/civ3-slot" "${CIV3_SLOT}")
	endif()
	file(REMOVE_RECURSE "${slot_target}")
	if(NOT slot_result STREQUAL "0")
		message(FATAL_ERROR "Could not build civ3-slot (${slot_result})")
	endif()
endif()

list(PREPEND CMAKE_C_COMPILER_LAUNCHER "${CIV3_SLOT}")
list(PREPEND CMAKE_C_LINKER_LAUNCHER "${CIV3_SLOT}" --slots=2)
