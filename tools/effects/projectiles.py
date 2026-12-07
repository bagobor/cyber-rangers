#!/usr/bin/env python3
"""Shots in flight as fxforge effects that the game drives (EffectPlayer::drive).

Each projectile is one .fxeffect in data/effects. Its tracks are named after
one word ('packet', 'packet core', 'packet trail'); the game drives that word
along the shot's path every frame, which moves them all. The keys written
here are only the preview path the editor and fxplay show.

Timeline: a 'launch' instant, a looping 'flight' stage the game holds while
the shot flies, then 'done' when it lands (Effects::land): the head tracks
end with the flight, the trail stops emitting and its particles fade out.

Run from the repo root: python3 tools/effects/projectiles.py [NAME...]
"""
import copy, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'data', 'effects')
SHOT = 1.7          # BattleView's kShotScale: shots draw this much larger than their units
LAUNCH, FLIGHT_END = 0.02, 0.52   # the flight stage loops from LAUNCH to FLIGHT_END
SQUARE, HEX = 'textures/fx_square.png', 'textures/fx_hex2.png'
DIAMOND, BITS = 'textures/fx_diamond_s.png', 'textures/fx_bits_flat.png'
RING = 'textures/fx_ring_thin.png'

def C(v):           # a constant curve
    return {'keys': [[0, v, 'linear']], 'value': v}

def steps(*keys):   # values that hold until the next key
    return {'keys': [[t, v, 'step'] for t, v in keys], 'value': keys[0][1]}

def emitter(**over):
    e = {
        'arc': 360.0, 'boxSize': [1, 1, 1], 'burstCount': 0, 'burstInterval': 0.0, 'burstTime': 0.0,
        'collide': False, 'collisionRadius': 0.03, 'colorOverLife': C([1, 1, 1, 1]), 'coneAngle': 25.0,
        'direction': 'shape', 'drag': 0.0, 'emissive': 0.0, 'emitFromSurface': False, 'erosionOverLife': 0.0,
        'flipFps': 12.0, 'flipMode': 'life', 'forceScale': 0.0, 'gravity': [0, 0, 0], 'inheritVelocity': 0.0,
        'length': 1.0, 'lifeMin': 1.0, 'lifeMax': 1.0, 'maxParticles': 4000, 'mesh': '', 'orient': 'camera',
        'radius': 0.0, 'rate': 0.0, 'rateScale': 1.0, 'seed': 1, 'shading': 'unlit', 'shape': 'point',
        'shapeMesh': '', 'sizeOverLife': 0.2, 'sizeRandom': 0.0, 'softEdge': 0.0, 'speedMax': 0.0,
        'speedMin': 0.0, 'speedOverLife': 1.0, 'spinMax': 0.0, 'spinMin': 0.0, 'spinOverLife': 1.0,
        'rotationMin': 0.0, 'rotationMax': 0.0, 'stretch': 0.0, 'texture': SQUARE, 'tilesX': 1, 'tilesY': 1,
        'tubeRadius': 0.08, 'turbulence': 0.0, 'worldSpace': True}
    e.update(over)
    return e

def track(tid, name, start, end, em, preview):
    return {'blend': 'additive', 'data': {'emitter': em}, 'enabled': True, 'start': start, 'end': end,
            'fadeIn': 0.0, 'fadeOut': 0.0, 'id': tid, 'name': name, 'solo': False, 'tint': [1, 1, 1, 1],
            'transform': {'position': preview, 'rotation': [0, 0, 0], 'scale': [1, 1, 1]},
            'type': 'particles', 'weight': 1.0}

def head(tid, name, tex, size, color, preview, **over):
    """One sprite riding the emitter: born at launch, gone when the flight ends."""
    em = emitter(burstCount=1, lifeMin=100.0, lifeMax=100.0, worldSpace=False,
                 texture=tex, sizeOverLife=C(size * SHOT), colorOverLife=C(color))
    em.update(over)
    return track(tid, name, 0.0, FLIGHT_END, em, preview)

