"""Prepare the opening from a locally owned installation: films, hands, stage.

Everything written here is generated from the player's own game files and stays
in the ignored artifacts folder. Nothing is downloaded or redistributed.
"""
import argparse
import io
import json
import math
from pathlib import Path
import re
import shutil
import struct
import subprocess
import wave

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import build_eddie_rig as rig
import fit_filmed_hands as filmed
import import_guardian
from import_eddie_assets import extract, resources

MOVIES = 'Data/UI/FrontEnd/Movies'
# Both palms lie flat, fully in shot, on a locked-off camera. The film that
# opens the album starts on the identical table with nobody at it.
HANDS_AT = 18.57
BEATS = .35, 1.05, 1.75  # AlbumOpening::Beats: the stage lights
FILMS = {'lay': ('pretitle.bik', None, None), 'idle': ('attract_mode.bik', 14.2, None),
         'zoom': ('newgame_zoom-in.bik', None, None)}
# The stage screen plays the game's own Ironheade loop when it has nothing on.
REEL = 'Data/Cutscenes/FactionA_Jumbotron.bik'
# The sleeve's three faces, each from a film frame with nobody's hands in it.
# Corners in film pixels: top left, top right, bottom right, bottom left.
SLEEVE = (('title-newgame.bik', ((358, 73), (927, 71), (943, 661), (310, 644))),   # front cover
          ('newgame_zoom-in.bik', ((349, 95), (921, 79), (942, 669), (310, 665))),  # inside left
          ('continue.bik', ((379, 87), (950, 73), (979, 664), (346, 661))))         # inside right

A00 = 'buildings/group_a/a00_megabuilding/'
SPIKES = 'environments/interiors/motorforge/model/rockyspikesa'
# name, scale, (x, y, z), yaw in degrees. Metres; the player stands at the
# origin on the stage floor and faces -Z.
STAGE = [
    (A00+'model/a00_tier1_a', .30, (-5.6, 0, -6.2), 24), (A00+'model/a00_tier1_a', .30, (5.6, 0, -6.2), -24),
    (A00+'model/a00_tier2_b', .30, (-8.6, 0, -2.2), 62),
    ('vehicles/a11_stage_unit/rig/a11_stage_unit', .80, (11.2, 0, -3.4), -73),
    ('environments/landmarks/hero_firepot/rig/hero_firepot', .46, (-3.3, 0, -4.3), 18),
    ('environments/landmarks/hero_firepot/rig/hero_firepot', .46, (3.3, 0, -4.3), -18),
    ('environments/a/canyonimpaler/bouncerbarracks/model/canyonfirepit', .42, (-6.2, 0, 3.6), 30),
    ('environments/a/canyonimpaler/bouncerbarracks/model/canyonfirepit', .42, (6.2, 0, 3.6), -30),
    (A00+'rig/a00_mic', .92, (1.5, 0, -1.9), 200),
    ('environments/a/humantown/monuments/bladehengesword/model/bladehengesword', 1.0, (0, -14, -150), 0),
    ('environments/interiors/motorforge/model/eddiepedestal', .20, (0, -13, 88), 90),
] + [(SPIKES, .26+.05*(i % 3), (math.sin(a)*92, -12, -math.cos(a)*92), i*53)
     for i in range(9) for a in [math.radians(20+i*40)]]


def run(ffmpeg, *args):
    subprocess.run([ffmpeg, '-v', 'error', '-y', '-threads', '2', *map(str, args)], check=True, timeout=120)


def original(film):
    """The film as shipped, where a front-end mod has put its own in front."""
    kept = film.with_name(film.name+'.orig')
    return kept if kept.is_file() else film


def soundtrack(ffmpeg, film, output, *window):
    """A film's sound on its own, if it has any."""
    if subprocess.run([ffmpeg, '-v', 'error', '-y', *map(str, window), '-i', str(film), '-vn', '-ac', '2',
                       '-ar', '48000', str(output)], capture_output=True, timeout=60).returncode:
        output.unlink(missing_ok=True)


def films(installation, output, ffmpeg, held_at):
    movies = installation/MOVIES
    for name, (source, start, length) in FILMS.items():
        if name == 'idle':  # stops on the exact frame the hands are lifted from
            length = held_at-start
        path = original(movies/source)
        window = (['-ss', start] if start else [])+(['-t', length] if length else [])
        run(ffmpeg, *window, '-i', path, '-an', '-c:v', 'libx264', '-preset', 'fast', '-crf', '14',
            '-pix_fmt', 'yuv420p', output/(name+'.mp4'))
        soundtrack(ffmpeg, path, output/(name+'.wav'), *window)
    # The sleeve opens in 3D, to the sound of its own film.
    soundtrack(ffmpeg, original(movies/SLEEVE[0][0]), output/'open.wav')
    run(ffmpeg, '-i', installation/REEL, '-an', '-vf', 'scale=512:512:flags=lanczos', '-c:v', 'libx264', '-preset', 'fast',
        '-crf', '19', '-pix_fmt', 'yuv420p', output/'reel.mp4')


