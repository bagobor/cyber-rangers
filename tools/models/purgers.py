# Builds the Purger strain models in assets/models.blend and exports them to
# data/models. Run it inside Blender with that file open (the Blender MCP's
# execute_blender_code: exec(open(PATH).read())), then save the file.
#
# Each strain's shape follows how it fights, and reads from the battle's
# overhead camera:
#   swarm          the plain urchin of purge spikes (kept as it was, not built here)
#   purger_leech   a lamprey: a hooked sucker mouth ahead, a tapering ringed body
#   purger_husk    a squat shell of raised armour plates, its seams glowing
#   purger_lancer  a long needle: a lance ahead, swept fins behind, a charge line
#   purger_hex     a hexagonal core with a hex spike at each corner
#   purger_brood   a sac ringed with egg pods, a mite's nucleus glowing in each
#   purger_mite    a small tick: six legs and two mandibles
#   purger_cruiser a missile cruiser: a long armoured hull, a wedge prow, two
#                  missile pods whose launch tubes glow on top
#   purger_bombarder a squat mortar: a wide braced body, one fat barrel aimed up
#                  and ahead, its muzzle a ring of light from above
# Body parts use the dark purger_shell material, the neon parts (`_trim`) the
# white trim one, which the game tints with the strain's colour. Metres, Z up,
# noses along +X; the plain swarm is about 0.33 across.
#
# Set ONLY = ['purger_cruiser', ...] before exec() to build and export just those.
import bpy, os

exec(open(os.path.join(os.path.dirname(bpy.data.filepath), '..', 'tools', 'models', 'kit.py')).read())
SHELL = bpy.data.materials['purger_shell']


# --- leech: a lamprey, mouth first ---------------------------------------------
def leech(loc):
    st = [(-0.17, 0.012, 0.01), (-0.12, 0.03, 0.026), (-0.06, 0.046, 0.04), (0.0, 0.056, 0.048),
          (0.06, 0.058, 0.05), (0.11, 0.052, 0.046), (0.135, 0.044, 0.04)]
    b = bmesh.new()
    ring_body(b, st, 10)
    for k in range(6):  # hooks round the mouth, curling in
        a = 2 * math.pi * (k + 0.5) / 6
        rim = Vector((0.135, 0.04 * math.cos(a), 0.036 * math.sin(a)))
        cone(b, rim, rim + Vector((0.035, -0.02 * math.cos(a), -0.018 * math.sin(a))), 0.009, 0.0, 4)
    for s in (1, -1):  # tail filaments
        cone(b, (-0.16, 0.0, 0.0), (-0.24, 0.03 * s, 0.0), 0.008, 0.0, 4)
    finish('purger_leech', b, SHELL, loc)
    t = bmesh.new()
    torus(t, (0.137, 0, 0), (1, 0, 0), 0.036, 0.008, 16, 5)  # the sucker's rim
    for x, ry, rz in [(-0.06, 0.047, 0.041), (0.0, 0.057, 0.049), (0.06, 0.059, 0.051)]:  # body rings
        torus(t, (x, 0, 0), (1, 0, 0), (ry + rz) / 2, 0.005, 14, 4)
    finish('purger_leech_trim', t, TRIM, loc)


# --- husk: armour plates, glowing seams -----------------------------------------
def husk(loc):
    b = bmesh.new()
    sphere(b, (0, 0, 0), 0.15, (1, 1, 0.78), 1)
    plates = list(b.faces)
    r = bmesh.ops.inset_individual(b, faces=plates, thickness=0.012, depth=0.0)
    ext = bmesh.ops.extrude_discrete_faces(b, faces=plates)
    for f in ext['faces']:
        n = f.normal.copy()
        for v in f.verts:
            v.co += n * 0.028
    bmesh.ops.delete(b, geom=r['faces'], context='FACES_ONLY')  # the seams show the core below
    for x in (-1, 1):  # blunt studs fore and aft
        cone(b, (0.13 * x, 0, 0), (0.19 * x, 0, 0), 0.03, 0.012, 6)
    finish('purger_husk', b, SHELL, loc)
    t = bmesh.new()
    sphere(t, (0, 0, 0), 0.152, (1, 1, 0.78), 1)  # the glowing core under the plates
    finish('purger_husk_trim', t, TRIM, loc)


