#pragma once

// The interface's implementation of the rules' interface
// (civ3/include/civ3/game/interface.h).
namespace civ3::ui {

// Installs it; the game's start-up and the rule tests' runner call this
// before any rule runs.
void install_interface();

} // namespace civ3::ui