def flash(tid, name, tex, sizes, colors, life, preview):
    """A shape left where the shot set off, stepping out and fading."""
    return track(tid, name, 0.0, FLIGHT_END, emitter(burstCount=1, lifeMin=life, lifeMax=life, texture=tex,
                 sizeOverLife=steps(*[(t, s * SHOT) for t, s in sizes]), colorOverLife=steps(*colors)), preview)

def trail(tid, name, rate, life, sizes, colors, preview, done=1.0, **over):
    """Pixels dropped behind the emitter while it flies; they live on after it lands."""
    em = emitter(rate=C(rate), rateScale=steps((0, 1.0), (FLIGHT_END, 0.0)), lifeMin=life, lifeMax=life,
                 sizeOverLife=steps(*[(t, s * SHOT) for t, s in sizes]), colorOverLife=steps(*colors))
    em.update(over)
    return track(tid, name, 0.0, FLIGHT_END + done, em, preview)

def effect(name, title, tracks, done=1.0):
    return {'background': [0.07, 0.075, 0.09], 'duration': FLIGHT_END + done, 'format': 'fxforge.effect',
            'loop': False, 'name': title, 'nextId': len(tracks) + 1, 'version': 1, 'tracks': tracks,
            'stages': [{'name': 'launch', 'start': 0.0, 'loop': False},
                       {'name': 'flight', 'start': LAUNCH, 'loop': True},
                       {'name': 'done', 'start': FLIGHT_END, 'loop': False}]}

def lob(dist=4.0, height=0.6):
    """Preview path: a lob along +X over the flight."""
    keys = []
    for k in range(9):
        q = k / 8
        keys.append([LAUNCH + q * (FLIGHT_END - LAUNCH), [dist * q, height * 4 * q * (1 - q), 0.0], 'linear'])
    return {'keys': [[0.0, [0, 0, 0], 'linear']] + keys, 'value': [0, 0, 0]}

AMBER, ORANGE, RED = [1.0, 0.7, 0.2], [1.0, 0.45, 0.12], [0.9, 0.18, 0.08]

def frag_packet():
    # a hot packet: a thin amber hexagon round a white pixel, dropping square pixels that
    # step from amber to orange to red as they shrink
    p = lob()
    return effect('frag_packet', 'Frag packet', [
        head(1, 'packet', HEX, 0.3, AMBER + [0.95], p),
        head(2, 'packet core', SQUARE, 0.08, [1, 1, 1, 1], p),
        trail(3, 'packet trail', 85.0, 0.17, [(0, 0.11), (0.3, 0.08), (0.65, 0.05)],
              [(0, AMBER + [0.85]), (0.3, ORANGE + [0.85]), (0.65, RED + [0.55]), (0.95, RED + [0.0])], p, done=0.4),
    ], done=0.4)

VIOLET, PURPLE, INDIGO = [0.8, 0.45, 1.0], [0.6, 0.3, 1.0], [0.35, 0.2, 0.85]

def curve(dist=4.0, swing=1.2):
    """Preview path: a slow swing out to the side and back in, like the game's bezier."""
    keys = []
    for k in range(9):
        q = k / 8
        keys.append([LAUNCH + q * (FLIGHT_END - LAUNCH), [dist * q, 0.3 * 4 * q * (1 - q), swing * 4 * q * (1 - q)], 'linear'])
    return {'keys': [[0.0, [0, 0, 0], 'linear']] + keys, 'value': [0, 0, 0]}

def logic_bomb():
    # a slow violet diamond that turns as it flies round a white pixel, shedding 0s and 1s
    # and square pixels that step down to indigo; a diamond flash where it set off
    p = curve()
    return effect('logic_bomb', 'Logic bomb', [
        flash(1, 'bomb flash', DIAMOND, [(0, 0.45), (0.4, 0.65)], [(0, VIOLET + [0.9]), (0.4, VIOLET + [0.45])], 0.12, p),
        head(2, 'bomb', DIAMOND, 0.42, VIOLET + [1.0], p, spinMin=200.0, spinMax=200.0),
        head(3, 'bomb core', SQUARE, 0.1, [1, 1, 1, 1], p),
        trail(4, 'bomb bits', 32.0, 0.34, [(0, 0.15), (0.5, 0.11)],
              [(0, VIOLET + [0.9]), (0.35, PURPLE + [0.7]), (0.7, INDIGO + [0.45]), (0.95, INDIGO + [0.0])], p,
              done=0.4, texture=BITS, tilesX=2, tilesY=2, flipMode='random'),
        trail(5, 'bomb trail', 95.0, 0.22, [(0, 0.1), (0.35, 0.075), (0.7, 0.05)],
              [(0, VIOLET + [0.8]), (0.35, PURPLE + [0.7]), (0.7, INDIGO + [0.5]), (0.95, INDIGO + [0.0])], p, done=0.4),
    ], done=0.4)

