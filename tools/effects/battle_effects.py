# Builds the battle effects in data/effects with fxforge's fxtool, so no .fxeffect file is edited by hand.
# Usage: FXTOOL=/path/to/fxforge/build/fxtool python3 tools/effects/battle_effects.py data/effects
import json, subprocess, sys, os
F = os.environ.get('FXTOOL', 'fxtool')
OUT = sys.argv[1]

def curve(*keys):
    return {"keys": [[t, v, "linear"] for t, v in keys]}

def run(*args):
    r = subprocess.run([F, *args], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr); sys.exit(1)
    try:
        probs = json.loads(r.stdout).get('problems', [])
    except Exception:
        probs = []
    if any(pr.get('severity') == 'error' for pr in probs):
        print(r.stdout); sys.exit(1)

def effect(name, title, duration, tracks):
    path = os.path.join(OUT, name + '.fxeffect')
    if os.path.exists(path): os.remove(path)
    run('new', path, title)
    run('set', path, 'effect', 'effect.duration', json.dumps(duration), 'effect.loop', 'false')
    for tname, props in tracks:
        run('add', path, 'particles', tname)
        base = {'track.start': 0.0, 'track.end': duration, 'track.blend': 'additive', 'track.tint': [1, 1, 1, 1],
                'emitter.rate': 0.0, 'emitter.burstTime': 0.0, 'emitter.worldSpace': True, 'emitter.shape': 'point',
                'emitter.direction': 'shape', 'emitter.speedMin': 0.0, 'emitter.speedMax': 0.0, 'emitter.drag': 0.0,
                'emitter.orient': 'camera', 'emitter.stretch': 0.0, 'emitter.sizeRandom': 0.2}
        base.update(props)
        args = []
        for k, v in base.items():
            args += [k, json.dumps(v)]
        run('set', path, tname, *args)
    print('made', path)

W = lambda r, g, b, a: [r, g, b, a]

# a flash at the muzzle, white so the game tints it per weapon
effect('muzzle_flash', 'Muzzle flash', 0.3, [
    ('flash', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.12, 'emitter.lifeMax': 0.12, 'emitter.texture': 'glow',
               'emitter.sizeOverLife': curve((0, 0.55), (1, 0.9)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(1.6, 1.6, 1.6, 1)), (1, W(1, 1, 1, 0)))}),
    ('sparks', {'emitter.burstCount': 10, 'emitter.shape': 'sphere', 'emitter.radius': 0.03, 'emitter.lifeMin': 0.08,
                'emitter.lifeMax': 0.2, 'emitter.speedMin': 1.5, 'emitter.speedMax': 3.5, 'emitter.drag': 2.0,
                'emitter.texture': 'spark', 'emitter.orient': 'velocity', 'emitter.stretch': 0.06,
                'emitter.sizeOverLife': curve((0, 0.06), (1, 0.0)),
                'emitter.colorOverLife': curve((0, W(1.4, 1.4, 1.4, 1)), (1, W(1, 1, 1, 0)))}),
])

# the firewall takes the hit: a shell of light around the unit
effect('shield_flare', 'Firewall flare', 0.6, [
    ('shell', {'emitter.burstCount': 80, 'emitter.shape': 'sphere', 'emitter.radius': 0.6, 'emitter.emitFromSurface': True,
               'emitter.direction': 'outward', 'emitter.lifeMin': 0.25, 'emitter.lifeMax': 0.45, 'emitter.speedMin': 0.1,
               'emitter.speedMax': 0.35, 'emitter.texture': 'glow', 'emitter.sizeOverLife': curve((0, 0.16), (1, 0.04)),
               'emitter.colorOverLife': curve((0, W(0.5, 1.3, 1.5, 0.9)), (1, W(0.1, 0.5, 1, 0)))}),
    ('ring', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.35, 'emitter.lifeMax': 0.35, 'emitter.texture': 'ring',
              'emitter.sizeOverLife': curve((0, 0.8), (1, 1.6)), 'emitter.sizeRandom': 0.0,
              'emitter.colorOverLife': curve((0, W(0.6, 1.4, 1.6, 1)), (1, W(0.1, 0.6, 1, 0)))}),
    ('spot', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.2, 'emitter.lifeMax': 0.2, 'emitter.texture': 'glow',
              'emitter.sizeOverLife': curve((0, 0.6), (1, 0.3)), 'emitter.sizeRandom': 0.0,
              'emitter.colorOverLife': curve((0, W(0.7, 1.5, 1.7, 1)), (1, W(0.2, 0.7, 1, 0)))}),
])

