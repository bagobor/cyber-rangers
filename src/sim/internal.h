#pragma once

// Rules shared by rules.cpp and battle.cpp. Not for the game.

#include "sim/world.h"

#include <string>

namespace cr::detail {

/// A Ranger knocked offline: reboot at a safe hub, hold wiped. The player
/// is restored from its last dock instead (crashPlayer()).
void retreat(World& w, Agent& a, const std::string& by);
/// The agent leaves its dock (docked = -1); the player's rig is snapshotted first.
void leaveDock(World& w, Agent& a);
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

/// Purger swarms alive, and how many the network holds before spawning stops (rules.cpp).
int purgerCount(const World& w);
int swarmCap(const World& w);

/// A turn of the front: Purgers spread infection, defenders scrub it out (rules.cpp).
void spreadAndHeal(World& w);

} // namespace cr::detail