def stills(ffmpeg, path, start, count):
    raw = subprocess.run([ffmpeg, '-v', 'error', '-ss', str(start), '-i', str(path), '-frames:v', str(count), '-f', 'rawvideo',
                          '-pix_fmt', 'rgb24', '-'], check=True, capture_output=True, timeout=60).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, 720, 1280, 3)


def sharpness(frame):
    """Detail in the blurrier of the two hands."""
    grey = frame.astype(np.float32).mean(axis=2)
    detail = np.abs(grey[1:-1, 1:-1]*4-grey[:-2, 1:-1]-grey[2:, 1:-1]-grey[1:-1, :-2]-grey[1:-1, 2:])
    return min(detail[300:700, 20:200].mean(), detail[300:700, 1050:1260].mean())


def blur(mask, radius):
    return np.asarray(Image.fromarray((np.clip(mask, 0, 1)*255).astype(np.uint8)).filter(
        ImageFilter.GaussianBlur(radius))).astype(np.float32)/255


def spread(plane, radius):
    """Box average of a float image."""
    for axis in (0, 1):
        padded = np.pad(plane, [(radius+1, radius) if k == axis else (0, 0) for k in (0, 1)], mode='edge')
        total = np.cumsum(padded, axis=axis, dtype=np.float64)
        size, step = plane.shape[axis], 2*radius+1
        plane = ((np.take(total, range(step, step+size), axis)-np.take(total, range(size), axis))/step).astype(np.float32)
    return plane


def rgba(path, rgb, alpha):
    pixels = np.dstack([np.clip(rgb, 0, 255), np.clip(alpha, 0, 1)*255]).astype(np.uint8)
    path.write_bytes(struct.pack('<2I', pixels.shape[1], pixels.shape[0])+pixels.tobytes())


def sleeve(output, faces):
    """The album's faces squared up side by side, for the one that opens in 3D."""
    side = 720
    sheet = Image.new('RGBA', (side*len(faces), side))
    for index, (picture, corners) in enumerate(faces):
        (ax, ay), (bx, by), (cx, cy), (dx, dy) = corners
        flat = Image.fromarray(picture).transform((side, side), Image.Transform.QUAD,
                                                  (ax, ay, dx, dy, cx, cy, bx, by), Image.Resampling.BICUBIC)
        sheet.paste(flat, (index*side, 0))
    pixels = np.asarray(sheet)
    rgba(output/'sleeve.rgba', pixels[..., :3], np.ones(pixels.shape[:2]))


def bare(empty, corners):
    """The table once the album has slid aside: planks where the sleeve lay."""
    mask = Image.new('L', empty.shape[1::-1])
    ImageDraw.Draw(mask).polygon(corners, fill=255)
    covered = blur(np.asarray(mask.filter(ImageFilter.MaxFilter(25)), np.float32)/255, 7)[..., None]
    # The lamplight there continues what falls on the planks around it.
    y, x = np.mgrid[-1:1:empty.shape[0]*1j, -1:1:empty.shape[1]*1j]
    terms = np.stack([np.ones_like(x), x, y, x*y, x*x, y*y], axis=-1)
    clear = covered[..., 0] < .02
    fit = np.linalg.lstsq(terms[clear][::7], np.log(np.maximum(empty.mean(axis=2), 2))[clear][::7], rcond=None)[0]
    lamp = np.exp(terms @ fit)
    return empty*(1-covered)+desk(empty)/88*lamp[..., None]*covered


def desk(empty):
    """The same table without the album, to carry on past the picture's edge."""
    width = empty.shape[1]
    left, right = int(.215*width), int(.785*width)
    x = np.arange(width)

    def fold(at, low, high):  # mirror back and forth inside one bare panel
        span = high-low
        at = (at-low) % (2*span)
        return low+np.where(at < span, at, 2*span-at).astype(int).clip(0, span-1)

    first, second = empty[:, fold(x, 0, left)], empty[:, fold(x, right, width)]
    # Even out the lamp's falloff so the panels join.
    def level(image):
        glow = Image.fromarray(image.mean(axis=2).clip(0, 255).astype(np.uint8)).resize((8, 5), Image.Resampling.BOX)
        glow = np.asarray(glow.resize((width, image.shape[0]), Image.Resampling.BICUBIC)).astype(np.float32)
        return image/np.maximum(glow[..., None], 12)*88

    mix = np.clip((x/width-.40)/.20, 0, 1)[None, :, None]
    return level(first)*(1-mix)+level(second)*mix