LANCE, EMBER = [1.0, 0.42, 0.12], [0.85, 0.15, 0.06]

def line(dist=4.0):
    """Preview path: straight along +X over the flight."""
    return {'keys': [[0.0, [0, 0, 0], 'linear'], [LAUNCH, [0, 0, 0], 'linear'],
                     [FLIGHT_END, [dist, 0, 0], 'linear']], 'value': [0, 0, 0]}

def landing(tid, name, life, preview, **over):
    """A burst where the shot lands: the track starts with the 'done' stage."""
    em = emitter(burstCount=1, lifeMin=life, lifeMax=life)
    em.update(over)
    return track(tid, name, FLIGHT_END, FLIGHT_END + 0.4, em, preview)

def purge_lance():
    # a spear thrown fast from far off, drawn as a long hard band: a thin orange hexagon where
    # it leaves, a white pixel at the tip, a white core the length of the shaft inside orange
    # square pixels that step down to red; a thin ring and square sparks where it lands
    p = line()
    return effect('purge_lance', 'Purge lance', [
        flash(1, 'lance flash', HEX, [(0, 0.5), (0.35, 0.36), (0.7, 0.24)],
              [(0, LANCE + [1.0]), (0.35, LANCE + [0.7]), (0.7, EMBER + [0.5])], 0.16, p),
        head(2, 'lance tip', SQUARE, 0.18, [1, 1, 1, 1], p),
        trail(3, 'lance core', 360.0, 0.12, [(0, 0.06), (0.5, 0.04)], [(0, [1, 1, 1, 0.95]), (0.5, [1, 0.85, 0.7, 0.6])], p, done=0.2),
        trail(4, 'lance shaft', 320.0, 0.18, [(0, 0.2), (0.33, 0.15), (0.66, 0.1)],
              [(0, LANCE + [0.6]), (0.33, LANCE + [0.45]), (0.66, EMBER + [0.35]), (0.95, EMBER + [0.0])], p, done=0.2),
        landing(5, 'lance ring', 0.24, p, texture=RING,
                sizeOverLife=steps((0, 0.35 * SHOT), (0.3, 0.6 * SHOT), (0.65, 0.85 * SHOT)),
                colorOverLife=steps((0, LANCE + [1.0]), (0.3, LANCE + [0.6]), (0.65, EMBER + [0.35]))),
        landing(6, 'lance sparks', 0.26, p, burstCount=8, speedMin=1.2, speedMax=2.6, drag=3.0,
                sizeOverLife=steps((0, 0.06 * SHOT), (0.5, 0.04 * SHOT)),
                colorOverLife=steps((0, [1, 1, 1, 1]), (0.3, LANCE + [0.9]), (0.7, EMBER + [0.5]))),
    ], done=0.4)

MISSILE, BURNT, SMOKE = [1.0, 0.8, 0.18], [0.85, 0.42, 0.1], [0.62, 0.55, 0.48]

def weave(dist=4.0, height=0.9):
    """Preview path: a missile's climb and dive with a sideways weave."""
    keys = []
    for k in range(13):
        q = k / 12
        keys.append([LAUNCH + q * (FLIGHT_END - LAUNCH),
                     [dist * q, height * 4 * q * (1 - q), 0.25 * (4 * q * (1 - q)) * (1 if k % 2 else -1)], 'linear'])
    return {'keys': [[0.0, [0, 0, 0], 'linear']] + keys, 'value': [0, 0, 0]}

