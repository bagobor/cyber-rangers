#pragma once

// Rules shared by rules.cpp and battle.cpp. Not for the game.

#include "sim/world.h"

#include <string>

namespace cr::detail {

/// A Ranger or the player knocked offline: reboot at a safe hub, hold wiped.
void retreat(World& w, Agent& a, const std::string& by);
/// A swarm or a black-hat deleted in `subnet`: bounty, record, news, event.
/// `killer` may be null (Coalition security).
void deleted(World& w, Agent& victim, Agent* killer, int subnet);

} // namespace cr::detail
