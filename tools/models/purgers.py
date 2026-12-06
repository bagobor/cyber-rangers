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
# Body parts use the dark purger_shell material, the neon parts (`_trim`) the
# white trim one, which the game tints with the strain's colour. Metres, Z up,
# noses along +X; the plain swarm is about 0.33 across.
import bpy, bmesh, math
from mathutils import Vector, Matrix

OUT = '/Users/ps/dev/cyber-rangers/data/models'
SHELL = bpy.data.materials['purger_shell']
TRIM = bpy.data.materials['trim']


def align(z_dir, at):
    q = Vector((0, 0, 1)).rotation_difference(Vector(z_dir).normalized())
    return Matrix.Translation(Vector(at)) @ q.to_matrix().to_4x4()


def cone(bm, base, tip, r1, r2=0.0, segs=6):
    base, tip = Vector(base), Vector(tip)
    d = tip - base
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=r1, radius2=r2,
                          depth=d.length, matrix=align(d, base + d * 0.5))


def sphere(bm, c, r, sc=(1, 1, 1), subd=2):
    m = Matrix.Translation(Vector(c)) @ Matrix.Diagonal(Vector((sc[0], sc[1], sc[2], 1)))
    bmesh.ops.create_icosphere(bm, subdivisions=subd, radius=r, matrix=m)


def torus(bm, c, axis, R, r, segs=16, rsegs=6):
    m = align(axis, c)
    rings = []
    for i in range(segs):
        a = 2 * math.pi * i / segs
        rings.append([bm.verts.new(m @ Vector(((R + r * math.cos(b)) * math.cos(a), (R + r * math.cos(b)) * math.sin(a),
                                                 r * math.sin(b))))
                      for b in (2 * math.pi * j / rsegs for j in range(rsegs))])
    for i in range(segs):
        A, B = rings[i], rings[(i + 1) % segs]
        for j in range(rsegs):
            bm.faces.new((A[j], B[j], B[(j + 1) % rsegs], A[(j + 1) % rsegs]))


def finish(name, bm, mat, loc):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.get(name) or bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.clear()
    me.materials.append(mat)
    o = bpy.data.objects.get(name)
    if o is None:
        o = bpy.data.objects.new(name, me)
        col = bpy.data.collections.get(name) or bpy.data.collections.new(name)
        if col.name not in bpy.context.scene.collection.children:
            bpy.context.scene.collection.children.link(col)
        col.objects.link(o)
    o.data = me
    o.location = loc
    return o


def ring_body(bm, stations, sides=8):
    """A body of revolution about X: stations are (x, radius y, radius z)."""
    loops = []
    for x, ry, rz in stations:
        loops.append([bm.verts.new((x, ry * math.cos(2 * math.pi * k / sides), rz * math.sin(2 * math.pi * k / sides)))
                      for k in range(sides)])
    for A, B in zip(loops, loops[1:]):
        for k in range(sides):
            bm.faces.new((A[k], A[(k + 1) % sides], B[(k + 1) % sides], B[k]))
    bm.faces.new(list(reversed(loops[0])))
    bm.faces.new(loops[-1])
    return loops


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


ROW = -2.2
for i, (fn, name) in enumerate([(leech, 'purger_leech'), (husk, 'purger_husk'), (lancer, 'purger_lancer'),
                                (hexa, 'purger_hex'), (brood, 'purger_brood'), (mite, 'purger_mite')]):
    fn((0.6 + 0.6 * i, ROW, 0))


def export(names):
    for n in names:
        o = bpy.data.objects[n]
        loc = o.location.copy()
        o.location = (0, 0, 0)
        bpy.ops.object.select_all(action='DESELECT')
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.export_scene.gltf(filepath=f'{OUT}/{n}.glb', export_format='GLB', use_selection=True, export_yup=True,
                                  export_apply=True, export_animations=False)
        o.location = loc


NAMES = [n + s for n in ('purger_leech', 'purger_husk', 'purger_lancer', 'purger_hex', 'purger_brood', 'purger_mite')
         for s in ('', '_trim')]

export(NAMES)
