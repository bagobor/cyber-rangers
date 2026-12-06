# Builds the seven chassis models in assets/models.blend and exports them to
# data/models. Run it inside Blender with that file open (the Blender MCP's
# execute_blender_code: exec(open(PATH).read())), then save the file.
#
# A rig in the Hypernet is a program's avatar, not a machine: dark faceted
# crystal, its edges traced in neon (the `_trim` parts, tinted per faction).
# Each chassis takes its shape from what it is for, and reads from the
# battle's overhead camera:
#   rig_courier   a crystal arrowhead towing a data packet (a cube) on a short spine
#   rig           the Pathfinder: a long scout crystal, delta fins, a scanner ring on top
#   rig_hauler    four hexagonal storage cells in a honeycomb behind a small cab
#   rig_bulwark   a heavy wedge whose top deck is the firewall's honeycomb, a ram prow
#                 and four gun nubs on its shoulders
#   rig_wraith    a flat wing split into three glitched chevrons, offset from each
#                 other, traced only in broken dashes
#   rig_arbiter   a kernel crystal on a long spine with forward prongs, a halo and
#                 five turrets: the flagship
#   rig_leviathan the prototype dreadnought: a long armoured keel between two
#                 outrigger hulls, six turrets on the outriggers, a raised command
#                 crystal and a split stern of two engine blocks
# Metres, Z up, nose along +X; sizes run from 0.34 long (Courier) to 0.52 (Leviathan).
import bpy, os, math
from mathutils import Vector, Matrix

exec(open(os.path.join(os.path.dirname(bpy.data.filepath), '..', 'tools', 'models', 'kit.py')).read())

CORE = material('rig_core', (0.06, 0.08, 0.12), 0.3, 0.4)		# the dark crystal
FACET = material('rig_facet', (0.17, 0.22, 0.3), 0.35, 0.3)		# lighter facets that show the form
PLATE = material('rig_plate', (0.32, 0.4, 0.52), 0.4, 0.2)		# a few pale plates
MATS = [CORE, FACET, PLATE]
C, F, P = 0, 1, 2

W = 0.0035	# neon line half-width


def lift(points, centre, d=0.003):
    """Points pushed out from a solid's centre, so a line on its surface shows."""
    c = Vector(centre)
    return [Vector(p) + (Vector(p) - c).normalized() * d for p in points]


def trace(t, pts, closed=False, w=W):
    pts = [Vector(p) for p in pts]
    for a, b in zip(pts, pts[1:] + (pts[:1] if closed else [])):
        line(t, a, b, w)


def hexagon(c, r, rot=0.0, z=0.0):
    return [Vector((c[0] + r * math.cos(rot + k * math.pi / 3), c[1] + r * math.sin(rot + k * math.pi / 3), z))
            for k in range(6)]


def prism(bm, base, top):
    hull(bm, list(base) + list(top))


# --- Courier: an arrowhead towing a packet ---------------------------------------
def courier(loc):
    b = bmesh.new()
    nose, lt, rt = Vector((0.17, 0, 0.005)), Vector((-0.01, 0.085, 0)), Vector((-0.01, -0.085, 0))
    top, bot, back = Vector((0.04, 0, 0.038)), Vector((0.04, 0, -0.02)), Vector((-0.02, 0, 0.012))
    painted(b, F, hull, [nose, lt, rt, top, bot, back])
    painted(b, C, hull, [(-0.06, 0.012, -0.004), (-0.06, -0.012, -0.004), (-0.06, 0, 0.018),
                         (0.0, 0.012, -0.004), (0.0, -0.012, -0.004), (0.0, 0, 0.018)])	# the spine
    s = 0.045	# the packet, a cube turned 45 degrees about its long axis
    cube = [Vector((x, s * math.cos(a), 0.012 + s * math.sin(a))) for x in (-0.165, -0.065)
            for a in (math.pi / 4 + k * math.pi / 2 for k in range(4))]
    painted(b, C, hull, cube)
    finish_multi('rig_courier', b, MATS, loc)
    t = bmesh.new()
    trace(t, lift([lt, nose, rt], (0.04, 0, 0.005)))
    trace(t, lift([nose, top, back], (0.04, 0, 0.005)))
    for x in (-0.165, -0.065):	# the packet's square rims
        trace(t, lift([p for p in cube if abs(p.x - x) < 1e-6], (-0.115, 0, 0.012), 0.004), True)
    trace(t, lift([cube[0], cube[4]], (-0.115, 0, 0.012), 0.004))	# its top edge
    finish('rig_courier_trim', t, TRIM, loc)


