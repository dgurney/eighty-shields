#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

struct ForeignAdvisor;
ForeignAdvisor foreign_advisor_construct(ForeignAdvisor a);
void foreign_advisor_destruct(ForeignAdvisor a);

} // namespace civ3::ui