# the hull takes it: a hot flash, sparks that fall, debris and a puff of smoke
effect('hull_hit', 'Hull hit', 1.0, [
    ('flash', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.15, 'emitter.lifeMax': 0.15, 'emitter.texture': 'glow',
               'emitter.sizeOverLife': curve((0, 0.5), (1, 0.8)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(1.8, 1.4, 0.9, 1)), (1, W(1, 0.4, 0.1, 0)))}),
    ('sparks', {'emitter.burstCount': 32, 'emitter.shape': 'sphere', 'emitter.radius': 0.05, 'emitter.lifeMin': 0.2,
                'emitter.lifeMax': 0.55, 'emitter.speedMin': 1.5, 'emitter.speedMax': 4.0, 'emitter.gravity': [0, -4, 0],
                'emitter.drag': 1.0, 'emitter.texture': 'spark', 'emitter.orient': 'velocity', 'emitter.stretch': 0.05,
                'emitter.sizeOverLife': curve((0, 0.07), (1, 0.0)),
                'emitter.colorOverLife': curve((0, W(1.6, 1.4, 1, 1)), (0.5, W(1.4, 0.6, 0.15, 1)), (1, W(0.6, 0.1, 0, 0)))}),
    ('debris', {'track.blend': 'alpha', 'emitter.burstCount': 8, 'emitter.shape': 'sphere', 'emitter.radius': 0.05,
                'emitter.lifeMin': 0.5, 'emitter.lifeMax': 0.9, 'emitter.speedMin': 0.8, 'emitter.speedMax': 2.0,
                'emitter.gravity': [0, -3, 0], 'emitter.spinMin': -400.0, 'emitter.spinMax': 400.0, 'emitter.texture': 'shard',
                'emitter.sizeOverLife': curve((0, 0.09), (1, 0.05)),
                'emitter.colorOverLife': curve((0, W(0.45, 0.42, 0.4, 1)), (1, W(0.2, 0.18, 0.16, 0)))}),
    ('smoke', {'track.blend': 'alpha', 'emitter.burstCount': 5, 'emitter.shape': 'sphere', 'emitter.radius': 0.08,
               'emitter.lifeMin': 0.6, 'emitter.lifeMax': 0.95, 'emitter.speedMin': 0.1, 'emitter.speedMax': 0.35,
               'emitter.gravity': [0, 0.4, 0], 'emitter.texture': 'billow', 'emitter.sizeOverLife': curve((0, 0.2), (1, 0.55)),
               'emitter.colorOverLife': curve((0, W(0.25, 0.22, 0.2, 0.55)), (1, W(0.1, 0.1, 0.1, 0)))}),
])

# a fragmentation packet bursts: a flat ring of fire and shrapnel
effect('frag_burst', 'Frag burst', 0.8, [
    ('flash', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.18, 'emitter.lifeMax': 0.18, 'emitter.texture': 'glow',
               'emitter.sizeOverLife': curve((0, 0.7), (1, 1.1)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(1.8, 1.5, 0.7, 1)), (1, W(1, 0.4, 0, 0)))}),
    ('wave', {'emitter.burstCount': 64, 'emitter.shape': 'ring', 'emitter.radius': 0.05, 'emitter.direction': 'outward',
              'emitter.lifeMin': 0.3, 'emitter.lifeMax': 0.4, 'emitter.speedMin': 2.4, 'emitter.speedMax': 2.7, 'emitter.drag': 2.5,
              'emitter.texture': 'glow', 'emitter.orient': 'horizontal', 'emitter.sizeOverLife': curve((0, 0.12), (1, 0.22)),
              'emitter.colorOverLife': curve((0, W(1.5, 1.0, 0.3, 0.9)), (1, W(1, 0.2, 0, 0)))}),
    ('shrapnel', {'emitter.burstCount': 40, 'emitter.shape': 'sphere', 'emitter.radius': 0.05, 'emitter.lifeMin': 0.2,
                  'emitter.lifeMax': 0.45, 'emitter.speedMin': 2.0, 'emitter.speedMax': 5.0, 'emitter.drag': 1.5,
                  'emitter.texture': 'spark', 'emitter.orient': 'velocity', 'emitter.stretch': 0.04,
                  'emitter.sizeOverLife': curve((0, 0.05), (1, 0.0)),
                  'emitter.colorOverLife': curve((0, W(1.6, 1.3, 0.6, 1)), (1, W(1, 0.3, 0, 0)))}),
])

