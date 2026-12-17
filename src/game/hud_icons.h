#pragma once

// Line icons for the HUD, drawn with the painter's lines, triangles and
// circles so they stay sharp at any size and need no atlas. Each one is laid
// out on a 16-unit square around its centre, in one colour, and reads at 14
// to 20 window units.

#include "sim/world.h"

#include <editor/draw2d.h>

#include <glm/glm.hpp>

#include <string>

namespace cr {

enum class Icon : uint8_t {
	// the Ranger's numbers
	Cycle, Credits, Hull, Hold, Wing, Rank, Score, Research, Debt, Fragment, Level, Menu,
	// who is in a subnet
	Daemon, Ranger, Swarm, BlackHat, Player,
	// servers and docked tabs
	Hub, Darknet, Clinic, RnD, RangerNode, Exchange, Market, Shop, Jobs, Rig, Trace, Bank, Tokens,
	// fittings and their numbers
	Laser, Frag, Bomb, Module, Relic, Chassis, Damage, Range, Accuracy, Speed, Firewall, Mounts, Slots,
	Splash, Homing, Wear, Energy, Core,
	// the state of a subnet and the war
	Clean, Infected, Quarantined, Liberated, Kill, Route, Jump, Rift, Warden, Info, Undock, Dock,
	// lost packets
	Packets,
	// Carrier rifts and the prototype lab
	Carrier, CarrierCore, Blueprint,
	// a corrupted rig
	Corruption,
	// battle handling: how fast a rig turns, how far off the nose a gun fires
	Turn, Arc,
	Count
};

/// Draws `icon` centred on `c`, `size` window units across.
void drawIcon(fx::Painter& p, Icon icon, glm::vec2 c, float size, const glm::vec4& color);

/// A circle's outline (the painter's own circle is filled).
void ring(fx::Painter& p, glm::vec2 c, float r, const glm::vec4& color, float width = 1.f);

/// A trade good's picture: its glyph in its own colour on a tinted tile, `size` across.
void drawGood(fx::Painter& p, Good g, glm::vec2 c, float size, bool dim = false);
/// The colour a good is drawn in.
glm::vec4 goodColor(Good g);
/// Raw salvage from lost packets, drawn like a good.
void drawSalvage(fx::Painter& p, Salvage s, glm::vec2 c, float size, bool dim = false);
glm::vec4 salvageColor(Salvage s);

/// An icon, then `text` beside it, in small type on a row `h` high from (x, y). Returns the x after it.
float chip(fx::Painter& p, float x, float y, float h, Icon icon, const std::string& text, const glm::vec4& iconColor,
	const glm::vec4& textColor);

/// How wide chip() draws.
float chipWidth(fx::Painter& p, float h, const std::string& text);

} // namespace cr