def hands(installation, output, ffmpeg):
    movies = installation/MOVIES
    choices = stills(ffmpeg, movies/'attract_mode.bik', HANDS_AT-.15, 30)
    best = max(range(len(choices)), key=lambda i: sharpness(choices[i]))
    held = choices[best].astype(np.float32)
    empty = stills(ffmpeg, movies/'title-newgame.bik', 0, 1)[0].astype(np.float32)
    height, width = held.shape[:2]
    x = np.arange(width)/width
    core = filmed.outline()
    matte = blur(core.astype(np.float32), 1.2)
    # Extend skin colour past the outline so a slightly wider 3D hand never
    # picks up wood along its silhouette.
    inside = blur(core.astype(np.float32), 2.5) > .93
    fill, weight = held*inside[..., None], inside.astype(np.float32)
    result, known = fill.copy(), weight.copy()
    for radius in (4, 10, 24, 60, 140):
        soft = np.dstack([spread(fill[..., c], radius) for c in range(3)])
        amount = spread(weight, radius)
        usable = (known < .5) & (amount > .004)
        result[usable] = soft[usable]/amount[usable][:, None]
        known[usable] = 1
    result[known < .5] = result[inside].mean(axis=0)
    wide = blur(core.astype(np.float32), 26)
    rgba(output/'held.rgba', held, matte)
    rgba(output/'table.rgba', empty, wide)
    rgba(output/'skin.rgba', result, matte)
    rgba(output/'wood.rgba', desk(empty), np.ones((height, width)))
    rgba(output/'bare.rgba', bare(empty, SLEEVE[0][1]), np.ones((height, width)))
    sleeve(output, [(stills(ffmpeg, movies/source, 0, 1)[0], corners) for source, corners in SLEEVE])
    places = dict(held_at=round(HANDS_AT-.15+(best+1)*1001/30000, 4))
    for name, side in (('left', x < .5), ('right', x >= .5)):
        ys, xs = np.nonzero(core & side)
        if len(ys) < 5000:
            raise ValueError('Could not find both filmed hands')
        top = ys.min()
        places[name] = dict(tip=[float(xs[ys < top+12].mean()/width), float(top/height)], area=len(ys))
    return places


def index(installation):
    found = {}
    for header in sorted((installation/'Win/Packs').glob('*.~h')):
        for entry in resources(header):
            found.setdefault((entry['type'], entry['name']), entry)
    return found


class Textures:
    def __init__(self, entries):
        self.entries, self.slots, self.blobs = entries, {}, []

    def get(self, name, limit):
        if not name or ('Texture', name) not in self.entries:
            return -1
        if name not in self.slots:
            raw = extract(self.entries[('Texture', name)])
            image = Image.open(io.BytesIO(raw[raw.index(b'DDS '):])).convert('RGBA')
            scale = min(1, limit/max(image.size))
            if scale < 1:
                image = image.resize([max(1, round(v*scale)) for v in image.size], Image.Resampling.LANCZOS)
            self.slots[name] = len(self.blobs)
            self.blobs.append(struct.pack('<2I', *image.size)+image.tobytes())
        return self.slots[name]