# a logic-bomb goes off: a violet core, a shock ring and drifting motes
effect('logic_blast', 'Logic blast', 1.2, [
    ('core', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.3, 'emitter.lifeMax': 0.3, 'emitter.texture': 'glow',
              'emitter.sizeOverLife': curve((0, 1.0), (1, 1.7)), 'emitter.sizeRandom': 0.0,
              'emitter.colorOverLife': curve((0, W(1.8, 1.5, 2.0, 1)), (1, W(0.6, 0.2, 1, 0)))}),
    ('shock', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.5, 'emitter.lifeMax': 0.5, 'emitter.texture': 'ring',
               'emitter.orient': 'horizontal', 'emitter.sizeOverLife': curve((0, 0.4), (1, 3.2)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(1.3, 0.8, 1.6, 1)), (1, W(0.4, 0.1, 1, 0)))}),
    ('sparks', {'emitter.burstCount': 60, 'emitter.shape': 'sphere', 'emitter.radius': 0.08, 'emitter.lifeMin': 0.3,
                'emitter.lifeMax': 0.7, 'emitter.speedMin': 1.5, 'emitter.speedMax': 4.5, 'emitter.drag': 2.0,
                'emitter.texture': 'spark', 'emitter.orient': 'velocity', 'emitter.stretch': 0.05,
                'emitter.sizeOverLife': curve((0, 0.07), (1, 0.0)),
                'emitter.colorOverLife': curve((0, W(1.5, 1.2, 1.6, 1)), (1, W(0.5, 0.2, 1, 0)))}),
    ('motes', {'emitter.burstCount': 26, 'emitter.shape': 'sphere', 'emitter.radius': 0.3, 'emitter.lifeMin': 0.6,
               'emitter.lifeMax': 1.1, 'emitter.speedMin': 0.3, 'emitter.speedMax': 0.8, 'emitter.turbulence': 2.0,
               'emitter.texture': 'glow', 'emitter.sizeOverLife': curve((0, 0.08), (1, 0.0)),
               'emitter.colorOverLife': curve((0, W(1.0, 0.6, 1.4, 1)), (1, W(0.3, 0.1, 0.8, 0)))}),
])

# a Purger spike lands: red glitch shards that tumble and flicker
effect('corrupt_hit', 'Corruption hit', 0.8, [
    ('flash', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.12, 'emitter.lifeMax': 0.12, 'emitter.texture': 'glow',
               'emitter.sizeOverLife': curve((0, 0.55), (1, 0.7)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(1.8, 0.6, 0.6, 1)), (1, W(1, 0, 0.2, 0)))}),
    ('shards', {'emitter.burstCount': 18, 'emitter.shape': 'sphere', 'emitter.radius': 0.1, 'emitter.lifeMin': 0.3,
                'emitter.lifeMax': 0.65, 'emitter.speedMin': 0.5, 'emitter.speedMax': 1.8, 'emitter.turbulence': 3.0,
                'emitter.spinMin': -600.0, 'emitter.spinMax': 600.0, 'emitter.texture': 'shard',
                'emitter.sizeOverLife': curve((0, 0.11), (1, 0.03)),
                'emitter.colorOverLife': curve((0, W(1.6, 0.4, 0.45, 1)), (1, W(0.6, 0, 0.2, 0)))}),
    ('sparks', {'emitter.burstCount': 20, 'emitter.shape': 'sphere', 'emitter.radius': 0.05, 'emitter.lifeMin': 0.15,
                'emitter.lifeMax': 0.35, 'emitter.speedMin': 1.0, 'emitter.speedMax': 3.0, 'emitter.drag': 1.0,
                'emitter.texture': 'spark', 'emitter.orient': 'velocity', 'emitter.stretch': 0.05,
                'emitter.sizeOverLife': curve((0, 0.06), (1, 0.0)),
                'emitter.colorOverLife': curve((0, W(1.6, 0.5, 0.5, 1)), (1, W(0.8, 0, 0.1, 0)))}),
])