# --- Pathfinder: a scout crystal with a scanner ring -----------------------------
def pathfinder(loc):
    b = bmesh.new()
    ring = [Vector((0.0, 0.05 * math.cos(a), 0.035 * math.sin(a))) for a in (k * math.pi / 3 for k in range(6))]
    body = [Vector((0.18, 0, 0)), Vector((-0.16, 0, 0.004))] + ring
    painted(b, F, hull, body)
    for s in (1, -1):	# delta fins
        painted(b, C, hull, [(0.05, 0.03 * s, 0.006), (0.05, 0.03 * s, -0.006), (-0.12, 0.17 * s, 0.0),
                             (-0.13, 0.045 * s, 0.006), (-0.13, 0.045 * s, -0.006)])
    painted(b, P, hull, [Vector((-0.01, 0, 0.03)) + Vector((0.032 * math.cos(a), 0.032 * math.sin(a), 0)) for a in
                         (k * math.pi / 4 for k in range(8))] + [Vector((-0.01, 0, 0.055))])	# the scanner dome
    finish_multi('rig', b, MATS, loc)
    t = bmesh.new()
    torus(t, (-0.01, 0, 0.034), (0, 0, 1), 0.045, 0.005, 20, 4)	# the scanner ring
    for s in (1, -1):
        trace(t, [(0.05, 0.03 * s, 0.009), (-0.12, 0.17 * s, 0.004)])	# fin leading edges
    trace(t, [(0.17, 0, 0.006), (0.04, 0, 0.032)])	# the nose ridge
    trace(t, [(-0.06, 0, 0.026), (-0.15, 0, 0.008)])	# the tail ridge
    finish('rig_trim', t, TRIM, loc)


# --- Hauler: hex storage cells behind a cab --------------------------------------
HAUL_CELLS = [(0.025, 0.055), (0.025, -0.055), (-0.08, 0.055), (-0.08, -0.055)]


def hauler(loc):
    b = bmesh.new()
    for c in HAUL_CELLS:
        hx = hexagon(c, 0.06, 0.0, -0.015)
        painted(b, C, prism, hx, [p + Vector((0, 0, 0.065)) for p in hexagon(c, 0.052, 0.0, -0.015)])
    painted(b, F, hull, [(0.07, 0.04, -0.012), (0.07, -0.04, -0.012), (0.07, 0.035, 0.045), (0.07, -0.035, 0.045),
                         (0.19, 0.0, 0.0), (0.15, 0.0, 0.035)])	# the cab
    for s in (1, -1):	# engine pods
        painted(b, F, prism, hexagon((-0.165, 0.055 * s), 0.028, math.pi / 6, -0.005),
                [p + Vector((0, 0, 0.03)) for p in hexagon((-0.165, 0.055 * s), 0.028, math.pi / 6, -0.005)])
    finish_multi('rig_hauler', b, MATS, loc)
    t = bmesh.new()
    for c in HAUL_CELLS:	# hex rims on the cells' tops
        trace(t, hexagon(c, 0.047, 0.0, 0.052), True)
    trace(t, [(0.075, 0.032, 0.047), (0.152, 0.0, 0.037), (0.075, -0.032, 0.047)])	# the cab's window line
    for s in (1, -1):
        torus(t, (-0.18, 0.055 * s, 0.01), (1, 0, 0), 0.02, 0.004, 12, 4)	# engine glow
    finish('rig_hauler_trim', t, TRIM, loc)


# --- Bulwark: a firewall deck on a heavy wedge -----------------------------------
def bulwark(loc):
    b = bmesh.new()
    deck = 0.07
    painted(b, C, hull, [(0.12, 0.13, -0.02), (0.12, -0.13, -0.02), (-0.18, 0.12, -0.02), (-0.18, -0.12, -0.02),
                         (0.1, 0.12, deck), (0.1, -0.12, deck), (-0.17, 0.11, deck), (-0.17, -0.11, deck)])
    painted(b, F, hull, [(0.12, 0.13, -0.02), (0.12, -0.13, -0.02), (0.1, 0.12, deck), (0.1, -0.12, deck),
                         (0.2, 0.0, 0.0), (0.2, 0.0, 0.03)])	# the ram prow
    guns = [(0.02, 0.105), (0.02, -0.105), (-0.1, 0.1), (-0.1, -0.1)]
    for x, y in guns:
        painted(b, F, hull, [(x - 0.03, y + 0.02, deck), (x - 0.03, y - 0.02, deck), (x + 0.0, y + 0.02, deck + 0.025),
                             (x + 0.0, y - 0.02, deck + 0.025), (x + 0.07, y, deck + 0.012), (x - 0.03, y, deck + 0.03)])
    finish_multi('rig_bulwark', b, MATS, loc)
    t = bmesh.new()
    r = 0.034	# the firewall's honeycomb on the deck, between the guns
    for i, x in enumerate((-0.12, -0.069, -0.018, 0.033)):
        for j in range(-1, 2):
            y = (j + (0.5 if i % 2 else 0.0)) * r * math.sqrt(3)
            if abs(y) > 0.065:
                continue
            trace(t, hexagon((x, y), r * 0.88, math.pi / 6, deck + 0.002), True, 0.0032)
    trace(t, [(0.1, 0.12, deck + 0.003), (0.2, 0.0, 0.033), (0.1, -0.12, deck + 0.003)])	# the prow's edges
    for x, y in guns:
        line(t, (x + 0.06, y, deck + 0.013), (x + 0.075, y, deck + 0.012), 0.006)	# muzzles
    finish('rig_bulwark_trim', t, TRIM, loc)


