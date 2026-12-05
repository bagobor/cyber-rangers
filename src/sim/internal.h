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
/// An AI Ranger docked at a hub spends spare credits on a better weapon or a module.
void aiShop(World& w, Agent& a);

// contracts.cpp
/// A swarm deleted by `killer` in `subnet`: counts toward its bounties.
void contractKill(World& w, Agent& killer, int subnet);
/// The agent just docked: deliveries to this server are done.
void docked(World& w, Agent& a);
/// The hold was wiped: held packages are lost and their contracts fail.
void lostCargo(World& w, Agent& a);
/// Coalition security scans smugglers in the subnets it guards (end of turn).
void scanSmugglers(World& w);
/// An AI Ranger docked at a hub may take a job; true when it set a course.
bool aiContract(World& w, Agent& a);

} // namespace cr::detail