# the Firewall Snapback relic refills a firewall: light rises and closes in
effect('snapback', 'Firewall snapback', 0.9, [
    ('rise', {'emitter.burstCount': 60, 'emitter.shape': 'ring', 'emitter.radius': 0.6, 'emitter.direction': 'up',
              'emitter.lifeMin': 0.5, 'emitter.lifeMax': 0.75, 'emitter.speedMin': 0.8, 'emitter.speedMax': 1.3,
              'emitter.texture': 'glow', 'emitter.sizeOverLife': curve((0, 0.1), (1, 0.0)),
              'emitter.colorOverLife': curve((0, W(0.5, 1.4, 1.6, 1)), (1, W(0.1, 0.6, 1, 0)))}),
    ('pulse', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.45, 'emitter.lifeMax': 0.45, 'emitter.texture': 'ring',
               'emitter.orient': 'horizontal', 'emitter.sizeOverLife': curve((0, 1.8), (1, 0.6)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(0.4, 1, 1, 0)), (0.3, W(0.6, 1.4, 1.6, 1)), (1, W(0.2, 0.8, 1, 0)))}),
])

# --- what each kind of damage looks like where it lands ---------------------
# Each hull hit has a bright core in its weapon's colour and one shape of its
# own, so a glance tells what hit: cyan slashes, violet arcs, an orange heat
# ring, a green hexagon. The game plays these a little larger than the rest.

# an icebreaker cuts the hull: a cyan core, slashes and code shards, leaking bits
effect('breach_hit', 'Breach hit', 0.8, [
    ('flash', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.22, 'emitter.lifeMax': 0.22, 'emitter.texture': 'glow',
               'emitter.sizeOverLife': curve((0, 0.9), (1, 0.6)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(1.5, 1.9, 2.0, 1)), (1, W(0.2, 0.8, 1, 0)))}),
    ('slashes', {'emitter.burstCount': 6, 'emitter.shape': 'sphere', 'emitter.radius': 0.04, 'emitter.lifeMin': 0.12,
                 'emitter.lifeMax': 0.2, 'emitter.speedMin': 5.0, 'emitter.speedMax': 7.0, 'emitter.drag': 4.0,
                 'emitter.texture': 'spark', 'emitter.orient': 'velocity', 'emitter.stretch': 0.12, 'emitter.sizeRandom': 0.0,
                 'emitter.sizeOverLife': curve((0, 0.1), (1, 0.04)),
                 'emitter.colorOverLife': curve((0, W(1.6, 2.0, 2.0, 1)), (1, W(0.2, 0.9, 1, 0)))}),
    ('shards', {'emitter.burstCount': 16, 'emitter.shape': 'sphere', 'emitter.radius': 0.08, 'emitter.lifeMin': 0.35,
                'emitter.lifeMax': 0.65, 'emitter.speedMin': 1.2, 'emitter.speedMax': 2.8, 'emitter.drag': 2.0,
                'emitter.spinMin': -500.0, 'emitter.spinMax': 500.0, 'emitter.texture': 'shard',
                'emitter.sizeOverLife': curve((0, 0.15), (1, 0.05)),
                'emitter.colorOverLife': curve((0, W(1.2, 1.8, 1.9, 1)), (1, W(0.1, 0.6, 1, 0)))}),
    ('bits', {'emitter.burstCount': 18, 'emitter.shape': 'sphere', 'emitter.radius': 0.2, 'emitter.lifeMin': 0.45,
              'emitter.lifeMax': 0.8, 'emitter.speedMin': 0.2, 'emitter.speedMax': 0.6, 'emitter.gravity': [0, 0.8, 0],
              'emitter.texture': 'dot', 'emitter.sizeOverLife': curve((0, 0.08), (1, 0.03)),
              'emitter.colorOverLife': curve((0, W(0.6, 1.6, 1.8, 1)), (0.5, W(0.2, 1.2, 1.4, 1)), (1, W(0, 0.5, 1, 0)))}),
])