# --- lancer: a needle with a lance ----------------------------------------------
def lancer(loc):
    b = bmesh.new()
    ring_body(b, [(-0.16, 0.01, 0.008), (-0.1, 0.04, 0.03), (-0.02, 0.05, 0.036), (0.06, 0.03, 0.024),
                  (0.1, 0.016, 0.014)], 6)
    cone(b, (0.1, 0, 0), (0.3, 0, 0), 0.012, 0.0, 6)  # the lance
    for a in (90, 210, 330):  # swept fins
        d = Vector((0, math.cos(math.radians(a)), math.sin(math.radians(a))))
        v = [b.verts.new(p) for p in (Vector((-0.04, 0, 0)) + d * 0.03, Vector((-0.16, 0, 0)) + d * 0.02,
                                       Vector((-0.2, 0, 0)) + d * 0.1)]
        b.faces.new(v)
    finish('purger_lancer', b, SHELL, loc)
    t = bmesh.new()
    for i in range(7):  # the charge line along the top
        x = -0.11 + i * 0.03
        h = 0.036 * (1 - abs(x + 0.02) / 0.16) + 0.006
        bmesh.ops.create_cube(t, size=1, matrix=Matrix.Translation((x, 0, max(0.012, h))) @ Matrix.Diagonal((0.022, 0.016, 0.008, 1)))
    for a in (90, 210, 330):  # the fins' leading edges
        d = Vector((0, math.cos(math.radians(a)), math.sin(math.radians(a))))
        cone(t, Vector((-0.04, 0, 0)) + d * 0.03, Vector((-0.2, 0, 0)) + d * 0.1, 0.006, 0.004, 4)
    torus(t, (0.11, 0, 0), (1, 0, 0), 0.018, 0.005, 12, 4)  # the emitter round the lance's base
    sphere(t, (0.272, 0, 0), 0.01, (2.4, 1, 1), 1)  # the tip, sheathing the lance's point
    finish('purger_lancer_trim', t, TRIM, loc)


# --- hex: a hexagon with a spike at each corner ---------------------------------
def hexa(loc):
    b = bmesh.new()
    bmesh.ops.create_cone(b, cap_ends=True, cap_tris=False, segments=6, radius1=0.085, radius2=0.085, depth=0.07)
    for k in range(6):
        a = 2 * math.pi * k / 6
        d = Vector((math.cos(a), math.sin(a), 0))
        cone(b, d * 0.07, d * 0.2, 0.026, 0.0, 3)
    for z in (1, -1):
        cone(b, (0, 0, 0.03 * z), (0, 0, 0.09 * z), 0.03, 0.0, 6)
    finish('purger_hex', b, SHELL, loc)
    t = bmesh.new()
    for z in (0.036, -0.036):  # hex outlines on both faces
        for k in range(6):
            a0, a1 = 2 * math.pi * k / 6, 2 * math.pi * (k + 1) / 6
            p0 = Vector((0.07 * math.cos(a0), 0.07 * math.sin(a0), z))
            p1 = Vector((0.07 * math.cos(a1), 0.07 * math.sin(a1), z))
            m = (p0 + p1) / 2
            bmesh.ops.create_cube(t, size=1, matrix=Matrix.Translation(m) @ Matrix.Rotation((a0 + a1) / 2 + math.pi / 2, 4, 'Z')
                                  @ Matrix.Diagonal((0.072, 0.008, 0.004, 1)))
    for k in range(6):  # a line along each spike's top edge
        a = 2 * math.pi * k / 6
        cone(t, Vector((math.cos(a), math.sin(a), 0)) * 0.085 + Vector((0, 0, 0.012)),
             Vector((math.cos(a), math.sin(a), 0)) * 0.17 + Vector((0, 0, 0.002)), 0.005, 0.0, 4)
    finish('purger_hex_trim', t, TRIM, loc)


# --- brood: a sac of egg pods ---------------------------------------------------
def brood(loc):
    b = bmesh.new()
    sphere(b, (0, 0, 0), 0.105, (1, 1, 0.85), 2)
    pods = []
    for k in range(6):
        a = 2 * math.pi * k / 6
        pods.append(Vector((0.1 * math.cos(a), 0.1 * math.sin(a), -0.01 + 0.03 * (k % 2))))
    pods.append(Vector((0, 0, 0.1)))
    for p in pods:
        sphere(b, p, 0.045, (1, 1, 1), 1)
    finish('purger_brood', b, SHELL, loc)
    t = bmesh.new()
    for p in pods:  # a nucleus in each pod, at its outer face
        d = p.normalized()
        sphere(t, p + d * 0.036, 0.016, (1, 1, 1), 1)
    torus(t, (0, 0, 0.088), (0, 0, 1), 0.06, 0.006, 16, 4)  # the compile port round the top pod
    finish('purger_brood_trim', t, TRIM, loc)


# --- mite: a tick --------------------------------------------------------------
def mite(loc):
    b = bmesh.new()
    sphere(b, (0, 0, 0), 0.055, (1.2, 0.9, 0.6), 1)
    for side in (1, -1):
        for k, x in enumerate((0.03, 0.0, -0.03)):
            knee = Vector((x + 0.01 * (1 - k), 0.08 * side, 0.025))
            cone(b, (x, 0.035 * side, 0), knee, 0.008, 0.005, 4)
            cone(b, knee, knee + Vector((0.012 * (1 - k), 0.04 * side, -0.05)), 0.005, 0.0, 4)
        cone(b, (0.05, 0.015 * side, 0), (0.1, 0.03 * side, -0.005), 0.009, 0.0, 4)  # mandibles
    finish('purger_mite', b, SHELL, loc)
    t = bmesh.new()
    torus(t, (0, 0, 0.026), (0, 0, 1), 0.03, 0.006, 12, 4)
    finish('purger_mite_trim', t, TRIM, loc)


