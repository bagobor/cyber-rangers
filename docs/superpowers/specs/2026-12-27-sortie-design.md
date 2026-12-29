# Sorties: flying inside a subnet

Status: approved by the user on 2026-12-27. No code exists yet.

## Intent

The user asked how to improve sector-specific gameplay: "make player spend more time in a
specific node and it should be fun and interactive". They picked live flight.

A subnet today is a panel. It holds 1.7 servers on average. At cycle 0, 50% of subnets have no
lost packets, rift or hostiles; at cycle 100, 32% do. Capture is one click and about 10 ended turns for a
40-unit field. Rifts are the only flying, and 5% of subnets have one.

"More time" here means minutes of play, not cycles. The war moves on each cycle, so a design
that asks the player to wait in a subnet would punish them for it. (Our reading; the user has
seen it and not objected.)

## Goals

- Each open subnet offers a flight worth making: 2 to 3 minutes, one cycle.
- The player decides, second by second, whether to grab more or leave.
- Subnets of different factions play differently. The first version proves this with one
  faction, Iron-Nodes.
- What happens in the flight changes the network map.

## Non-goals for the first version

- Activities for the other four factions (listed at the end).
- Wingmen or AI Rangers inside a sortie.
- Quarantined subnets and the Deep Subnet: those stay for battles.
- Long-term bases in a subnet.

## What would make it a failure

- Sorties pay so well that trade, contracts and rifts stop mattering.
- Players feel they must fly each subnet they pass. CAPTURE stays, and skipping costs nothing.
- It plays as a rift with a different floor.

## Approaches

| | Trade-off |
|---|---|
| **Live flight** (picked by the user) | Most interactive, and it reuses the rift's controls and fighting. Needs the most new content. |
| Turn-based board | Cheaper, but close to today's battles. |
| Long-term foothold | Gives reasons to return, but plays as menus. A candidate for later. |

## The flight

**Entry.** The subnet panel gets a FLY IN button ("JACK IN" already means rifts). It works when
the rig is in the subnet, docked or not (a docked rig leaves the dock first, with the usual
snapshot), and the subnet is neither quarantined nor deep. Hostiles in the subnet must go first,
the rule rifts have, docked or not. The panel shows the risk word rifts
use, and the cycles left when the subnet is still refilling. Entry needs no
hold space, but the panel warns when the hold is full.

**The sector.** A floor of 120 by 80 units, about nine rift screens, with a camera that follows
the rig. It holds:

- the gate, where the rig comes in;
- one landmark for each real server of the subnet, named;
- packet clusters: up to 24 units of the subnet's real packet field. The rest of a bigger field
  stays out of the flight. With no field, or under 12 units, loose salvage tops the floor up to 12;
- the faction's activity (Iron-Nodes: the foundry);
- walls that block flight and shots.

The layout comes from the network's seed, the subnet and the cycle, so tests can replay it. Fog covers
what the rig has not come within 14 units of. A small map in the corner shows what is uncovered.

**Towing.** Flying over a cluster hooks it. A cluster holds 4 to 6 units. A rig tows up to three, and
each cuts its speed by 12%. A hit on the hull (not the firewall) shakes the last one loose; it
stays where it fell. Bringing clusters to the gate loads them into the hold. That salvage is
safe unless the rig crashes. Field units the player leaves behind stay in the subnet's field; loose
salvage left behind is gone, so flying in and out makes nothing for CAPTURE.

A Data Siphon widens the hook's reach. Units pay 1 Trade experience each, as CAPTURE does.

**Alert.** It starts at 0 and climbs one level every 30 seconds, up to 5. Each level sends a pack
from the edge of the sector: drones first, sentinels from level 2, a Warden at level 5. After
that a pack comes every 20 seconds. Turrets guard about half the clusters from the start. Kills
drop no shards: the pay is the salvage and the activity.

**Difficulty** comes from the place, not from the rig, so a better rig makes flights easier. The
sector's grade is its infection × 4, plus its dug-in level, plus one per 150 cycles of war, from
0 to 8. It feeds the rift's existing hull and damage scales.