# a logic-bomb fragment shorts the hull: violet arcs that crackle three times
effect('logic_hit', 'Logic hit', 0.9, [
    ('core', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.35, 'emitter.lifeMax': 0.35, 'emitter.texture': 'glow',
              'emitter.sizeOverLife': curve((0, 1.0), (1, 0.5)), 'emitter.sizeRandom': 0.0,
              'emitter.colorOverLife': curve((0, W(1.6, 1.1, 2.0, 1)), (1, W(0.4, 0.1, 0.9, 0)))}),
    ('arcs', {'emitter.burstCount': 14, 'emitter.burstInterval': 0.14, 'emitter.shape': 'sphere', 'emitter.radius': 0.35,
              'emitter.emitFromSurface': True, 'emitter.lifeMin': 0.07, 'emitter.lifeMax': 0.15, 'emitter.speedMin': 2.5,
              'emitter.speedMax': 4.5, 'emitter.turbulence': 8.0, 'emitter.texture': 'spark', 'emitter.orient': 'velocity',
              'emitter.stretch': 0.1, 'track.end': 0.45, 'emitter.sizeOverLife': curve((0, 0.1), (1, 0.05)),
              'emitter.colorOverLife': curve((0, W(1.8, 1.5, 2.0, 1)), (1, W(0.6, 0.2, 1, 0)))}),
    ('glitch', {'emitter.burstCount': 12, 'emitter.shape': 'sphere', 'emitter.radius': 0.25, 'emitter.lifeMin': 0.4,
                'emitter.lifeMax': 0.75, 'emitter.speedMin': 0.3, 'emitter.speedMax': 0.8, 'emitter.turbulence': 2.5,
                'emitter.texture': 'shard', 'emitter.orient': 'horizontal', 'emitter.spinMin': -200.0, 'emitter.spinMax': 200.0,
                'emitter.sizeOverLife': curve((0, 0.14), (1, 0.04)),
                'emitter.colorOverLife': curve((0, W(1.3, 0.8, 1.8, 1)), (1, W(0.4, 0.1, 0.8, 0)))}),
])

# a purge lance bores through: a white-hot core, molten drops and a heat ring
effect('lance_hit', 'Lance hit', 1.0, [
    ('core', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.3, 'emitter.lifeMax': 0.3, 'emitter.texture': 'glow',
              'emitter.sizeOverLife': curve((0, 1.0), (1, 0.5)), 'emitter.sizeRandom': 0.0,
              'emitter.colorOverLife': curve((0, W(2.0, 1.6, 1.1, 1)), (1, W(1, 0.3, 0.05, 0)))}),
    ('heat', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.45, 'emitter.lifeMax': 0.45, 'emitter.texture': 'ring',
              'emitter.orient': 'horizontal', 'emitter.sizeOverLife': curve((0, 0.4), (1, 1.6)), 'emitter.sizeRandom': 0.0,
              'emitter.colorOverLife': curve((0, W(1.8, 0.9, 0.3, 1)), (1, W(0.8, 0.2, 0, 0)))}),
    ('drops', {'emitter.burstCount': 24, 'emitter.shape': 'sphere', 'emitter.radius': 0.06, 'emitter.lifeMin': 0.4,
               'emitter.lifeMax': 0.85, 'emitter.speedMin': 0.8, 'emitter.speedMax': 2.6, 'emitter.gravity': [0, -6, 0],
               'emitter.drag': 0.6, 'emitter.texture': 'spark', 'emitter.orient': 'velocity', 'emitter.stretch': 0.04,
               'emitter.sizeOverLife': curve((0, 0.09), (1, 0.04)),
               'emitter.colorOverLife': curve((0, W(1.9, 1.3, 0.6, 1)), (0.6, W(1.4, 0.45, 0.08, 1)), (1, W(0.5, 0.08, 0, 0)))}),
    ('smoke', {'track.blend': 'alpha', 'emitter.burstCount': 4, 'emitter.shape': 'sphere', 'emitter.radius': 0.08,
               'emitter.lifeMin': 0.6, 'emitter.lifeMax': 0.95, 'emitter.speedMin': 0.1, 'emitter.speedMax': 0.3,
               'emitter.gravity': [0, 0.5, 0], 'emitter.texture': 'billow', 'emitter.sizeOverLife': curve((0, 0.2), (1, 0.55)),
               'emitter.colorOverLife': curve((0, W(0.3, 0.2, 0.15, 0.5)), (1, W(0.1, 0.08, 0.08, 0)))}),
])