# --- Wraith: a glitched wing -----------------------------------------------------
WRAITH = [	# chevrons: nose x, tip x, span, sideways glitch
    (0.19, 0.03, 0.12, 0.0),
    (0.07, -0.09, 0.165, 0.014),
    (-0.05, -0.2, 0.195, -0.011)]


def wraith(loc):
    b = bmesh.new()
    th = 0.009
    for nose, tip, span, dy in WRAITH:
        for s in (1, -1):
            arm = [(nose, dy, 0), (nose - 0.06, dy, 0), (tip, dy + span * s, 0), (tip + 0.035, dy + span * s, 0)]
            painted(b, F if s > 0 else C, hull, [(x, y, z + th) for x, y, z in arm] + [(x, y, z - th * 0.6) for x, y, z in arm])
    painted(b, C, hull, [(0.15, 0.0, 0.012), (-0.17, 0.0, 0.01), (-0.17, 0.0, -0.008), (0.15, 0.0, -0.006),
                         (0.0, 0.018, 0.0), (0.0, -0.018, 0.0)])	# the keel
    finish_multi('rig_wraith', b, MATS, loc)
    t = bmesh.new()
    for k, (nose, tip, span, dy) in enumerate(WRAITH):	# broken dashes along each chevron's edges
        for s in (1, -1):
            for a, z, w in ((Vector((nose, dy, th + 0.002)), Vector((tip + 0.035, dy + span * s, th + 0.002)), 0.0036),
                            (Vector((nose - 0.06, dy, th + 0.002)), Vector((tip, dy + span * s, th + 0.002)), 0.0026)):
                for i in range(5):
                    if (i + k) % 4 == 3:	# a dash missing here and there: the glitch
                        continue
                    line(t, a.lerp(z, i / 5 + 0.02), a.lerp(z, (i + 0.75) / 5), w)
    line(t, (0.15, 0, 0.014), (0.12, 0, 0.014), 0.005)	# the eye
    finish('rig_wraith_trim', t, TRIM, loc)


# --- Arbiter: the kernel flagship ------------------------------------------------
def arbiter(loc):
    b = bmesh.new()
    core = [(0.06, 0, 0.0), (-0.12, 0, 0.0), (-0.03, 0.085, 0.0), (-0.03, -0.085, 0.0), (-0.03, 0, 0.07), (-0.03, 0, -0.04)]
    painted(b, F, hull, core)
    spine = [Vector((0.24, 0, 0.004)), Vector((-0.24, 0, 0.004))] + \
        [Vector((0.0, 0.025 * math.cos(a), 0.004 + 0.02 * math.sin(a))) for a in (k * math.pi / 3 for k in range(6))]
    painted(b, C, hull, spine)
    for s in (1, -1):	# forward prongs
        painted(b, C, hull, [(0.03, 0.04 * s, 0.008), (0.03, 0.04 * s, -0.006), (0.03, 0.07 * s, 0.0),
                             (0.235, 0.075 * s, 0.002)])
    R = 0.15
    halo = []
    for k in range(4):	# struts out to the halo's turret nodes
        a = math.pi / 4 + k * math.pi / 2
        n = Vector((-0.03 + R * math.cos(a), R * math.sin(a), 0.0))
        halo.append(n)
        painted(b, C, hull, [(-0.03, 0.012 * math.sin(a), 0.006), (-0.03, -0.012 * math.sin(a), -0.004),
                             n + Vector((0, 0, 0.006)), n + Vector((0, 0, -0.006))])
    turrets = halo + [Vector((-0.03, 0, 0.07))]
    for n in turrets:	# five turrets, pyramids aimed forward
        painted(b, P, hull, [n + Vector((-0.02, 0.016, 0.004)), n + Vector((-0.02, -0.016, 0.004)),
                             n + Vector((0.03, 0, 0.012)), n + Vector((-0.012, 0, 0.03))])
    finish_multi('rig_arbiter', b, MATS, loc)
    t = bmesh.new()
    torus(t, (-0.03, 0, 0.0), (0, 0, 1), R, 0.0055, 32, 4)	# the halo
    eq = [Vector(p) for p in core[:4]]
    trace(t, lift([eq[0], eq[2], eq[1], eq[3]], (-0.03, 0, 0.01), 0.004), True)	# the kernel's girdle
    trace(t, lift([core[0], core[4], core[1]], (-0.03, 0, 0.01), 0.004))		# and its crest
    trace(t, [(0.24, 0, 0.008), (0.06, 0, 0.026)])	# the spine's line
    for s in (1, -1):
        trace(t, [(0.03, 0.07 * s, 0.003), (0.235, 0.075 * s, 0.004)])	# prong edges
    finish('rig_arbiter_trim', t, TRIM, loc)


