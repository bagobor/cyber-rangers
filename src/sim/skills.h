#pragma once

// Ranger skills and experience.
//
// Experience comes from what a Ranger does: deleting swarms and black-hats,
// trade profit, contracts and console quests, darknet work, rifts, and the
// war itself (liberations, R&D, Warden Prime). Each level brings one skill
// point; a skill takes up to kMaxSkill points:
//
//   Targeting            hit chance and damage, in battles and rifts
//   Evasion              dodge in battles, less damage taken in rifts
//   Systems Engineering  slower wear, cheaper patching
//   Market-Ops           better buy and sell prices
//   Social Engineering   bigger contract and quest payouts; quests can test it
//   Botnet Command       allied botnet drones fight beside the rig in battles
//
// AI Rangers spend their points as they level (detail::aiLearn), and their
// skills count in off-screen fights and rift dives too.
//
// Console quests see the skills as counters named by skillKey(): a .quest
// file can offer a choice with [social >= 2] without declaring it.
//
// The source with the most experience names the Ranger's specialization:
// Net-Enforcer, Data-Broker, Fixer, Black-Hat, Rift Diver or Frontline Ranger.

#include "sim/world.h"

#include <string>

namespace cr {

constexpr int kMaxSkill = 5;
constexpr int kKillXp = 60;	///< experience for a swarm or black-hat deleted

const char* skillName(Skill s);
/// The lowercase one-word name scripts and quest files use: "targeting", "market", ...
const char* skillKey(Skill s);
/// What `level` points in the skill give, in a few words.
std::string skillEffect(Skill s, int level);
/// Skill from its key, or false.
bool skillByKey(const std::string& key, Skill& out);

/// Total experience needed to reach `level` (level 1 needs none).
int xpForLevel(int level);
int levelOf(int xp);
inline int level(const Agent& a) { return levelOf(a.xp); }
inline int skillLevel(const Agent& a, Skill s) { return a.skills[size_t(s)]; }
/// Points earned and not spent yet.
int skillPoints(const Agent& a);
bool learnSkill(World& w, int agent, Skill s, std::string* why = nullptr);

/// "Net-Enforcer", "Data-Broker", ... or "Rookie" before 100 experience.
const char* specialization(const Agent& a);
const char* xpSourceName(XpSource s);

// effects ------------------------------------------------------------------

float skillAccuracy(const Agent& a);	///< added to every hit chance
float skillDamage(const Agent& a);		///< multiplies every hit
float skillEvasion(const Agent& a);		///< added to evasion
float wearFactor(const Agent& a);		///< multiplies all wear
float patchFactor(const Agent& a);		///< multiplies patch bills
float buyFactor(const Agent& a);		///< multiplies market buy prices
float sellFactor(const Agent& a);		///< multiplies market sell prices
float rewardFactor(const Agent& a);		///< multiplies contract and quest pay
float spreadFactor(const Agent& a);		///< Market-Ops: multiplies the exchanges' token spread
float loanRateFactor(const Agent& a);	///< Social Engineering: multiplies a loan's rate
float riftDamageTaken(const Agent& a);	///< multiplies damage the rig takes in a rift
float riftClearBonus(const Agent& a);	///< added to an AI Ranger's chance to clear a rift it dives
/// Botnet drones that join the rig's battles.
int botnetDrones(const Agent& a);

namespace detail {
/// Experience for an agent; the player hears about a new level.
void gainXp(World& w, Agent& a, XpSource from, int xp);
/// An AI Ranger spends its skill points on a plan that suits its temperament:
/// hunters on Targeting and Evasion, traders on Market-Ops and Social
/// Engineering. gainXp calls it on every level an AI Ranger gains.
void aiLearn(World& w, Agent& a);
} // namespace detail

} // namespace cr