# a hex spike lands: a green hexagon of glyphs closes on the hit, code eats inward
effect('hex_hit', 'Hex hit', 0.9, [
    ('flash', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.25, 'emitter.lifeMax': 0.25, 'emitter.texture': 'glow',
               'emitter.sizeOverLife': curve((0, 0.9), (1, 0.5)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(1.3, 2.0, 0.8, 1)), (1, W(0.2, 1, 0.1, 0)))}),
    ('hexagon', {'emitter.burstCount': 6, 'emitter.shape': 'ring', 'emitter.radius': 0.7, 'emitter.direction': 'inward',
                 'emitter.lifeMin': 0.55, 'emitter.lifeMax': 0.55, 'emitter.speedMin': 1.0, 'emitter.speedMax': 1.0,
                 'emitter.texture': 'star', 'emitter.sizeRandom': 0.0, 'emitter.sizeOverLife': curve((0, 0.3), (1, 0.1)),
                 'emitter.colorOverLife': curve((0, W(1.0, 2.0, 0.6, 1)), (1, W(0.2, 1, 0.1, 0)))}),
    ('ring', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.5, 'emitter.lifeMax': 0.5, 'emitter.texture': 'ring',
              'emitter.orient': 'horizontal', 'emitter.sizeOverLife': curve((0, 1.5), (1, 0.4)), 'emitter.sizeRandom': 0.0,
              'emitter.colorOverLife': curve((0, W(0.6, 1.6, 0.4, 1)), (1, W(0.1, 0.8, 0.1, 0)))}),
    ('rot', {'emitter.burstCount': 26, 'emitter.shape': 'sphere', 'emitter.radius': 0.5, 'emitter.emitFromSurface': True,
             'emitter.direction': 'inward', 'emitter.lifeMin': 0.35, 'emitter.lifeMax': 0.6, 'emitter.speedMin': 0.5,
             'emitter.speedMax': 1.0, 'emitter.turbulence': 3.0, 'emitter.texture': 'shard', 'emitter.spinMin': -500.0,
             'emitter.spinMax': 500.0, 'emitter.sizeOverLife': curve((0, 0.12), (1, 0.03)),
             'emitter.colorOverLife': curve((0, W(0.8, 1.8, 0.5, 1)), (1, W(0.1, 0.6, 0.1, 0)))}),
])