def purge_missile():
    # one missile of a Cruiser's twelve-missile salvo, weaving in: a thin amber hexagon round
    # a white pixel, shedding 0s and 1s and small pixels that grey out; a hexagon where it lands
    p = weave()
    return effect('purge_missile', 'Purge missile', [
        head(1, 'missile', HEX, 0.2, MISSILE + [1.0], p),
        head(2, 'missile core', SQUARE, 0.05, [1, 1, 1, 1], p),
        trail(3, 'missile bits', 22.0, 0.3, [(0, 0.09), (0.5, 0.07)],
              [(0, MISSILE + [0.85]), (0.4, SMOKE + [0.55]), (0.8, SMOKE + [0.25]), (0.95, SMOKE + [0.0])], p,
              done=0.3, texture=BITS, tilesX=2, tilesY=2, flipMode='random'),
        trail(4, 'missile trail', 50.0, 0.12, [(0, 0.04)], [(0, MISSILE + [0.8]), (0.6, BURNT + [0.4])], p, done=0.3),
        landing(5, 'missile pop', 0.2, p, texture=HEX,
                sizeOverLife=steps((0, 0.18 * SHOT), (0.35, 0.28 * SHOT), (0.7, 0.36 * SHOT)),
                colorOverLife=steps((0, MISSILE + [1.0]), (0.35, MISSILE + [0.6]), (0.7, BURNT + [0.35]))),
        landing(6, 'missile flash', 0.07, p, texture=SQUARE, sizeOverLife=C(0.12 * SHOT), colorOverLife=C([1, 1, 1, 0.9])),
    ], done=0.45)

SHELL, DUSK = [0.55, 0.45, 1.0], [0.3, 0.22, 0.75]
LINE_V, FRAME = 'textures/fx_line_v.png', 'textures/fx_frame.png'

def drop(height=5.0, back=1.2):
    """Preview path: a shell falling onto its mark, faster as it comes down."""
    keys = []
    for k in range(9):
        q = (k / 8) ** 2
        keys.append([LAUNCH + k / 8 * (FLIGHT_END - LAUNCH), [-back * (1 - q), height * (1 - q), 0.0], 'linear'])
    return {'keys': [[0.0, [-back, height, 0], 'linear']] + keys, 'value': [0, 0, 0]}

def purge_shell():
    # a Bombarder's shell dropping out of the sky onto its mark: a violet square frame turned
    # 45 degrees round a white pixel, trailing pixels that step down to dusk, landing as a
    # frame that steps out round a white flash; the blast itself is logic_blast and
    # frag_burst, which the game sets off where it lands
    p = drop()
    return effect('purge_shell', 'Purge shell', [
        head(1, 'shell', FRAME, 0.3, SHELL + [1.0], p, rotationMin=45.0, rotationMax=45.0),
        head(2, 'shell core', SQUARE, 0.1, [1, 1, 1, 1], p),
        trail(3, 'shell trail', 110.0, 0.14, [(0, 0.08), (0.4, 0.06), (0.7, 0.04)],
              [(0, SHELL + [0.85]), (0.4, SHELL + [0.55]), (0.7, DUSK + [0.35]), (0.95, DUSK + [0.0])], p, done=0.2),
        landing(4, 'shell impact', 0.22, p, texture=FRAME, rotationMin=45.0, rotationMax=45.0,
                sizeOverLife=steps((0, 0.5 * SHOT), (0.3, 0.8 * SHOT), (0.6, 1.05 * SHOT)),
                colorOverLife=steps((0, SHELL + [1.0]), (0.3, SHELL + [0.6]), (0.6, DUSK + [0.3]))),
        landing(5, 'shell flash', 0.08, p, texture=SQUARE, sizeOverLife=C(0.3 * SHOT), colorOverLife=C([1, 1, 1, 0.9])),
    ], done=0.4)

ALL = {'frag_packet': frag_packet, 'logic_bomb': logic_bomb, 'purge_lance': purge_lance, 'purge_missile': purge_missile,
       'purge_shell': purge_shell}

if __name__ == '__main__':
    for name in sys.argv[1:] or ALL:
        with open(os.path.join(OUT, name + '.fxeffect'), 'w') as f:
            json.dump(ALL[name](), f, indent=2)
        print('wrote', name)
