#pragma once

// Wingmen: Rangers for hire at Ranger Nodes who fly and fight beside the
// player (GDD §6, Botnet Command: "hiring and coordinating allied wingman
// rigs").
//
// A Ranger Node keeps a few recruits on its board, restocked every 15
// cycles. Hiring one costs a signing fee and a wage every cycle after. A
// wingman is an Agent of kind Wingman: it keeps the player's place, jumps
// with the player, docks with it and waits outside rifts. In a battle it
// fights on the player's side, fires at the player's locked target when it
// can, and keeps its distance by temperament: a cautious wingman stays back
// and breaks off when its hull runs low, a reckless one closes in. Its
// bounties go to the player; its kills and experience are its own, and it
// spends its skill points as an AI Ranger does. A wingman whose rig crashes
// in a battle bails out of the wing, and one left unpaid three cycles in a
// row quits. Docked, wingmen patch up on the player's credits.
//
// The wing holds 1 + Botnet Command / 2 rigs: 1 to 3.

#include "sim/world.h"

#include <string>
#include <vector>

namespace cr {

constexpr int kRecruitsPerNode = 3;
/// Cycles an unpaid wingman waits before it quits.
constexpr int kUnpaidLimit = 3;

enum class Temper : uint8_t { Cautious, Steady, Reckless };
Temper temper(const Agent& a);
const char* temperName(Temper t);
/// What the temper means in a battle, in a few words.
const char* temperBlurb(Temper t);

/// How many wingmen the leader can keep.
int wingCap(const Agent& leader);
/// The leader's wingmen, alive, in the order they were hired.
std::vector<int> wingOf(const World& w, int leader);
/// What the wing costs the leader every cycle.
int wingWage(const World& w, int leader);
/// What hiring the recruit costs up front.
int signingFee(const Agent& recruit);

/// Hires recruit `index` of the Ranger Node the player is docked at.
bool hireWingman(World& w, int index, std::string* why = nullptr);
/// Lets a wingman go. It keeps nothing of the player's.
bool dismissWingman(World& w, int agent, std::string* why = nullptr);

namespace detail {
/// Fills a Ranger Node's board. Uses its own random numbers, so the
/// network's stay the same with or without wingmen.
void stockRecruits(World& w, int server);
/// Wingmen take the player's place: subnet, jump, dock and reboot.
void syncWing(World& w);
/// The end of a cycle: wages. Unpaid three cycles in a row, a wingman quits.
void payWing(World& w);
/// A wingman's rig crashed in a battle: it bails out of the wing.
void wingDown(World& w, Agent& a, const std::string& by);
/// The leader who collects a wingman's bounties, or the agent itself.
Agent& payee(World& w, Agent& a);
} // namespace detail

} // namespace cr
