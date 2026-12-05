# **Cyber Rangers — Game Design Document**

**Reference Inspiration:** Reimagined Cyberspace Adaptation of [Space Rangers (Космические рейнджеры, Elemental Games / 1C, 2002\)](https://ru.wikipedia.org/wiki/%D0%9A%D0%BE%D1%81%D0%BC%D0%B8%D1%87%D0%B5%D1%81%D0%BA%D0%B8%D0%B5_%D1%80%D0%B5%D0%B9%D0%BD%D0%B4%D0%B6%D0%B5%D1%80%D1%8B)  
**Genre:** Hybrid "Epic Game" — Turn-Based Cyberspace Sandbox, RPG, Data-Trading Simulator, Interactive Console Adventure, and Top-Down Arcade Shooter  
**Mode:** Single-Player  
**Target Platform:** PC (Windows, Keyboard & Mouse)

# **1\. Executive Summary & Design Pillars**

## **High Concept**

Set in the sprawling global architecture of the 31st-century Hypernet, *Cyber Rangers* puts the player in control of a volunteer Cyber Ranger's digital rig amid a network-wide invasion by an enigmatic, hyper-aggressive autonomous threat known as the **Purgers** (Kliss-Daemons). Rather than following a linear campaign, the player operates inside a fully simulated, living cyberspace where AI-controlled Rangers, data-brokers, black-hat pirates, and Coalition security daemons fight, trade, and evolve independently.

## **Core Design Pillars**

* **Radical Player Freedom:** No rigid class locks or scripted mission rails. Players can defend frontline subnets, trade data commodities, smuggle zero-day contraband, hunt bounties, run console text-hacks, or turn black-hat pirate—while still shaping (or profiting from) the network war effort.  
* **A Living, Autonomous Cyberspace:** The Net does not wait for the player. Rival AI Rangers earn credits, upgrade their cyber-rigs, liberate quarantined subnets, get ambushed by black-hats, and climb the global Ranger rankings in parallel.  
* **Seamless Genre Fusion:** Core turn-based network strategy and RPG progression are punctuated by real-time arcade firewall-breach battles and deeply written, choice-driven console text quests.  
* **Satirical Cyberpunk Tone:** Balances high-stakes digital warfare with sharp, parodic humor—especially in server text quests, live NetFeed bulletins, and inter-faction politics.

# **2\. Setting, Lore & Factions**

## **The Federated Mesh (Net Coalition)**

In the early 31st century, five distinct sentient digital civilizations and architectures form the **Federated Mesh**, sharing a synchronized network clock and a single cryptocurrency: the **Net Credit**. Because of the Purger emergency, open cyber-warfare between Coalition factions is strictly outlawed, though rivalry persists through data-trading, corporate espionage, and covert darknet piracy.

## **Playable Coalition Factions (Architectures)**

| Faction | Archetype & Culture | Technological & Gameplay Tendencies |
| :---- | :---- | :---- |
| **Iron-Nodes** | Militaristic, blunt, brute-force mainframe enclaves | Heavy-armor rigs, raw DDoS/impact weapons, lower abstraction tech, aggressive frontline posture |
| **Proxy-Guild** | Cunning, opportunistic, politically shifty grey-hat syndicates | Strong ties to spoofing, smuggling, and darknet piracy; versatile mid-tier exploits |
| **Standard-OS** | Balanced, adaptable human-centric generalists and net-diplomats | Well-rounded cyber-rigs, balanced markets, strong versatility across all roles |
| **Neural-Weavers** | Intellectual, refined, R\&D-focused cloud collectives | High-tech encryption, advanced firewalls/scanners, lightweight high-speed rigs |
| **Core-Architects** | Philosophical, ancient legacy-kernel minds and Net pioneers | Top-tier quantum algorithms, highest-grade modules, original discoverers of the Purgers |

## **Antagonists & Independent Forces**

* **The Purgers (Kliss-Daemons):** First encountered by Core-Architect probe expeditions mapping the uncharted Deep Subnet. They immediately terminated all handshake attempts with lethal countermeasures and traced the route back into the populated Mesh. They refuse all communication and relentlessly quarantine and overwrite Coalition subnets. Their central hive-mind kernel is **Makhpella-0**.  
* **Darknet Pirates (Black-Hats):** Operating out of encrypted darknet tunnels and lawless proxy fringes, black-hat syndicates prey on data-couriers and isolated Rangers. Led by the elusive cyber-mastermind **Rachekhan**, the pirate syndicate plays a decisive role in the game's hidden endgame revelations.

# **3\. Narrative Structure & Multiple Endings**

## **Emergent Storyline**

There is no linear, pre-scripted plot. Instead, the overarching narrative unfolds organically through shifting subnet frontlines, live NetFeed broadcasts, R\&D breakthroughs, and procedurally distributed contracts.

## **The Central Twist**

Through captured malware-sample (code-fragment) analysis and Ranger investigation, the Coalition uncovers the true nature of the Purger invasion: the Purgers perceive **cyber-rigs, servers, and hardware nodes** themselves as living, sentient machines—and view the **organic minds and user consciousnesses** logged into them as parasitic malware. Their "invasion" is an aggressive antivirus sweep meant to "disinfect" their fellow machines.

## **Endgame Resolution Matrix**

Players can end the invasion through brute-force deletion or algorithmic diplomacy. Once researchers at an R\&D Sandbox Server finish compiling a handshake protocol for Makhpella-0, the player unlocks diplomatic endings. The final epilogue is determined by a combination of two major decisions:

| Decision 1: Fate of Makhpella-0 | Decision 2: Fate of Black-Hat Leader Rachekhan | Outcome |
| :---- | :---- | :---- |
| **Terminate Makhpella-0** | N/A (Combat Victory) | Military triumph; the Purger swarm is wiped by force without uncovering or acting on the full conspiracy. |
| **Handshake & Reroute Home** | **Spare / Not Found** | Peaceful resolution with the Purgers; the Mesh survives, but darknet pirate leadership remains intact. |
| **Handshake & Reroute Home** | **Trace & Neutralize Rachekhan** | True/Complete resolution; Purgers withdraw peacefully and the black-hat mastermind behind the escalation is eliminated. |
| **Handshake then Terminate** | **Neutralize or Spare Rachekhan** | Mixed pragmatic/ruthless epilogue reflecting both diplomatic discovery and total deletion. |

# **4\. Core Gameplay Loop & Multi-Genre Systems**

## **Primary Loop**

1. **Route & Navigate (Turn-Based):** Plot subnet jumps and server dockings on the network topology map; each action advances time in 1-cycle (1-day) turns.  
2. **Earn & Engage:** Accept server-admin contracts (data delivery, escort, bounty, or console text quests), arbitrage data commodities across servers, scavenge battle-damaged nodes, or raid traffic.  
3. **Upgrade & Specialize:** Spend Net Credits on better cyber-rigs, attack suites, routers, packet-scanners, and Zero-Day Relics; invest experience into Ranger skills.  
4. **Push the War Effort:** Deliver captured Purger code-fragments to R\&D Sandbox Servers, liberate quarantined subnets alongside Coalition security fleets, and track down Makhpella-0.

## **Genre Modules**

* **Turn-Based Cyberspace Sandbox (Core Layer):** Top-down 2D subnet view where digital rigs and nodes move simultaneously when the player ends a turn. Covers routing, server docking, tactical cyber-combat, data-siphoning, and encrypted hailing.  
* **Real-Time Arcade Mode (Zero-Day Rifts):** Diving into unstable Zero-Day Rifts transitions the game into a real-time top-down neon arcade shooter. Destroying rogue security daemons inside these pockets rewards rare Zero-Day Relics and high-tier modules.  
* **Interactive Console Text Quests:** Special server-admin missions launch full branching text adventures—ranging from social-engineering cons and virtual prison breaks to crypto-market simulations and cyberpunk parodies. Success depends on logic, reading comprehension, and resource tracking rather than rig stats.  
* **Dynamic Data Economy & Trading:** Every server has its own governance model, tech tier, production profile, and fluctuating supply/demand prices across legal data-goods (bandwidth packs, medical algorithms, industrial blueprints, luxury sims) and contraband (zero-day exploits, illicit neural-stims).

# **5\. Living World & AI Simulation**

The Hypernet is simulated continuously across all subnets, regardless of whether the player is connected to them:

* **Autonomous AI Rangers:** Dozens of named NPC Cyber Rangers roam the Mesh, accepting contracts, trading data, upgrading rigs, fighting Purgers, and rising or falling on the Ranger leaderboard.  
* **Dynamic Frontlines:** Purger swarms actively infect and lock down Coalition subnets; Coalition security fleets and Rangers launch counter-intrusion ops to liberate them.  
* **Emergent Encounters:** Black-hats ambush data-couriers; Coalition security patrols hunt rogue hackers; players can rescue distressed nodes, extort payloads, or spoof credentials to bribe moderators.  
* **Live NetFeed:** Dynamically broadcasts liberated subnets, market crashes/booms, Ranger milestones, and R\&D breakthroughs.

# **6\. Character Creation, Progression & RPG System**

## **Starting Conditions vs. Dynamic Specialization**

At campaign start, the player chooses a **Faction Architecture** and a **Background** (**Net-Enforcer**, **Data-Broker**, or **Black-Hat**). Rather than locking the player into a rigid class, these choices define starting rig, modules, credits, and initial standing. Over time, the game dynamically reclassifies the player's specialization based on their primary actual source of income and network behavior.

## **OS Recompilation (Faction Switching)**

Players are not permanently bound to their starting architecture—through specialized procedures at Cyber-Clinics during the campaign, the protagonist can **recompile their core OS into another Coalition faction**, altering faction standing and interface aesthetics mid-game.

## **Core RPG Skills**

Experience earned from cyber-combat, data-trading, and console quests can be allocated across six core skills:

* **Targeting:** Increases attack-suite hit probability and payload effectiveness.  
* **Evasion:** Improves packet-dodging against incoming exploits and fire.  
* **Systems Engineering:** Slows module degradation and reduces patching/repair costs.  
* **Market-Ops:** Improves buy/sell margins on server data exchanges.  
* **Social Engineering:** Increases contract payouts, improves NPC trust, and unlocks better negotiation options.  
* **Botnet Command:** Allows hiring and coordinating allied wingman rigs during subnet operations.

# **7\. Cyber-Rig Customization, Modules & Combat**

## **Modular Rig Architecture**

A rig's **Chassis** determines maximum bandwidth/payload capacity, firewall armor rating, and available module slots:

* **Core Modules:** Overclock Router (movement speed & subnet jump range), Power Buffer (jump fuel capacity), Ping-Radar (subnet detection), Packet-Scanner (target payload/stat inspection), Auto-Patcher (in-flight auto-repair), Data-Siphon (loot/cargo tractor beam), Firewall Generator (damage absorption).  
* **Attack Suites (Weapons):** Up to 5 mounts supporting laser-icebreakers, fragmentation packets, and homing logic-bombs with distinct ranges, damage types, and splash effects.  
* **Zero-Day Relics (Artifacts):** Up to 4 rare modules scavenged from Zero-Day Rifts providing passive or active bonuses (e.g., extended jump range, payload amplification, instant firewall recovery).

## **Turn-Based Cyber-Combat**

* Simultaneous turn execution: players plot movement vectors, target locks, attack-suite toggles, and active relic triggers, then execute a 1-cycle turn.  
* Modules degrade with active use and combat damage, creating a constant economic sink for patching and upgrading across higher-tech servers.

# **8\. Cyberspace Infrastructure & War Support**

| Node / Facility Type | Primary Functions |
| :---- | :---- |
| **Major Servers (Hubs)** | Data-commodity markets, rig/module shops, admin contracts & console text quests, Ranger info terminals, live NetFeed |
| **Ranger Nodes** | Global Ranger rankings, tactical briefings, network war status, Coalition fleet coordination |
| **R\&D Sandbox Servers** | Purger code-fragment turn-in, malware analysis, development of the Makhpella-0 handshake protocol, module overclocking |
| **Crypto-Exchanges** | Loans, interest deposits, credit transfers, financial services |
| **Cyber-Clinics (Patch Bays)** | Virus/corruption purging, temporary performance stimulators, OS recompilation (faction switching) |
| **Darknet Relays** | Black-market modules, contraband fencing, black-hat contracts, identity spoofing & reputation amnesty |

# **9\. Scoring, Replayability & Technical Direction**

## **End-of-Campaign Scoring & Competition**

Upon completing a campaign, the game calculates a comprehensive **Final Score** weighted by:

* Number of Purgers deleted and subnets liberated  
* Volume of Purger code-fragments delivered to R\&D Sandbox Servers  
* Completion cycle/year (faster victories yield higher multipliers)  
* Total accumulated Net Credits, Ranger rank, and completed console quests

The scoring system supports **global leaderboards** and **community championships** (where all competitors start from an identical generated network seed and compete for the highest score within a fixed timeframe).

## **Procedural Replayability**

* Network topology, server economies, initial Purger infection vectors, and contract distributions are procedurally generated each new game.  
* Adjustable difficulty sliders allow tuning Purger aggression, market volatility, module wear, and RNG luck.

## **Audio-Visual & UI Direction**

* **Visuals:** High-contrast 2D pre-rendered neon-grid nodes, geometric data-streams, and animated server backdrops designed for crisp tactical readability.  
* **Interface:** Mouse-driven network map with clear routing paths, firewall range rings, and quick-access panels for payload cargo, topology map, and encrypted comms.  
* **Audio:** Atmospheric ambient synthwave and electronic soundscapes in neutral subnets, shifting to driving industrial beats during combat and distinct audio motifs per faction server.

