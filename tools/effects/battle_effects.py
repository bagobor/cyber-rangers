# Builds the battle effects in data/effects with fxforge's fxtool, so no .fxeffect file is edited by hand.
# Usage: FXTOOL=/path/to/fxforge/build/fxtool python3 tools/effects/battle_effects.py data/effects
import json, subprocess, sys, os
F = os.environ.get('FXTOOL', 'fxtool')
OUT = sys.argv[1]

def curve(*keys):
    return {"keys": [[t, v, "linear"] for t, v in keys]}

def run(*args, check=True):
    r = subprocess.run([F, *args], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr); sys.exit(1)
    try:
        probs = json.loads(r.stdout).get('problems', [])
    except Exception:
        probs = []
    if check and any(pr.get('severity') == 'error' for pr in probs):
        print(r.stdout); sys.exit(1)

def effect(name, title, duration, tracks):
    path = os.path.join(OUT, name + '.fxeffect')
    if os.path.exists(path): os.remove(path)
    run('new', path, title)
    run('set', path, 'effect', 'effect.duration', json.dumps(duration), 'effect.loop', 'false')
    for tname, props in tracks:
        if 'mesh.model' in props:	# a model played as it is, faded by the track's tint
            run('add', path, 'mesh', tname, check=False)	# no model yet: fxtool says so
            base = {'track.start': 0.0, 'track.end': duration, 'track.blend': 'additive', 'mesh.unlit': True}
            base.update(props)
            args = []
            for k, v in base.items():
                args += [k, json.dumps(v)]
            run('set', path, tname, *args)
            continue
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

# --- damage where it lands ---------------------------------------------------
# A hit costs a rig data, not metal: a faint blink, a few pixels and 0/1 glyphs
# that drift off and fade, scanline dashes that glitch for a frame or two. Each
# weapon keeps its colour and one trait of its own; the firewall is a honeycomb
# of hex cells. Kept small and short so a full round stays readable. The
# textures come from tools/effects/make_textures.py.

BITS, SCAN, HEX = 'textures/fx_bits.png', 'textures/fx_scan.png', 'textures/fx_hex.png'
DIGITAL = {'emitter.collide': False, 'emitter.gravity': [0, 0, 0], 'emitter.spinMin': 0.0, 'emitter.spinMax': 0.0}

def fade(rgb, a0=0.9, mid=None):
    r, g, b = rgb
    keys = [(0, W(r, g, b, a0))]
    if mid: keys.append((mid, W(r, g, b, a0 * 0.8)))
    keys.append((1, W(r * 0.5, g * 0.5, b * 0.5, 0)))
    return curve(*keys)

def blink(rgb, size=0.3, life=0.1, a=0.6):
    return ('blink', {'emitter.burstCount': 1, 'emitter.lifeMin': life, 'emitter.lifeMax': life, 'emitter.texture': 'glow',
                      'emitter.sizeOverLife': curve((0, size), (1, size * 0.6)), 'emitter.sizeRandom': 0.0,
                      'emitter.colorOverLife': fade(rgb, a), **DIGITAL})

def bits(rgb, count=7, speed=(0.3, 0.9), life=(0.3, 0.55), size=0.07, radius=0.12, name='bits', **more):
    p = {'emitter.burstCount': count, 'emitter.shape': 'sphere', 'emitter.radius': radius, 'emitter.lifeMin': life[0],
         'emitter.lifeMax': life[1], 'emitter.speedMin': speed[0], 'emitter.speedMax': speed[1], 'emitter.drag': 2.0,
         'emitter.texture': BITS, 'emitter.tilesX': 2, 'emitter.tilesY': 2, 'emitter.flipMode': 'random',
         'emitter.sizeRandom': 0.3, 'emitter.sizeOverLife': curve((0, size), (1, size * 0.6)),
         'emitter.colorOverLife': fade(rgb, 0.9, 0.6), **DIGITAL}
    p.update(more)
    return (name, p)

def scan(rgb, count=2, size=0.32, radius=0.15, every=0.08, until=0.24, a=0.75):
    return ('scan', {'emitter.burstCount': count, 'emitter.burstInterval': every, 'track.end': until,
                     'emitter.shape': 'sphere', 'emitter.radius': radius, 'emitter.lifeMin': 0.06, 'emitter.lifeMax': 0.1,
                     'emitter.texture': SCAN, 'emitter.tilesX': 2, 'emitter.tilesY': 2, 'emitter.flipMode': 'random',
                     'emitter.orient': 'vertical',	# upright sprites take no random spin: the dashes stay level
                     'emitter.sizeRandom': 0.25, 'emitter.sizeOverLife': curve((0, size), (1, size)),
                     'emitter.colorOverLife': fade(rgb, a), **DIGITAL})

def cells(rgb, count, direction='outward', speed=(0.05, 0.1), life=(0.25, 0.4), size=0.16, a=0.7, to=None, **more):
    color = fade(rgb, a) if to is None else curve((0, W(*rgb, a)), (1, W(*to, 0)))
    p = {'emitter.burstCount': count, 'emitter.shape': 'sphere', 'emitter.radius': 0.5, 'emitter.emitFromSurface': True,
         'emitter.direction': direction, 'emitter.lifeMin': life[0], 'emitter.lifeMax': life[1],
         'emitter.speedMin': speed[0], 'emitter.speedMax': speed[1], 'emitter.texture': HEX, 'emitter.sizeRandom': 0.15,
         'emitter.sizeOverLife': curve((0, size), (1, size * 0.7)), 'emitter.colorOverLife': color, **DIGITAL}
    p.update(more)
    return ('cells', p)

