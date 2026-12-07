# Gives the battle effects their flat cyberspace look: hard-edged shapes from
# flat_textures.py and colours that change in steps instead of fading. Run it after
# battle_effects.py, which builds the same effects with soft sprites; it rewrites them in place.
# hit_spark, purge_burst, rig_crash and liberation have no script: their files are the source.
# Usage: python3 tools/effects/flat_style.py data/effects
import json, os, sys
DIR = sys.argv[1]
def load(name): return json.load(open(os.path.join(DIR, name + '.fxeffect')))
def save(d, name):
    with open(os.path.join(DIR, name + '.fxeffect'), 'w') as f: json.dump(d, f, indent=2)
def steps(*keys):
    """flat colour bands: each colour holds until the next key"""
    ks=[[float(t), list(c), 'step'] for t,c in keys]
    return {'keys':ks,'value':ks[0][1]}
def muzzle_flash():
    d=load('muzzle_flash'); flash,sparks=d['tracks']
    e=flash['data']['emitter']
    e['texture']='textures/fx_hex2.png'	# a thin hexagon with a hairline inside (B4), not a soft halo
    e['softEdge']=0.0
    # bright, then the plain colour, then off: no fade
    e['colorOverLife']=steps((0,[1.6,1.6,1.6,1]),(0.45,[1,1,1,1]),(0.8,[1,1,1,0]))
    e=sparks['data']['emitter']
    e['texture']='textures/fx_line_v.png'
    e['softEdge']=0.0
    e['colorOverLife']=steps((0,[1.4,1.4,1.4,1]),(0.4,[1,1,1,1]),(0.85,[1,1,1,0]))
    save(d,'muzzle_flash')
def hull_hit():
    d=load('hull_hit'); blink,bits=d['tracks']
    e=blink['data']['emitter']
    e['texture']='textures/fx_hexfill.png'	# a flat hull panel lighting up, not a soft halo
    e['softEdge']=0.0
    # the old amber at the old 0.6 alpha, a darker step, then off
    e['colorOverLife']=steps((0,[1,0.7,0.25,0.85]),(0.5,[0.5,0.35,0.125,0.85]),(0.85,[0.5,0.35,0.125,0]))
    e=bits['data']['emitter']	# the 0/1 bits are flat already: their colour goes in steps now
    e['colorOverLife']=steps((0,[1,0.7,0.25,0.9]),(0.6,[1,0.7,0.25,0.72]),(0.8,[0.5,0.35,0.125,0.72]),(0.92,[0.5,0.35,0.125,0]))
    save(d,'hull_hit')
def flat_hit(name, flash_tex, flash_alpha=0.85):
    """a weapon's hit: blink, bits (and scan) tracks as they are, flat colours in steps"""
    d=load(name)
    for t in d['tracks']:
        e=t['data']['emitter']; ks=e['colorOverLife']['keys']
        hot=ks[0][1]; dark=ks[-1][1][:3]
        e['softEdge']=0.0
        if e['texture'] in ('textures/fx_scan.png','textures/fx_bits.png'):
            e['texture']=e['texture'].replace('.png','_flat.png')	# crisp copies
        if t['name']=='blink':
            e['texture']=flash_tex
            e['colorOverLife']=steps((0,[*hot[:3],flash_alpha]),(0.5,[*dark,flash_alpha]),(0.85,[*dark,0]))
        elif t['name']=='bits':
            mid=ks[1][1] if len(ks)>2 else hot
            e['colorOverLife']=steps((0,hot),(0.6,mid),(0.8,[*dark,mid[3]]),(0.92,[*dark,0]))
        elif t['name']=='cells':	# hex cells closing in: on, darker, off
            e['colorOverLife']=steps((0,hot),(0.55,[*dark,hot[3]]),(0.85,[*dark,0]))
        elif t['name']=='scan':	# glitch slices: on, a darker flicker, off
            e['colorOverLife']=steps((0,hot),(0.5,[*dark,hot[3]]),(0.7,hot),(0.85,[*dark,0]))
    return d
def hex_hit(tex='textures/fx_hex2.png', out='hex_hit'):	# the thin hexagon, full alpha
    save(flat_hit('hex_hit', tex, 1.0), out)
def flash_only(name, flash_tex, flash_alpha=1.0):
    """only the soft glow flash changes; bits and scan slices stay as they are"""
    d=load(name)
    for t in d['tracks']:
        if t['name']!='blink': continue
        e=t['data']['emitter']; ks=e['colorOverLife']['keys']
        hot=ks[0][1]; dark=ks[-1][1][:3]
        e['texture']=flash_tex; e['softEdge']=0.0
        e['colorOverLife']=steps((0,[*hot[:3],flash_alpha]),(0.5,[*dark,flash_alpha]),(0.85,[*dark,0]))
    return d
def breach_hit(out='breach_hit', full=False):	# the flash only
    save(flat_hit('breach_hit','textures/fx_hex2.png',1.0) if full else flash_only('breach_hit','textures/fx_hex2.png'), out)