# --- Leviathan: a keel between outriggers, six turrets ----------------------------
def leviathan(loc):
    b = bmesh.new()
    keel = [(0.26, 0, 0.006), (0.12, 0.045, 0.03), (0.12, -0.045, 0.03), (-0.2, 0.055, 0.04), (-0.2, -0.055, 0.04),
            (-0.24, 0.04, -0.005), (-0.24, -0.04, -0.005), (0.14, 0.03, -0.02), (0.14, -0.03, -0.02), (-0.06, 0, -0.04)]
    painted(b, F, hull, keel)
    cmd = [(0.04, 0.03, 0.035), (0.04, -0.03, 0.035), (-0.1, 0.04, 0.042), (-0.1, -0.04, 0.042), (-0.02, 0, 0.1),
           (-0.08, 0, 0.095)]
    painted(b, P, hull, cmd)	# the command crystal
    for s in (1, -1):
        painted(b, C, hull, [(0.16, 0.11 * s, 0.004), (-0.2, 0.125 * s, 0.014), (-0.2, 0.15 * s, 0.0),
                             (0.12, 0.14 * s, -0.004), (-0.18, 0.13 * s, -0.016), (0.1, 0.115 * s, -0.01)])	# outrigger
        for x in (0.06, -0.08):	# struts to the keel
            painted(b, C, hull, [(x, 0.04 * s, 0.012), (x - 0.03, 0.04 * s, 0.012), (x, 0.12 * s, 0.006),
                                 (x - 0.03, 0.12 * s, 0.006), (x - 0.015, 0.08 * s, -0.006)])
        for x in (0.1, -0.02, -0.14):	# three turrets an outrigger, aimed forward
            n = Vector((x, 0.13 * s, 0.012))
            painted(b, P, hull, [n + Vector((-0.02, 0.014, 0.0)), n + Vector((-0.02, -0.014, 0.0)),
                                 n + Vector((0.03, 0, 0.008)), n + Vector((-0.01, 0, 0.028))])
        painted(b, C, hull, [(-0.2, 0.012 * s, 0.03), (-0.2, 0.05 * s, 0.034), (-0.26, 0.015 * s, 0.024),
                             (-0.26, 0.048 * s, 0.026), (-0.23, 0.03 * s, -0.004)])	# engine blocks
    finish_multi('rig_leviathan', b, MATS, loc)
    t = bmesh.new()
    trace(t, lift([keel[0], keel[1], keel[3], keel[4], keel[2]], (-0.02, 0, 0.0), 0.004), True)	# the keel's deck
    trace(t, lift([cmd[0], cmd[4], cmd[5], cmd[2]], (-0.03, 0, 0.05), 0.004))	# the crystal's crest
    for s in (1, -1):
        trace(t, [(0.16, 0.112 * s, 0.01), (-0.2, 0.128 * s, 0.02)])	# outrigger spines
        trace(t, [(-0.262, 0.016 * s, 0.026), (-0.262, 0.047 * s, 0.028)], w=0.005)	# engine glow
    finish('rig_leviathan_trim', t, TRIM, loc)


BUILDERS = [(courier, 'rig_courier'), (pathfinder, 'rig'), (hauler, 'rig_hauler'), (bulwark, 'rig_bulwark'),
            (wraith, 'rig_wraith'), (arbiter, 'rig_arbiter'), (leviathan, 'rig_leviathan')]
for fn, name in BUILDERS:
    o = bpy.data.objects.get(name)
    fn(tuple(o.location) if o else (3.6, -1.2, 0.0))	# each keeps its place in the file

NAMES = [n + s for _, n in BUILDERS for s in ('', '_trim')]
export(NAMES)
