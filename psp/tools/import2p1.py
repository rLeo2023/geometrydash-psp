#!/usr/bin/env python3
"""
import2p1.py - the GD 2.1 objects (ids 1330..1911) for the PSP port, from the
gd3ds-2.1 reference table.

The reference (gd3ds-2.1/source/objects.cpp) numbers its textures by its own
5-sheet layout (sprites / portals / 2p0 / 2p1 / animated), while the port has
its own numbering (sprites at 0, portals at SPRITESHEET2_START=819, wiidash 2.0
objects at V2_TEXTURE_START=2000). The sheets are not even the same length
(the port inserts emptyFrame.png and merged_* sprites), so a texture index
cannot be copied across: it is resolved to its sprite *name* in the reference
and looked up again by name in the port's sheets. Two sheets the port did not
have yet get their own ranges:

    SPRITESHEET_2P1_START  3000   gd3ds-2.1/gfx/2p1/sprites_2p1.t3s
    SPRITESHEET_ANIM_START 4000   gd3ds-2.1/gfx/animated/animated.t3s

Writes, in source/ (committed):
  objects_2p1.h          the new count and the two sheet starts
  objects_2p1_defs.inc   hitboxes, children and frame-swap arrays
  objects_2p1_rows.inc   their rows of game_objects[]
  objects_2p1_anim.inc   the frame-swap objects as the port's FrameAnim

Usage: import2p1.py [path/to/gd3ds-2.1]
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
REF = os.path.join(ROOT, 'gd3ds-2.1')

FIRST_ID, LAST_ID = 1330, 1911
SPRITESHEET2_START = 819          # port
V2_TEXTURE_START = 2000           # port
SHEET_2P1_START = 3000            # new
SHEET_ANIM_START = 4000           # new

# the reference's five sheets, in texture-index order
REF_SHEETS = [
    ('sprites',  os.path.join(REF, 'gfx', 'sprites.t3s')),
    ('portals',  os.path.join(REF, 'gfx', 'portals', 'portals.t3s')),
    ('2p0',      os.path.join(REF, 'gfx', '2p0', 'sprites_2p0.t3s')),
    ('2p1',      os.path.join(REF, 'gfx', '2p1', 'sprites_2p1.t3s')),
    ('animated', os.path.join(REF, 'gfx', 'animated', 'animated.t3s')),
]

# the port's sheets, by name
PORT_SHEETS = {
    'sprites': os.path.join(ROOT, 'gfx', 'sprites.t3s'),
    'portals': os.path.join(ROOT, 'gfx', 'portals', 'portals.t3s'),
}

COLOR = {
    'ColorTypeBase': 'COLOR_TYPE_BASE',
    'ColorTypeDetail': 'COLOR_TYPE_DETAIL',
    'ColorTypeBlack': 'COLOR_TYPE_BLACK',
    'ColorTypeWhite': 'COLOR_TYPE_WHITE',
    'ColorTypeGlow': 'COLOR_TYPE_GLOW',
    'ColorTypeOnlyDetail': 'COLOR_TYPE_DETAIL',
}
HITTYPE = {'HitboxSpecial': 'HITBOX_SPECIAL', 'HitboxSolid': 'HITBOX_SOLID',
           'HitboxHazard': 'HITBOX_HAZARD'}
SHAPE = {'CollisionNone': 'COLLISION_NONE', 'CollisionBox': 'COLLISION_BOX',
         'CollisionCircle': 'COLLISION_CIRCLE', 'CollisionSlope': 'COLLISION_SLOPE'}


def names(path):
    ls = [l.strip() for l in open(path) if l.strip()]
    return ls[1:] if ls and ls[0].startswith('--') else ls


def build_texture_map():
    """reference texture index -> port texture index, resolved by name."""
    ref = []
    for sh, path in REF_SHEETS:
        ref.append((sh, names(path)))
    # port name -> index
    port = {}
    for i, n in enumerate(names(PORT_SHEETS['sprites'])):
        port.setdefault(('sprites', n), i)
    for i, n in enumerate(names(PORT_SHEETS['portals'])):
        port.setdefault(('portals', n), SPRITESHEET2_START + i)
    # the two new sheets keep the reference's own order
    ref_index = []   # flat reference index -> (sheet, rel)
    for sh, lst in ref:
        for rel, n in enumerate(lst):
            ref_index.append((sh, rel, n))

    def remap(ref_tex):
        if ref_tex < 0:
            return -1
        sh, rel, n = ref_index[ref_tex]
        if sh in ('sprites', 'portals'):
            key = (sh, n)
            if key not in port:
                raise SystemExit(f'sprite not in the port sheet: {sh}/{n} (ref tex {ref_tex})')
            return port[key]
        if sh == '2p1':
            # a sprite the port's own sprites sheet already has (the outlines,
            # the gradient deco...) is drawn from there: the 2p1 sheet is GD's
            # PC art, and the glow a level draws over it comes from the 3DS
            # sheets (glow.t3s): mixing the two left the halo off the sprite
            if ('sprites', n) in port:
                return port[('sprites', n)]
            return SHEET_2P1_START + rel
        if sh == 'animated':
            return SHEET_ANIM_START + rel
        if sh == '2p0':
            # not used by 1330..1911; the port's 2p0 is a different (wiidash) sheet
            raise SystemExit(f'unexpected 2p0 texture {ref_tex} ({n})')
        raise SystemExit(f'unknown sheet {sh}')

    return remap, len(ref_index)


row_re = re.compile(r'/\* Object (\d+) \*/ \{(.*)\},?\s*$')


def split_fields(body):
    """Split a struct-literal body on top-level commas."""
    out, depth, cur = [], 0, ''
    for ch in body:
        if ch == '(':
            depth += 1
        elif ch == ')':
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur.strip())
            cur = ''
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def parse_rows(path):
    rows = {}
    for line in open(path):
        m = row_re.search(line)
        if not m:
            continue
        oid = int(m.group(1))
        if FIRST_ID <= oid <= LAST_ID:
            rows[oid] = split_fields(m.group(2))
    return rows


def parse_arrays(path, kind, regex):
    out = {}
    txt = open(path).read()
    for name, body in re.findall(regex, txt, re.S):
        entries = []
        for line in body.splitlines():
            m = re.match(r'^\s*\{ (.*) \},?\s*$', line)
            if m:
                entries.append(split_fields(m.group(1)))
        out[name] = entries
    return out


def enum_of(field, prefix):
    m = re.search(prefix + r'::(\w+)', field)
    return m.group(1) if m else None


def int_of(field):
    m = re.search(r'-?\d+', field)
    return int(m.group(0)) if m else 0


def main():
    ref_src = sys.argv[1] if len(sys.argv) > 1 else REF
    objs_cpp = os.path.join(ref_src, 'source', 'objects.cpp')
    remap, _ = build_texture_map()
    rows = parse_rows(objs_cpp)
    children = parse_arrays(objs_cpp, 'ChildSprite',
                            r'const ChildSprite (\w+)\[\] = \{(.*?)\n\};')
    hitboxes = parse_arrays(objs_cpp, 'ObjectHitbox',
                            r'const ObjectHitbox (\w+)\[\] = \{(.*?)\n\};')
    swapf = parse_arrays(objs_cpp, 'SwapFrame',
                         r'const SwapFrame (swapFrames\d+)\[\] = \{(.*?)\n\};')
    slotf = parse_arrays(objs_cpp, 'SlotFrames',
                         r'const SlotFrames (slotFrames\d+)\[\] = \{(.*?)\n\};')

    defs = ['/* generated by psp/tools/import2p1.py: the GD 2.1 objects (1330..1911) */',
            '/* textures remapped by name to the port\'s sheets; see objects_2p1.h */', '']
    rowlines = ['/* generated by psp/tools/import2p1.py: game_objects[] rows from id 1330 */']
    anims = ['/* generated by psp/tools/import2p1.py: the 2.1 frame-swap objects */', '']

    emitted_children = set()
    emitted_hit = set()

    defs_done = set()

    def children_ref(row_children):
        if row_children == 'NULL':
            return 'NULL', 0
        cnt = len(children[row_children])
        if row_children not in emitted_children:
            emitted_children.add(row_children)
            defs.append(f'static const ChildSprite {row_children}[] = {{')
            for e in children[row_children]:
                tex = remap(int(e[0]))
                x, y, sx, sy = e[1], e[2], e[3], e[4]
                fx, fy = int(e[5]), int(e[6])
                z, zlo = int(e[7]), int(e[8])
                rot = e[9]
                ct = COLOR[enum_of(e[10], 'ColorType')]
                op = e[11]
                defs.append(f'    {{ {tex}, {x}, {y}, {sx}, {sy}, {fx}, {fy}, {z}, {zlo}, {rot}, {ct}, {op} }},')
            defs.append('};')
            defs.append('')
        return row_children, cnt

    def hit_ref(row_hit):
        if row_hit == 'NULL':
            return 'NULL'
        if row_hit not in emitted_hit:
            emitted_hit.add(row_hit)
            defs.append(f'static const ObjectHitbox {row_hit}[] = {{')
            for e in hitboxes[row_hit]:
                ht = HITTYPE[enum_of(e[0], 'HitboxType')]
                x, y, w, h = e[1], e[2], e[3], e[4]
                sh = SHAPE[enum_of(e[5], 'CollisionShape')]
                defs.append(f'    {{ {ht}, {x}, {y}, {w}, {h}, {sh} }},')
            defs.append('};')
            defs.append('')
        return row_hit

    anim_entries = []
    for oid in sorted(rows):
        f = rows[oid]
        # fields: tex, glow, x, y, zLayer, zOrder, baseColor, detailColor,
        #         colorType, swapBaseDetail, animType, opacity,
        #         childCount, children, groupCount, groups, frameCount,
        #         swapFrames, slotCount, slotFrames, hitbox
        tex = remap(int(f[0]))
        glow = remap(int(f[1]))
        x, y = f[2], f[3]
        zl, zo = int(f[4]), int(f[5])
        base_color = int(f[6])
        detail_color = int(f[7])
        color_type = COLOR[enum_of(f[8], 'ColorType')]
        swap = int(f[9])
        anim_type = enum_of(f[10], 'AnimationType')
        opacity = f[11]
        child_count = int(f[12])
        ch = f[13]
        swap_name = f[17]
        slot_name = f[19]
        hit = f[20]

        ch_ref, _ = children_ref(ch)
        hit_name = hit_ref(hit)

        # frame-swap animation -> the port's FrameAnim (uniform fps, all slots)
        if anim_type == 'AnimationFrameSwap' and swap_name in swapf and slot_name in slotf and slot_name != 'NULL':
            slots = [s for s in slotf[slot_name]]
            maxslot = max(int(s[0]) for s in slots)
            nslots = maxslot + 1 + (1 if any(int(s[0]) == 0 for s in slots) else 0)
            # port slot 0 = parent, 1.. = children; reference slot k maps to port k
            nslots = maxslot + 1
            if nslots < 1:
                nslots = 1
            fps = int(slots[0][1]) if slots else 10
            frames = max(int(s[3]) for s in slots) if slots else 1
            tex_grid = [-1] * (frames * nslots)
            flip_grid = [0] * frames
            for s in slots:
                slot_idx = int(s[0]); sfps = int(s[1]); start = int(s[2]); cnt = int(s[3])
                for fi in range(cnt):
                    if fi >= frames:
                        break
                    tex_raw = int(swapf[swap_name][start + fi][0])
                    tex_grid[fi * nslots + slot_idx] = remap(tex_raw)
            arr = f'anim2p1_{oid}'
            anims.append(f'static const short {arr}_tex[] = {{ ' + ', '.join(str(t) for t in tex_grid) + ' };')
            anims.append(f'static const unsigned char {arr}_flip[] = {{ ' + ', '.join(str(t) for t in flip_grid) + ' };')
            anims.append(f'static const float {arr}_scale[] = {{ ' + ', '.join('1.0f' for _ in range(nslots)) + ' };')
            anims.append('')
            anim_entries.append((oid, fps, frames, nslots, arr))

        rowlines.append(
            f'    {{ {tex}, {glow}, {x}, {y}, {zl}, {zo}, {base_color}, {color_type}, '
            f'{swap}, {opacity}, {child_count}, {ch_ref}, {hit_name}, {detail_color} }}, '
            f'/* {oid} */')

    if anim_entries:
        anims.append('static const FrameAnim frame_anims_2p1[] = {')
        for oid, fps, frames, nslots, arr in anim_entries:
            anims.append(f'    {{ {oid}, {fps}, {frames}, {nslots}, 1, {arr}_tex, {arr}_flip, {arr}_scale }},')
        anims.append('};')
    else:
        anims.append('static const FrameAnim frame_anims_2p1[] = { { 0, 0, 0, 0, 0, NULL, NULL, NULL } };')

    # objects_2p1.h
    with open(os.path.join(ROOT, 'source', 'objects_2p1.h'), 'w') as f:
        f.write('/* generated by psp/tools/import2p1.py */\n')
        f.write('#pragma once\n')
        f.write(f'#define GAME_OBJECT_COUNT_2P1 {LAST_ID + 1}\n')
        f.write(f'#define SHEET_2P1_START {SHEET_2P1_START}\n')
        f.write(f'#define SHEET_ANIM_START {SHEET_ANIM_START}\n')

    with open(os.path.join(ROOT, 'source', 'objects_2p1_defs.inc'), 'w') as f:
        f.write('\n'.join(defs) + '\n')
    with open(os.path.join(ROOT, 'source', 'objects_2p1_rows.inc'), 'w') as f:
        f.write('\n'.join(rowlines) + '\n')
    with open(os.path.join(ROOT, 'source', 'objects_2p1_anim.inc'), 'w') as f:
        f.write('\n'.join(anims) + '\n')

    print(f'objects: {len(rows)}  children arrays: {len(emitted_children)}  '
          f'hitbox arrays: {len(emitted_hit)}  animated: {len(anim_entries)}')


if __name__ == '__main__':
    main()