# --- cruiser: a missile cruiser ----------------------------------------------------
def cruiser(loc):
    b = bmesh.new()
    # the hull: a long armoured box, a wedge prow ahead, an engine block behind
    hull(b, [(0.24, 0, 0.012), (0.16, 0.05, 0.03), (0.16, -0.05, 0.03), (0.16, 0.055, -0.02), (0.16, -0.055, -0.02),
             (-0.14, 0.06, 0.035), (-0.14, -0.06, 0.035), (-0.14, 0.065, -0.025), (-0.14, -0.065, -0.025),
             (-0.2, 0.045, 0.02), (-0.2, -0.045, 0.02), (-0.2, 0.045, -0.02), (-0.2, -0.045, -0.02)])
    hull(b, [(0.05, 0.02, 0.03), (0.05, -0.02, 0.03), (-0.1, 0.025, 0.03), (-0.1, -0.025, 0.03),  # the bridge spine
             (0.02, 0.014, 0.065), (0.02, -0.014, 0.065), (-0.08, 0.018, 0.07), (-0.08, -0.018, 0.07)])
    for s in (1, -1):  # the missile pods along the flanks
        bmesh.ops.create_cube(b, size=1, matrix=Matrix.Translation((-0.02, 0.095 * s, 0.01)) @ Matrix.Diagonal((0.2, 0.06, 0.045, 1)))
        cone(b, (-0.04, 0.06 * s, 0.0), (-0.04, 0.072 * s, 0.0), 0.02, 0.02, 6)  # the pylon
    finish('purger_cruiser', b, SHELL, loc)
    t = bmesh.new()
    for s in (1, -1):  # launch tubes, two rows of four on each pod's top
        for i in range(4):
            for j in (-1, 1):
                x, y = -0.095 + 0.05 * i, 0.095 * s + 0.014 * j
                bmesh.ops.create_cube(t, size=1, matrix=Matrix.Translation((x, y, 0.034)) @ Matrix.Diagonal((0.026, 0.018, 0.004, 1)))
    line(t, (0.235, 0, 0.016), (0.07, 0, 0.034), 0.005)  # the prow's keel line
    for s in (1, -1):
        sphere(t, (-0.205, 0.028 * s, 0.0), 0.016, (0.6, 1, 1), 1)  # the drives
    torus(t, (-0.03, 0, 0.07), (0, 0, 1), 0.02, 0.004, 12, 4)  # the bridge's sensor ring
    finish('purger_cruiser_trim', t, TRIM, loc)


# --- bombarder: a squat mortar ----------------------------------------------------
def bombarder(loc):
    b = bmesh.new()
    sphere(b, (0, 0, 0), 0.12, (1.15, 1, 0.55), 2)  # the low, wide body
    for k in range(4):  # four braces splayed to the corners
        a = math.pi / 4 + k * math.pi / 2
        d = Vector((math.cos(a), math.sin(a), 0))
        knee = d * 0.17 + Vector((0, 0, 0.01))
        cone(b, d * 0.08, knee, 0.022, 0.016, 5)
        cone(b, knee, d * 0.22 + Vector((0, 0, -0.05)), 0.016, 0.006, 5)
    # the barrel: a fat tube on a turret ring, aimed up and ahead
    cone(b, (0, 0, 0.04), (0, 0, 0.075), 0.07, 0.065, 10)
    cone(b, (0.0, 0, 0.06), (0.07, 0, 0.19), 0.045, 0.04, 10)
    finish('purger_bombarder', b, SHELL, loc)
    t = bmesh.new()
    torus(t, (0.07, 0, 0.19), (0.07, 0, 0.13), 0.04, 0.007, 16, 4)  # the muzzle
    torus(t, (0.035, 0, 0.125), (0.07, 0, 0.13), 0.047, 0.004, 16, 4)  # a band round the barrel
    torus(t, (0, 0, 0.06), (0, 0, 1), 0.075, 0.005, 20, 4)  # the turret ring
    for k in range(4):  # a lamp at each brace's foot
        a = math.pi / 4 + k * math.pi / 2
        sphere(t, Vector((math.cos(a), math.sin(a), 0)) * 0.215 + Vector((0, 0, -0.045)), 0.012, (1, 1, 1), 1)
    finish('purger_bombarder_trim', t, TRIM, loc)


ROW = -2.2
MODELS = [(leech, 'purger_leech'), (husk, 'purger_husk'), (lancer, 'purger_lancer'), (hexa, 'purger_hex'),
          (brood, 'purger_brood'), (mite, 'purger_mite'), (cruiser, 'purger_cruiser'), (bombarder, 'purger_bombarder')]
ONLY = globals().get('ONLY')
for i, (fn, name) in enumerate(MODELS):
    if not ONLY or name in ONLY:
        fn((0.6 + 0.6 * i, ROW, 0))


NAMES = [n + s for _, n in MODELS if not ONLY or n in ONLY for s in ('', '_trim')]

export(NAMES)
