# Shared helpers for the model scripts in tools/models: bmesh primitives, an object
# per model in its own collection, and the glTF export the game reads. The scripts
# run inside Blender with assets/models.blend open and load this file first:
#   exec(open(os.path.join(os.path.dirname(bpy.data.filepath), '..', 'tools', 'models', 'kit.py')).read())
import bpy, bmesh, math, os
from mathutils import Vector, Matrix

ROOT = os.path.dirname(os.path.dirname(bpy.data.filepath))	# assets/models.blend's repository
OUT = os.path.join(ROOT, 'data', 'models')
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



def line(bm, p0, p1, w=0.004, segs=4):
    """A thin neon bar from p0 to p1."""
    cone(bm, p0, p1, w, w, segs)


def hull(bm, points):
    """A faceted solid: the convex hull of the points."""
    vs = [bm.verts.new(p) for p in points]
    r = bmesh.ops.convex_hull(bm, input=vs)
    bmesh.ops.delete(bm, geom=r['geom_interior'] + r['geom_unused'], context='VERTS')


def painted(bm, index, fn, *args, **kw):
    """Runs a builder and gives the faces it made material slot `index`."""
    before = set(bm.faces)
    fn(bm, *args, **kw)
    for f in bm.faces:
        if f not in before:
            f.material_index = index


def material(name, rgb, rough=0.45, metal=0.2):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*rgb, 1.0)
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    return m


def finish_multi(name, bm, mats, loc):
    """As finish(), with a material slot a material (faces carry their index)."""
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.get(name) or bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.clear()
    for m in mats:
        me.materials.append(m)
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