CYAN, AMBER, VIOLET = (0.35, 0.95, 1.0), (1.0, 0.7, 0.25), (0.75, 0.45, 1.0)
RED, ORANGE, GREEN = (1.0, 0.22, 0.3), (1.0, 0.5, 0.18), (0.55, 1.0, 0.3)
SHELL, SHORT = (0.4, 0.85, 1.0), (0.8, 0.9, 1.0)

# an icebreaker cuts the hull: cyan pixels leak out, a scanline glitches
effect('breach_hit', 'Breach hit', 0.6, [blink(CYAN), bits(CYAN), scan(CYAN)])

# a frag packet's shrapnel: amber pixels thrown wider and faster, no glitch
effect('hull_hit', 'Hull hit', 0.6, [blink(AMBER, 0.35), bits(AMBER, 10, (0.8, 1.8), (0.25, 0.45))])

# a logic-bomb fragment: violet glyphs blink out twice
effect('logic_hit', 'Logic hit', 0.6, [blink(VIOLET), bits(VIOLET, 5, (0.2, 0.6), (0.18, 0.3), **{'emitter.burstInterval': 0.15, 'track.end': 0.3}),
                                       scan(VIOLET, 1)])

# a Purger spike: red pixels that jitter as the corruption takes, two glitches
effect('corrupt_hit', 'Corruption hit', 0.6, [blink(RED), bits(RED, 8, (0.2, 0.7), **{'emitter.turbulence': 2.5}),
                                              scan(RED, 2, until=0.32)])

# a purge lance: a brighter blink and a long burn of scanlines across the hit
effect('lance_hit', 'Lance hit', 0.6, [blink(ORANGE, 0.4, 0.14, 0.75), bits(ORANGE, 6),
                                       scan(ORANGE, 3, size=0.5, radius=0.1, until=0.3, a=0.85)])

# a hex spike: green hex cells close on the hit, green pixels with them
effect('hex_hit', 'Hex hit', 0.6, [blink(GREEN), bits(GREEN, 5),
                                   cells(GREEN, 3, 'inward', (0.4, 0.6), (0.3, 0.4), 0.2, 0.8, **{'emitter.radius': 0.25})])

# The firewall is a honeycomb shell round the unit, seen only where a shot meets
# it. data/effects/shield_ripple_0..4.glb (from assets/models.blend) are its
# cells in rings round the point of impact, the cell hit and then each ring of
# cells further out. That point faces +X and sits 40 degrees up the shell, so
# the overhead camera looks into the ripple rather than along it. The game
# turns an effect's +X towards the shooter. Each ring lights a moment
# after the one inside it and bulges out as the light passes, so a ripple runs
# out from the hit, dimmer as it goes, and the shell is gone again.
RINGS = 5
HIT = [0.421, 0.354, 0.0]	# where the shot meets the shell, in the effect's frame

def ripple(rgb, peak=1.0, step=0.045, hold=0.09, bulge=1.07, decay=0.55, gain=1.8):
    # gain over 1 drives the cell edges past white to a hot core, while the soft ramp
    # inside each cell (fx_glow.png) stays tinted: the honeycomb glows
    r, g, b = (c * gain for c in rgb)
    tracks = []
    for k in range(RINGS):
        t = 0.02 + step * k
        a = peak * decay ** k	# each ring out from the hit fainter: the cells far off barely show
        tracks.append(('ring%d' % k, {
            'mesh.model': 'shield_ripple_%d.glb' % k, 'track.end': t + hold + 0.02,
            'track.tint': curve((0, W(r, g, b, 0)), (max(0.0, t - 0.03), W(r, g, b, 0)), (t, W(r, g, b, a)),
                                (t + hold, W(r, g, b, 0))),
            'track.scale': curve((0, [1.0] * 3), (max(0.0, t - 0.03), [1.0] * 3), (t, [bulge] * 3),
                                 (t + 0.09, [1 - (bulge - 1) * 0.4] * 3), (t + 0.16, [1.0] * 3))}))
    return tracks

def at_hit(track):
    name, props = track
    props = dict(props)
    props['track.position'] = curve((0, HIT))
    return (name, props)

# the firewall soaks a hit: its honeycomb shows where the shot met it and ripples out
effect('shield_flare', 'Firewall flare', 0.45, ripple(SHELL) + [at_hit(blink(SHELL, 0.25, 0.12, 0.5))])

# the last of a firewall gives way: a stronger ripple, and cells break loose round the hit
effect('firewall_break', 'Firewall break', 0.7, ripple(SHELL, 1.0, 0.04, 0.11, 1.1, 0.65) + [
    at_hit(cells(SHELL, 14, 'outward', (0.6, 1.2), (0.4, 0.6), 0.13, 0.7,
                 **{'emitter.drag': 1.5, 'emitter.radius': 0.22, 'emitter.emitFromSurface': False}))])

# hex code eats a firewall: a slow green ripple, cells sinking where it bit
effect('firewall_strip', 'Firewall strip', 0.6, ripple(GREEN, 0.55, 0.07, 0.12, 1.04, 0.5) + [
    at_hit(cells(GREEN, 5, 'inward', (0.1, 0.25), (0.3, 0.45), 0.12, 0.6, to=SHELL,
                 **{'emitter.radius': 0.2, 'emitter.emitFromSurface': False}))])

# a hit shorts a weapon or module: a white flicker, a dead pixel or two
effect('system_short', 'System short', 0.5, [scan(SHORT, 1, 0.22, 0.12, 0.1, 0.3, 0.7), bits(SHORT, 3, (0.0, 0.2), (0.2, 0.3), 0.05)])