def stage(entries, output, log=print):
    meshes, instances, models = [], [], {}
    textures = Textures(entries)
    temporary = output/'stage.mesh'
    try:
        for name, scale, place, yaw in STAGE:
            if name not in models:
                temporary.write_bytes(extract(entries[('Mesh', name)]))
                first = len(meshes)
                for sub in rig.mesh(temporary, 4000):
                    material = entries.get(('Material', sub['material']))
                    text = extract(material).decode('ascii', 'ignore') if material else ''
                    value = lambda key: (re.findall(r'[;{]'+key+r'=@?([^;]*);', text) or [''])[0]
                    colour = [float(v) for v in re.findall(r'[-\d.]+', value('DiffuseColor'))][:3] or [1, 1, 1]
                    beam = bool(re.search(r'cone|spotlightbeam|lightbeam|lightray', sub['material'], re.I))
                    diffuse = textures.get(value('DiffuseTexture'), 1024)
                    normal = textures.get(value('Normal1Texture'), 1024)
                    gloss = textures.get(value('GlossTexture'), 512)
                    shine = ([float(v) for v in re.findall(r'[-\d.]+', value('SpecularColor'))]+[0, 0, 0])[:3]
                    chrome = 'chrome' in sub['material'].lower() or bool(value('EnvironmentMapTexture'))
                    glow = 'light_tintable' in sub['material'].lower() and not beam
                    kind = 1 if beam else 2 if glow else 0
                    meshes.append((sub, (diffuse, normal, gloss), kind, colour+[1.0 if chrome else 0.0], shine))
                models[name] = (first, len(meshes)-first, min(float(m[0]['p'][:, 1].min()) for m in meshes[first:]))
                log(f"Stage: {name.rsplit('/', 1)[-1]} ({len(meshes)-first} surfaces)")
            first, count, floor = models[name]
            c, s = math.cos(math.radians(yaw))*scale, math.sin(math.radians(yaw))*scale
            instances.append(struct.pack('<2I16f', first, count, c, 0, -s, 0, 0, scale, 0, 0, s, 0, c, 0,
                                         place[0], place[1]-floor*scale, place[2], 1))
    finally:
        temporary.unlink(missing_ok=True)
    with (output/'stage.cache').open('wb') as stream:
        stream.write(b'BLVSTG02'+struct.pack('<3I', len(textures.blobs), len(meshes), len(instances)))
        for blob in textures.blobs:
            stream.write(blob)
        for sub, maps, kind, colour, shine in meshes:
            count, triangles = len(sub['p']), sub['triangles']
            stream.write(struct.pack('<3iI7f2I', *maps, kind, *colour, *shine, count, triangles.size))
            v = np.zeros(count, dtype=[('p', '<f4', 3), ('n', '<f4', 3), ('uv', '<f4', 2), ('w', '<f4', 4), ('j', '<u4', 4)])
            v['p'], v['n'], v['uv'] = sub['p'], sub['n'], sub['uv']
            stream.write(v.tobytes())
            stream.write(triangles.astype('<u4').tobytes())
        stream.write(b''.join(instances))
    log(f'Stage: {len(meshes)} surfaces, {len(textures.blobs)} textures, '
        f'{sum(len(m[0]["triangles"]) for m in meshes)} triangles')