# the last of a firewall gives way: the shell shatters and its pieces scatter
effect('firewall_break', 'Firewall break', 0.9, [
    ('shatter', {'emitter.burstCount': 36, 'emitter.shape': 'sphere', 'emitter.radius': 0.6, 'emitter.emitFromSurface': True,
                 'emitter.direction': 'outward', 'emitter.lifeMin': 0.45, 'emitter.lifeMax': 0.8, 'emitter.speedMin': 1.2,
                 'emitter.speedMax': 2.6, 'emitter.drag': 1.5, 'emitter.gravity': [0, -2, 0], 'emitter.texture': 'shard',
                 'emitter.spinMin': -700.0, 'emitter.spinMax': 700.0, 'emitter.sizeOverLife': curve((0, 0.14), (1, 0.05)),
                 'emitter.colorOverLife': curve((0, W(0.8, 1.6, 1.9, 1)), (0.5, W(0.3, 1.0, 1.4, 0.8)), (1, W(0.1, 0.4, 1, 0)))}),
    ('burst', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.35, 'emitter.lifeMax': 0.35, 'emitter.texture': 'ring',
               'emitter.sizeOverLife': curve((0, 1.2), (1, 2.6)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(1.0, 1.8, 2.0, 1)), (1, W(0.1, 0.5, 1, 0)))}),
    ('pop', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.15, 'emitter.lifeMax': 0.15, 'emitter.texture': 'glow',
             'emitter.sizeOverLife': curve((0, 1.3), (1, 1.6)), 'emitter.sizeRandom': 0.0,
             'emitter.colorOverLife': curve((0, W(0.8, 1.5, 1.8, 0.8)), (1, W(0.1, 0.5, 1, 0)))}),
])

# hex code eats a firewall from outside in: green motes crawl over the shell
effect('firewall_strip', 'Firewall strip', 0.8, [
    ('crawl', {'emitter.burstCount': 60, 'emitter.shape': 'sphere', 'emitter.radius': 0.62, 'emitter.emitFromSurface': True,
               'emitter.direction': 'inward', 'emitter.lifeMin': 0.4, 'emitter.lifeMax': 0.7, 'emitter.speedMin': 0.15,
               'emitter.speedMax': 0.35, 'emitter.turbulence': 1.5, 'emitter.texture': 'glow',
               'emitter.sizeOverLife': curve((0, 0.16), (1, 0.04)),
               'emitter.colorOverLife': curve((0, W(0.7, 1.9, 0.5, 1)), (0.5, W(0.3, 1.5, 1.0, 0.9)), (1, W(0.1, 0.6, 0.6, 0)))}),
    ('shell', {'emitter.burstCount': 1, 'emitter.lifeMin': 0.4, 'emitter.lifeMax': 0.4, 'emitter.texture': 'ring',
               'emitter.sizeOverLife': curve((0, 1.3), (1, 1.1)), 'emitter.sizeRandom': 0.0,
               'emitter.colorOverLife': curve((0, W(0.5, 1.6, 0.4, 0.9)), (1, W(0.1, 0.6, 0.2, 0)))}),
])

# a hit shorts a weapon or module: white-blue sparks crackle off the rig
effect('system_short', 'System short', 0.7, [
    ('crackle', {'emitter.collide': False, 'emitter.gravity': [0, 0, 0], 'emitter.burstCount': 12, 'emitter.burstInterval': 0.12, 'emitter.shape': 'sphere', 'emitter.radius': 0.3,
                 'emitter.lifeMin': 0.1, 'emitter.lifeMax': 0.2, 'emitter.speedMin': 1.5, 'emitter.speedMax': 3.0,
                 'emitter.turbulence': 6.0, 'emitter.texture': 'spark', 'emitter.orient': 'velocity', 'emitter.stretch': 0.15,
                 'track.end': 0.5, 'emitter.sizeOverLife': curve((0, 0.3), (1, 0.12)),
                 'emitter.colorOverLife': curve((0, W(2.0, 2.0, 2.0, 1)), (1, W(0.4, 0.7, 1.2, 0)))}),
    ('pop', {'emitter.collide': False, 'emitter.gravity': [0, 0, 0], 'emitter.burstCount': 1, 'emitter.texture': 'star', 'emitter.burstInterval': 0.12, 'emitter.lifeMin': 0.1, 'emitter.lifeMax': 0.1,
             'emitter.shape': 'sphere', 'emitter.radius': 0.25, 'track.end': 0.5,
             'emitter.sizeOverLife': curve((0, 1.4), (1, 0.8)), 'emitter.sizeRandom': 0.0,
             'emitter.colorOverLife': curve((0, W(1.8, 1.9, 2.0, 1)), (1, W(0.5, 0.7, 1.2, 0)))}),
])
