#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

struct EspionageState;
EspionageState espionage_screen_construct(EspionageState a);
uint32_t espionage_screen_destruct(EspionageState a);

} // namespace civ3::ui