def sounds(output):
    """Original effects for the moments the game's films have no sound for."""
    rate, random = 48000, np.random.default_rng(7)

    def band(length, low, high):
        spectrum = np.fft.rfft(random.standard_normal(int(length*rate)))
        f = np.fft.rfftfreq(int(length*rate), 1/rate)
        spectrum *= 1/(1+(low/np.maximum(f, 1))**4)/(1+(f/high)**4)
        sound = np.fft.irfft(spectrum, int(length*rate))
        return sound/np.abs(sound).max()

    def place(track, at, sound, gain):
        start = int(at*rate)
        end = min(len(track), start+len(sound))
        track[start:end] += sound[:end-start]*gain

    def boom(length, pitch):
        t = np.arange(int(length*rate))/rate
        return np.sin(2*np.pi*(pitch*t+pitch*.09*(1-np.exp(-t*16))*1.6))*np.exp(-t*3.4)*np.minimum(1, t*900)

    def clank():
        t = np.arange(int(.9*rate))/rate
        tone = sum(np.sin(2*np.pi*f*t+f)*np.exp(-t*d) for f, d in ((417, 9), (1033, 13), (1571, 17), (2690, 24), (3911, 33)))
        return tone/4+band(.9, 900, 6000)*np.exp(-t*60)

    def write(name, track):
        track = np.tanh(track*1.15)*.86
        echo = np.zeros_like(track)
        for delay, gain in ((.031, .20), (.047, .16), (.083, .11), (.127, .07)):
            n = int(delay*rate)
            echo[n:] += track[:-n]*gain
        left, right = track+echo, track+np.roll(echo, 300)
        data = (np.clip(np.stack([left, right], 1)*.8, -1, 1)*32767).astype('<i2')
        with wave.open(str(output/name), 'wb') as file:
            file.setnchannels(2)
            file.setsampwidth(2)
            file.setframerate(rate)
            file.writeframes(data.tobytes())

    peel = np.zeros(int(1.6*rate))
    t = np.arange(int(1.3*rate))/rate
    crackle = band(1.3, 1500, 9000)*(random.random(len(t)) > .985)*3.5
    place(peel, 0, (band(1.3, 350, 3200)*.55+crackle)*np.minimum(1, t*7)*np.exp(-t*2.6), .8)
    place(peel, .10, boom(1.2, 46), .55)
    write('peel.wav', peel)
    pull = np.zeros(int(4.2*rate))
    t = np.arange(int(3.95*rate))/rate
    rise = (t/3.95)**2.2
    place(pull, 0, band(3.95, 90, 700)*rise, .8)
    place(pull, 0, band(3.95, 900, 5000)*rise**2, .45)
    place(pull, 0, np.sin(2*np.pi*(38*t+9*t*t))*rise, .35)
    write('pull.wav', pull)
    arrive = np.zeros(int(5*rate))
    for index, beat in enumerate(BEATS):
        place(arrive, beat, boom(2.2, 52-index*5), .95+.1*index)
        place(arrive, beat, clank(), .42)
    for beat in BEATS[1:]:
        t = np.arange(int(1.9*rate))/rate
        place(arrive, beat+.02, band(1.9, 60, 900)*np.minimum(1, t*18)*np.exp(-t*2.1), .8)
    write('arrive.wav', arrive)

    def string(pitch, length, damping=.996):
        """One plucked string: noise going round a loop that dulls it."""
        loop = random.uniform(-1, 1, int(rate/pitch))
        turns = int(length*rate/len(loop))+1
        rounds = [loop]
        for _ in range(turns):
            rounds.append((rounds[-1]*.52+np.roll(rounds[-1], 1)*.48)*damping)
        return np.concatenate(rounds)[:int(length*rate)]

    def chord(root, length, drive=7):
        """Root, fifth and octave through an overdriven amp."""
        mix = sum(string(root*ratio, length) for ratio in (1, 1.4983, 2, 2.004))
        lows = np.fft.rfft(np.tanh(mix*drive))
        f = np.fft.rfftfreq(int(length*rate), 1/rate)
        lows *= 1/(1+(70/np.maximum(f, 1))**4)/(1+(f/4200)**6)  # what a speaker cabinet lets out
        return np.fft.irfft(lows, int(length*rate))

    def jingle(length, count):
        track = np.zeros(int(length*rate))
        t = np.arange(int(.35*rate))/rate
        for _ in range(count):
            f = random.uniform(2600, 7800)
            place(track, random.uniform(0, length-.4)**1.3, np.sin(2*np.pi*f*t)*np.exp(-t*random.uniform(18, 40)), .22)
        return track

    poke = np.zeros(int(1.1*rate))
    place(poke, 0, boom(.3, 90), .5)
    place(poke, .01, jingle(1, 26), 1)
    write('poke.wav', poke)
    shades = np.zeros(int(1.2*rate))
    t = np.arange(int(.5*rate))/rate
    place(shades, 0, np.sin(2*np.pi*(1400*t+1500*t*t))*np.exp(-t*7), .35)
    place(shades, .05, jingle(1, 10), .8)
    write('shades.wav', shades)
    horns = np.zeros(int(5.2*rate))
    for at, root, length in ((0, 82.4, .30), (.30, 82.4, .16), (.46, 98, .32), (.78, 110, .32), (1.10, 82.4, 3.9)):
        t = np.arange(int(length*rate))/rate
        place(horns, at, chord(root, length)*np.minimum(1, (length-t)*18), .42)
        place(horns, at, boom(min(length, .5), 60), .5)
    place(horns, 1.10, band(2.6, 60, 900)*np.exp(-np.arange(int(2.6*rate))/rate*1.6), .7)
    write('horns.wav', horns)


def build(installation, output, ffmpeg=None, log=print):
    ffmpeg = ffmpeg or shutil.which('ffmpeg')
    if not ffmpeg:
        raise ValueError('ffmpeg is required to prepare the opening films')
    installation, output = Path(installation), Path(output)
    output.mkdir(parents=True, exist_ok=True)
    places = hands(installation, output, ffmpeg)
    model = filmed.load_rig(output.parent/'eddie.rigcache')
    with open(output/'pose.bin', 'wb') as file:
        for side, name in enumerate(('left', 'right')):
            _, maps, overlap = filmed.fit(model, side)
            if overlap < .8:
                raise ValueError('Eddie hand does not match the filmed hand')
            places[name]['overlap'] = round(overlap, 3)
            file.write(maps.astype('<f4').tobytes())
    log('Hands: '+json.dumps(places))
    films(installation, output, ffmpeg, places['held_at'])
    log('Films ready')
    sounds(output)
    entries = index(installation)
    stage(entries, output, log)
    import_guardian.build(entries, output, log)
    (output/'opening.json').write_text(json.dumps(dict(hands=places), indent=2))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path)
    parser.add_argument('--output', type=Path, default=Path('artifacts/eddie-rig/opening'))
    arguments = parser.parse_args()
    build(arguments.installation, arguments.output)