def corrupt_hit(tex='textures/fx_diamond_s.png', out='corrupt_hit'):	# the thin diamond
    save(flash_only('corrupt_hit', tex), out)
def frag_burst(flash_tex='textures/fx_hex2.png', out='frag_burst'):
    d=load('frag_burst'); flash,wave,shrapnel=d['tracks']
    # flash: a thin outline that grows as the glow did; hot yellow, orange, off
    e=flash['data']['emitter']; e['texture']=flash_tex; e['softEdge']=0.0
    e['colorOverLife']=steps((0,[1.8,1.5,0.7,1]),(0.4,[1.4,0.8,0.25,1]),(0.75,[1,0.4,0,0]))
    # wave: the ring of soft blobs becomes a ring of flat square pixels
    e=wave['data']['emitter']; e['texture']='textures/fx_square.png'; e['softEdge']=0.0
    e['sizeOverLife']={'keys':[[0.0,0.07,'linear'],[1.0,0.1,'linear']],'value':0.07}
    e['colorOverLife']=steps((0,[1.5,1.0,0.3,0.9]),(0.45,[1.2,0.55,0.1,0.9]),(0.75,[1,0.2,0,0.9]),(0.9,[1,0.2,0,0]))
    # shrapnel: crisp lines
    e=shrapnel['data']['emitter']; e['texture']='textures/fx_line_v.png'; e['softEdge']=0.0
    e['colorOverLife']=steps((0,[1.6,1.3,0.6,1]),(0.35,[1.3,0.7,0.2,1]),(0.7,[1,0.3,0,1]),(0.9,[1,0.3,0,0]))
    save(d,out)
def logic_blast(shock_tex='textures/fx_hexring_thin.png', out='logic_blast'):
    d=load('logic_blast'); core,shock,sparks,motes=d['tracks']
    V=lambda c,a=1: [*c,a]
    e=core['data']['emitter']; e['texture']='textures/fx_hex2.png'; e['softEdge']=0.0	# the glow core: a thin hexagon growing out
    e['colorOverLife']=steps((0,[1.8,1.5,2,1]),(0.4,[1.1,0.6,1.6,1]),(0.75,[0.6,0.2,1,0]))
    e=shock['data']['emitter']; e['texture']=shock_tex; e['softEdge']=0.0	# a sharp line racing out on the ground
    e['colorOverLife']=steps((0,[1.3,0.8,1.6,1]),(0.45,[0.9,0.45,1.3,1]),(0.8,[0.4,0.1,1,1]),(0.92,[0.4,0.1,1,0]))
    e=sparks['data']['emitter']; e['texture']='textures/fx_line_v.png'; e['softEdge']=0.0
    e['colorOverLife']=steps((0,[1.5,1.2,1.6,1]),(0.35,[1,0.6,1.3,1]),(0.7,[0.5,0.2,1,1]),(0.9,[0.5,0.2,1,0]))
    e=motes['data']['emitter']; e['texture']='textures/fx_square.png'; e['softEdge']=0.0	# drifting motes become drifting pixels
    e['colorOverLife']=steps((0,[1,0.6,1.4,1]),(0.5,[0.6,0.3,1.1,1]),(0.8,[0.3,0.1,0.8,1]),(0.9,[0.3,0.1,0.8,0]))
    save(d,out)
def snapback(mote='square', ring_tex='textures/fx_ring_thin.png', ring_scale=0.85, out='snapback'):
    d=load('snapback'); rise,pulse=d['tracks']
    e=rise['data']['emitter']; e['softEdge']=0.0
    if mote=='line':	# streaks along their flight up out of the ring
        e['texture']='textures/fx_line_v.png'; e['orient']='velocity'
    else:	# square pixels
        e['texture']='textures/fx_square.png'
        e['sizeOverLife']={'keys':[[0,0.07,'step'],[0.5,0.05,'step'],[0.8,0.03,'step']],'value':0.07}
    e['colorOverLife']=steps((0,[0.5,1.15,1.3,1]),(0.35,[0.3,0.85,1,1]),(0.7,[0.1,0.6,1,1]),(0.9,[0.1,0.6,1,0]))
    e=pulse['data']['emitter']; e['texture']=ring_tex; e['softEdge']=0.0
    s=float(ring_scale); ks=e['sizeOverLife']['keys']
    e['sizeOverLife']={'keys':[[k[0],k[1]*s,k[2]] for k in ks],'value':ks[0][1]*s}
    # off, then on in the firewall's cyan as it closes in, a darker band, off
    e['colorOverLife']=steps((0,[0.4,1,1,0]),(0.15,[0.6,1.15,1.3,1]),(0.6,[0.3,0.8,1,1]),(0.88,[0.3,0.8,1,0]))
    save(d,out)
ALL = ['muzzle_flash', 'hull_hit', 'hex_hit', 'breach_hit', 'corrupt_hit', 'frag_burst', 'logic_blast',
       'snapback']
for name in ALL:
    globals()[name]()
