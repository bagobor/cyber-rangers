#pragma once

// Stand-in meshes built in code: low-poly, flat-shaded shapes for the map
// until Blender models replace them. Every object has a body (lit by
// vsd-render) and a trim (emissive, drawn as neon by fxforge's Renderer3D).
// A .glb in data/models with the same name as a shape wins over the
// stand-in (see Meshes::load).

#include <core/assets.h>
#include <core/model.h>

#include <memory>
#include <string>

namespace cr {

struct Shape {
	std::shared_ptr<const fx::Model> body;
	std::shared_ptr<const fx::Model> trim;	///< may be null
};

struct Meshes {
	Shape platform;		///< a subnet's hex platform
	Shape deep;			///< the Deep Subnet's maw
	Shape hub, rangerNode, rnd, exchange, clinic, darknet;
	Shape rig;			///< the Pathfinder and the stand-in for any rig, nose along +X
	/// One shape a chassis (fitting.h's order: Courier, Pathfinder, Hauler,
	/// Bulwark, Wraith, Arbiter), from data/models/rig_<name>.glb.
	static constexpr int kChassisShapes = 7;
	Shape chassis[kChassisShapes];
	/// The shape for a rig on `chassis` (-1, no chassis: the plain rig).
	const Shape& rigShape(int chassis) const
	{
		return chassis >= 0 && chassis < kChassisShapes && this->chassis[chassis].body ? this->chassis[chassis] : rig;
	}
	Shape pirate;
	Shape swarm;
	/// One shape a Purger strain (world.h's Strain order: Swarm, Leech, Husk, Lancer,
	/// Hex, Brood, Cruiser, Bombarder), each drawn from how it fights;
	/// data/models/purger_<name>.glb, or the plain swarm where a file is missing.
	/// A Brood's mites have their own.
	static constexpr int kStrainShapes = 8;
	Shape strains[kStrainShapes];
	Shape mite;
	const Shape& purgerShape(int strain, bool isMite) const
	{
		if (isMite) return mite.body ? mite : swarm;
		return strain >= 0 && strain < kStrainShapes && strains[strain].body ? strains[strain] : swarm;
	}
	/// Rogue daemons in a Zero-Day Rift, about 0.12 across their middle
	Shape riftDrone, riftTurret, riftSentinel, riftWarden, riftCarrier;
	Shape wardenPrime;	///< the Purger hive kernel (the rift Warden until its own model exists)
	Shape datablock;	///< a lost packet adrift over a subnet, about 0.1 across
	Shape ring;			///< selection ring (trim only)
	Shape ground;		///< the dark floor under battles and rifts

	/// Builds the stand-ins, then loads data/models/<name>.glb where one exists.
	void load(fx::AssetCache& assets, const std::string& modelDir);
};

} // namespace cr