**Real swarms** stay out of the flight. An undocked rig that shares a subnet with Purgers goes
to battle at the end of the cycle, before the player could fly, so swarms in the flight would
be rare and would need a second way into battles.

**Leaving.** There are three ways out:

- *The gate:* stay in it for 1.5 seconds. No cost.
- *Jacking out* (Escape), from anywhere: the clusters in tow are lost and the hull takes 10%, as in a rift.
- *A crash:* the usual restore from the last snapshot, which already wipes the hold, so banked
  salvage goes too. The field keeps its units, and a finished part or its reward is lost. The
  subnet's infection drop stays.

The flight changes the network once, when it ends. After a summary, the cycle ends by itself, and
a battle opens if swarms arrive that cycle.

**Refill.** A subnet can be flown again 8 cycles later. The map marks nothing; the panel says when.

## Iron-Nodes: the foundry

A foundry stands far from the gate. The player docks at its pad to start it, which raises the
alert by one. It works for 45 seconds while packs go for it instead of the rig. The foundry has
a hull of its own and works only while the rig is within 12 units, so the player cannot leave it.

If it falls, it is gone for this flight. If it finishes, the player picks one:

- **Send the part to the hub:** 12 units toward its project, counted as the player's share, and
  3 standing with the subnet's owner. Not offered without a hub that has a project.
- **Fit it to the rig:** the most worn mount or module becomes new, and the hull gets 25% back.

Either way the subnet's infection drops 5 points.

Subnets of other factions get the common flight without an activity in the first version.

## Pay

Targets for a new pilot's rig on autopilot, salvage only, sold at the best buyer:

| Flight | Credits |
|---|---|
| Far rim, with a field | 400 to 600 |
| Near the Deep Subnet, with a field | up to 1,000, at a grade that crashes a new pilot more often than not |
| No field | 150 to 300 |

A delivery makes 575 a cycle and CAPTURE 90 to 200. The foundry's reward comes on top, and the
probe reports it apart. A flight without a field pays less than a delivery on purpose: it is
something to do on the way, not a reason to visit each subnet. If probes
miss the target, tune the units on the floor and the alert's pace before the prices. Rare finds and
new currencies stay out.

## Controls and screen

The rift's controls carry over: mouse and keys, touch sticks, and P for the autopilot. The HUD
shows the alert level, clusters in tow, salvage banked, hull and firewall. While the foundry works,
its hull and time show above it. An arrow at the screen edge points to the gate. The floor takes the owner's colour.

## Constraints

- The rules live in `src/sim`, step at a fixed 60 Hz, and replay from a seed. Tests come first.
- Rifts must play as they do now: the same seed and inputs give the same run before and after.
- Saving stays off during a flight, as in rifts. The save gains the cycle each subnet was last
  flown (version 20); older saves load with all subnets ready.
- It must run in the browser and on phones.
- Drawings reuse existing models and line art. The foundry and gate may be simple shapes.

## Order of work

1. The flight's rules with tests and an autopilot, no screen.
2. The screen: camera, fog, small map, HUD, touch.
3. The foundry.
4. A probe in `tools/balance/`, tuning, DESIGN.md.
5. The user plays it. Only then the next faction.

## Left to the builder

How rifts and sorties share code, the shapes of walls and packs, the summary's layout, effects,
and exact numbers inside the pay target.

## Later: the other factions

- Proxy-Guild: race couriers through moving gates.
- Standard-OS: escort a patch to infected machines.
- Neural-Weavers: slip past watchers unseen.
- Core-Architects: route power through a locked vault.

## Change on 2026-12-28: danger where the pay is

The user asked for danger on the best-paying flights. A sector next to the Deep Subnet now flies
three grades above one at the far rim, packs bring more sentinels, higher grades guard more clusters
and lay out more of the field, and a foundry at work holds some sentinels off. `docs/DESIGN.md`,
"Sorties", has the rules and the new table. The front with a field pays about 1,100, a little over
the 1,000 above.
