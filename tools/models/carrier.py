# Builds the Carrier daemon of the Carrier rifts (rift_carrier and its trim) in
# assets/models.blend and exports it to data/models. Run it inside Blender with
# that file open (the Blender MCP's execute_blender_code: exec(open(PATH).read())),
# then save the file.
#
# The Carrier is a mothership: a long armoured wedge with a launch bay cut into
# its stern, two hangar pods on its flanks, a bridge tower amidships carrying
# the shield emitter (a ring), and two gun prongs at the bow. It turns its bow
# at the rig. It uses the rift daemons' materials (daemon_shell, daemon_plate)
# and the shared neon trim, tinted per daemon by the game.
# Metres, Z up, bow along +X; about 0.38 long and 0.28 wide.
import bpy, os, math
from mathutils import Vector

exec(open(os.path.join(os.path.dirname(bpy.data.filepath), '..', 'tools', 'models', 'kit.py')).read())

SHELL = bpy.data.materials['daemon_shell']
PLATE = bpy.data.materials['daemon_plate']
S, P = 0, 1
W = 0.004	# neon line half-width


def trace(t, pts, closed=False, w=W):
    pts = [Vector(p) for p in pts]
    for a, b in zip(pts, pts[1:] + (pts[:1] if closed else [])):
        line(t, a, b, w)


def carrier(loc):
    b = bmesh.new()
    # the main hull: a flat wedge, wide at the stern, a keel underneath
    painted(b, S, hull, [(0.19, 0, 0.012), (0.1, 0.06, 0.03), (0.1, -0.06, 0.03), (-0.17, 0.085, 0.045),
                         (-0.17, -0.085, 0.045), (-0.19, 0.07, -0.01), (-0.19, -0.07, -0.01), (0.12, 0.04, -0.015),
                         (0.12, -0.04, -0.015), (-0.05, 0, -0.035)])
    for s in (1, -1):
        # hangar pods along the flanks, joined to the hull by a pylon
        painted(b, S, hull, [(0.06, 0.12 * s, 0.012), (-0.18, 0.125 * s, 0.018), (-0.18, 0.15 * s, 0.0),
                             (0.03, 0.14 * s, 0.0), (-0.16, 0.12 * s, -0.018), (0.02, 0.115 * s, -0.012)])
        painted(b, P, hull, [(-0.02, 0.07 * s, 0.03), (-0.1, 0.075 * s, 0.035), (-0.02, 0.12 * s, 0.012),
                             (-0.1, 0.125 * s, 0.014), (-0.06, 0.1 * s, 0.0)])
        # gun prongs at the bow
        painted(b, P, hull, [(0.08, 0.05 * s, 0.022), (0.08, 0.075 * s, 0.01), (0.07, 0.06 * s, 0.0),
                             (0.2, 0.06 * s, 0.012)])
    # the bridge tower amidships
    painted(b, P, hull, [(0.0, 0.025, 0.035), (0.0, -0.025, 0.035), (-0.08, 0.035, 0.04), (-0.08, -0.035, 0.04),
                         (-0.02, 0.018, 0.085), (-0.02, -0.018, 0.085), (-0.07, 0.022, 0.09), (-0.07, -0.022, 0.09)])
    # the emitter mast on the bridge
    painted(b, S, cone, (-0.045, 0, 0.085), (-0.045, 0, 0.12), 0.012, 0.004, 6)
    finish_multi('rift_carrier', b, [SHELL, PLATE], loc)

    t = bmesh.new()
    torus(t, (-0.045, 0, 0.112), (0, 0, 1), 0.05, 0.005, 28, 4)	# the shield emitter
    # the deck's outline
    trace(t, [(0.19, 0, 0.018), (0.1, 0.062, 0.035), (-0.17, 0.088, 0.05), (-0.17, -0.088, 0.05), (0.1, -0.062, 0.035)],
          True)
    # the launch bay: a glowing mouth in the stern
    trace(t, [(-0.193, 0.045, 0.028), (-0.193, -0.045, 0.028), (-0.193, -0.045, -0.002), (-0.193, 0.045, -0.002)],
          True, 0.005)
    for k in range(3):	# guide lights running into the bay
        x = -0.13 + 0.03 * k
        trace(t, [(x, 0.03, 0.052 - 0.002 * k), (x, -0.03, 0.052 - 0.002 * k)], w=0.003)
    for s in (1, -1):
        trace(t, [(0.06, 0.143 * s, 0.006), (-0.18, 0.153 * s, 0.004)])	# pod keels
        trace(t, [(-0.175, 0.125 * s, 0.022), (-0.175, 0.15 * s, 0.004)])	# pod hatches
        trace(t, [(0.08, 0.077 * s, 0.014), (0.2, 0.062 * s, 0.015)], w=0.003)	# prong edges
    finish('rift_carrier_trim', t, TRIM, loc)


o = bpy.data.objects.get('rift_carrier')
carrier(tuple(o.location) if o else (4.0, 4.0, 0.0))	# beside the Warden
export(['rift_carrier', 'rift_carrier_trim'])
