"""Prepare the Guardian of Metal for the first room from the player's own game.

His body, skeleton and acting all come from the local installation and stay in
the ignored artifacts folder. The game's voice banks are encrypted and are left
alone, so he acts without speaking.
"""
import io
import re
import struct

import numpy as np
from PIL import Image

import build_eddie_rig as rig
import game_animation
from import_eddie_assets import extract

HOME = 'characters/bipeds/n23_ozzyguardian/'
SHOP = 'interactions/cutscenes/missions/p1_035/'
# In the order of StageGuardian::Clip.
CLIPS = (HOME+'animations/relaxed_breathe', HOME+'animations/relaxed_walk',
         SHOP+'mfgb/animations/n23_ozzyguardian/guardiangoodbyeb',  # a wave
         SHOP+'mfgg/animations/n23_ozzyguardian/mfgg5_03',          # arms wide: what?
         SHOP+'mfgg/animations/n23_ozzyguardian/mfgg3',             # arms crossed
         SHOP+'mfgg/animations/n23_ozzyguardian/mfgg9')             # both horns up
HAIR = np.array([.40, .235, .145])


def rest_pose(bones):
    """Each bone relative to its parent: rotation then position."""
    pose = np.zeros((len(bones), 7), np.float32)
    for index, bone in enumerate(bones):
        local = bone['matrix'].astype(float)
        if bone['parent'] >= 0:
            local = local @ np.linalg.inv(bones[bone['parent']]['matrix'].astype(float))
        m = local[:3, :3]/np.linalg.norm(local[:3, :3], axis=1, keepdims=True)
        # Row vectors. The largest of the four squares is the safe one to divide by.
        squares = np.array([1+m[0, 0]-m[1, 1]-m[2, 2], 1-m[0, 0]+m[1, 1]-m[2, 2],
                            1-m[0, 0]-m[1, 1]+m[2, 2], 1+m[0, 0]+m[1, 1]+m[2, 2]])
        x, y, z, w = np.eye(4)[squares.argmax()]*squares.max()
        if squares.argmax() == 3:
            x, y, z = m[1, 2]-m[2, 1], m[2, 0]-m[0, 2], m[0, 1]-m[1, 0]
        elif squares.argmax() == 0:
            y, z, w = m[0, 1]+m[1, 0], m[2, 0]+m[0, 2], m[1, 2]-m[2, 1]
        elif squares.argmax() == 1:
            x, z, w = m[0, 1]+m[1, 0], m[1, 2]+m[2, 1], m[2, 0]-m[0, 2]
        else:
            x, y, w = m[2, 0]+m[0, 2], m[1, 2]+m[2, 1], m[0, 1]-m[1, 0]
        quaternion = np.array([x, y, z, w])
        pose[index, :4] = quaternion/np.linalg.norm(quaternion)
        pose[index, 4:] = local[3, :3]
    return pose


def acting(entries, bones):
    """Every clip as complete poses. The hood stays down as it does when he idles."""
    rest = rest_pose(bones)
    hood = [i for i, b in enumerate(bones) if 'Hood' in b['name']]
    result = []
    for name in CLIPS:
        rate, moved, (rotation, _, position) = game_animation.clip(extract(entries[('AnimResource', name)]))
        frames = np.repeat(rest[None], len(rotation), 0)
        for channel, at in ((rotation, slice(0, 4)), (position, slice(4, 7))):
            present = ~np.isnan(channel[0, :, 0])
            frames[:, np.array(moved)[present], at] = channel[:, present]
        if result:
            frames[:, hood] = result[0][1][0, hood]
        else:
            rest = frames[0].copy()  # what later clips leave alone, he keeps as he idles
        # He acts on the spot; the room decides where that is.
        frames[:, 0, [4, 6]] -= frames[:1, 0, [4, 6]]
        result.append((rate, frames))
    return result


def build(entries, output, log=print):
    temporary = output/'guardian.tmp'
    try:
        temporary.write_bytes(extract(entries[('Rig', HOME+'rig/n23_ozzyguardian')]))
        bones = rig.skeleton(temporary)
        temporary.write_bytes(extract(entries[('Mesh', HOME+'rig/n23_ozzyguardian')]))
        surfaces = rig.mesh(temporary)
    finally:
        temporary.unlink(missing_ok=True)
    pictures, blobs = {}, []

    def picture(name, hair=False):
        if not name or ('Texture', name) not in entries:
            return -1
        if name not in pictures:
            raw = extract(entries[('Texture', name)])
            image = Image.open(io.BytesIO(raw[raw.index(b'DDS '):])).convert('RGBA')
            if hair:  # the game tints one channel through a ramp
                strands = np.asarray(image).astype(np.float32)/255
                tinted = (.18+1.25*strands[..., :1])*HAIR
                image = Image.fromarray((np.dstack([np.clip(tinted, 0, 1), strands[..., 3]])*255).astype(np.uint8), 'RGBA')
            pictures[name] = len(blobs)
            blobs.append(struct.pack('<2I', *image.size)+image.tobytes())
        return pictures[name]

    records = []
    for sub in surfaces:
        text = extract(entries[('Material', sub['material'])]).decode('ascii', 'ignore')
        value = lambda key: (re.findall(r'[;{]'+key+r'=@?([^;]*);', text) or [''])[0]
        numbers = lambda key, other: ([float(v) for v in re.findall(r'[-\d.]+', value(key))] or other)[:3]
        name = sub['material'].rsplit('/', 1)[-1]
        maps = (picture(value('DiffuseTexture'), name.startswith('hair')), picture(value('Normal1Texture')),
                picture(value('GlossTexture')))
        metal = float(name in ('metal', 'gold', 'shiny'))
        records.append((sub, maps, numbers('DiffuseColor', [1, 1, 1])+[metal], numbers('SpecularColor', [0, 0, 0])))
    clips = acting(entries, bones)
    with (output/'guardian.cache').open('wb') as stream:
        stream.write(b'BLVGRD01'+struct.pack('<4I', len(bones), len(blobs), len(records), len(clips)))
        for bone in bones:
            stream.write(rig.fixed(bone['name'], 32)+struct.pack('<i', bone['parent'])+bone['matrix'].astype('<f4').tobytes())
        for blob in blobs:
            stream.write(blob)
        for sub, maps, colour, shine in records:
            triangles = sub['triangles']
            stream.write(struct.pack('<3i7f2I', *maps, *colour, *shine, len(sub['p']), triangles.size))
            v = np.empty(len(sub['p']), dtype=[('p', '<f4', 3), ('n', '<f4', 3), ('uv', '<f4', 2), ('w', '<f4', 4), ('j', '<u4', 4)])
            for key, source in (('p', 'p'), ('n', 'n'), ('uv', 'uv'), ('w', 'weights'), ('j', 'joints')):
                v[key] = sub[source]
            stream.write(v.tobytes()+triangles.astype('<u4').tobytes())
        for rate, frames in clips:
            stream.write(struct.pack('<fI', rate, len(frames))+frames.astype('<f4').tobytes())
    log(f'Guardian: {len(bones)} bones, {len(records)} surfaces, {len(clips)} clips')
