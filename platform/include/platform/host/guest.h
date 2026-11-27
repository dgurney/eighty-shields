// Process environment and Win32 error values shared by platform services.
#pragma once
#include "platform/context.h"
#include <cstdint>
#include <string>

namespace platform::host {
using rc::Cpu;
// ---------------------------------------------------------- last error

void set_last_error(uint32_t err);
uint32_t last_error();

// Common Win32 error codes.
enum : uint32_t {
	ERROR_SUCCESS = 0,
	ERROR_INVALID_FUNCTION = 1,
	ERROR_FILE_NOT_FOUND = 2,
	ERROR_PATH_NOT_FOUND = 3,
	ERROR_TOO_MANY_OPEN_FILES = 4,
	ERROR_ACCESS_DENIED = 5,
	ERROR_INVALID_HANDLE = 6,
	ERROR_NOT_ENOUGH_MEMORY = 8,
	ERROR_NO_MORE_FILES = 18,
	ERROR_HANDLE_EOF = 38,
	ERROR_NOT_SUPPORTED = 50,
	ERROR_FILE_EXISTS = 80,
	ERROR_INVALID_PARAMETER = 87,
	ERROR_DISK_FULL = 112,
	ERROR_INSUFFICIENT_BUFFER = 122,
	ERROR_INVALID_NAME = 123,
	ERROR_MOD_NOT_FOUND = 126,
	ERROR_PROC_NOT_FOUND = 127,
	ERROR_NEGATIVE_SEEK = 131,
	ERROR_ALREADY_EXISTS = 183,
	ERROR_ENVVAR_NOT_FOUND = 203,
	ERROR_MORE_DATA = 234,
	ERROR_FILE_INVALID = 1006,
	ERROR_NO_MORE_ITEMS = 259,
	ERROR_CALL_NOT_IMPLEMENTED = 120,
};

constexpr uint32_t INVALID_HANDLE_VALUE = 0xFFFFFFFFu;

// ------------------------------------------------------- environment

// Install layout, decided at startup.
struct Paths {
	std::string install_root; // host path of the Civ3 Complete directory
	std::string exe_dir;      // host path of the Conquests directory
};
const Paths& paths();
void set_paths(Paths p);

uint64_t ticks_ms(); // monotonic milliseconds since startup
uint32_t tick_count(); // GetTickCount's value, also used for message times

uint32_t create_mutex(const char* name, bool owned);
uint32_t release_mutex(uint32_t handle);
} // namespace platform::host
