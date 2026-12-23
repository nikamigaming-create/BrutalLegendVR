"""Pose Eddie's hands exactly over the filmed pair.

The opening lifts the player's hands out of a photograph. For that to read as
one hand rather than a cut, Eddie's palm, finger spread and thumb must first
match the hand in the picture. The film never changes, so the outline and the
joints are traced from that one frame; this maps the locally built rig on to
them. The host blends from the result to the tracked hand as the hand rises.
"""
import struct

import numpy as np
from PIL import Image, ImageDraw

FRAME = 1280, 720
METRES = .672/1280  # AlbumOpening::Width across the picture
FINGERS = 'Thumb1', 'Index1', 'Middle1', 'Ring1', 'Pinky1'
HAND_LENGTH = .21  # blvr_rig::HandLengthMeters

# Traced in film pixels, left hand then right.
OUTLINE = (
    [(-4, 724), (-4, 636), (8, 560), (17, 500), (27, 450), (31, 415), (40, 394), (50, 390), (60, 398), (63, 408),
     (65, 375), (72, 347), (82, 337), (93, 343), (97, 352), (97, 322), (104, 309), (113, 305), (124, 314), (130, 334),
     (133, 337), (143, 330), (154, 338), (162, 362), (169, 395), (178, 440), (186, 478), (195, 512), (201, 540),
     (208, 512), (219, 487), (236, 467), (256, 458), (270, 459), (277, 466), (274, 478), (258, 502), (243, 535),
     (228, 575), (208, 612), (182, 648), (157, 674), (136, 700), (124, 724)],
    [(1132, 724), (1112, 700), (1088, 676), (1066, 648), (1046, 618), (1030, 588), (1014, 558), (1006, 530),
     (1005, 504), (1010, 490), (1019, 486), (1032, 491), (1043, 508), (1052, 531), (1057, 548), (1059, 500),
     (1064, 445), (1071, 392), (1079, 352), (1088, 340), (1099, 338), (1107, 350), (1109, 335), (1116, 314),
     (1127, 305), (1140, 311), (1148, 332), (1151, 342), (1160, 331), (1171, 336), (1179, 356), (1187, 388),
     (1190, 392), (1199, 379), (1211, 383), (1221, 405), (1230, 445), (1243, 488), (1258, 545), (1272, 605),
     (1284, 640), (1284, 724)])
# Finger tips and the joints they turn on, thumb to little finger, then wrist.
TIPS = ([(272, 462), (145, 332), (112, 307), (82, 339), (50, 392)],
        [(1013, 487), (1099, 340), (1127, 307), (1161, 333), (1200, 381)])
JOINTS = ([(156, 622), (166, 516), (121, 508), (80, 512), (42, 526), (66, 662)],
          [(1104, 622), (1087, 512), (1135, 506), (1177, 512), (1216, 526), (1212, 662)])


def outline():
    """Exactly the filmed hands, as a film-sized boolean picture."""
    image = Image.new('L', (FRAME[0]*2, FRAME[1]*2))
    for points in OUTLINE:
        ImageDraw.Draw(image).polygon([(x*2, y*2) for x, y in points], fill=255)
    return np.asarray(image.resize(FRAME, Image.Resampling.BOX)) > 127


def table(points):
    return (np.asarray(points, float)-[FRAME[0]/2, FRAME[1]/2])*METRES


def load_rig(path):
    with open(path, 'rb') as file:
        if file.read(8) != b'BLVRIG02':
            raise ValueError('Eddie rig cache version mismatch')
        bone_count, mesh_count = struct.unpack('<2I', file.read(8))
        names, parents, references = [], [], []
        for _ in range(bone_count):
            names.append(file.read(64).split(b'\0')[0].decode())
            parents.append(struct.unpack('<i', file.read(4))[0])
            references.append(np.frombuffer(file.read(64), '<f4').reshape(4, 4).astype(float))
        meshes = []
        for _ in range(mesh_count):
            group, vertices, indices = struct.unpack('<3I', file.read(12))
            texture = file.read(128).split(b'\0')[0].decode()
            colour = struct.unpack('<4f', file.read(16))
            raw = file.read(vertices*64)
            values = np.frombuffer(raw, '<f4').reshape(-1, 16).astype(float)
            joints = np.frombuffer(raw, '<u4').reshape(-1, 16)[:, 12:]
            triangles = np.frombuffer(file.read(indices*4), '<u4').reshape(-1, 3)
            if not group and texture == 'avatar.rgba' and colour[0] > .9:
                meshes.append((values[:, :3], values[:, 8:12], joints, triangles))
    return names, parents, np.array(references), meshes


class Hand:
    """Skin below one wrist, palm down, in palm-frame metres (x, z)."""
    def __init__(self, rig, side):
        names, parents, references, meshes = rig
        prefix = ('Lf_', 'Rt_')[side]
        at = lambda name: references[names.index(prefix+name)][3, :3]
        unit = lambda v: v/np.linalg.norm(v)
        z = unit(at('Wrist')-at('Middle1'))
        x = unit((1 if side == 0 else -1)*(at('Index1')-at('Pinky1')))
        y = unit(np.cross(z, x))
        frame = np.stack([np.cross(y, z), y, z])
        origin = at('Wrist')*.35+at('Middle1')*.65
        end = lambda finger: at(finger+'3')+(at(finger+'3')-at(finger+'2'))*.72
        scale = HAND_LENGTH/np.linalg.norm(end('Middle')-at('Wrist'))
        flat = lambda p: ((p-origin) @ frame.T*scale)[..., [0, 2]]

        def below(joint, name):
            root = names.index(prefix+name)
            while joint >= 0 and joint != root:
                joint = parents[joint]
            return joint == root

        self.side = side
        self.joints = np.array([flat(at(name)) for name in (*FINGERS, 'Wrist')])
        self.tips = np.array([flat(end(name[:-1])) for name in FINGERS])
        in_hand = np.array([below(i, 'Wrist') for i in range(len(names))])
        member = np.array([[below(i, name) for i in range(len(names))] for name in FINGERS], float)
        points, weights, triangles, base = [], [], [], 0
        for position, weight, joints, index in meshes:
            keep = (in_hand[joints]*weight).sum(1) > .5
            triangles.append(index[keep[index].all(1)]+base)
            points.append(flat(position))
            weights.append(np.stack([(member[f][joints]*weight).sum(1) for f in range(5)], 1))
            base += len(position)
        self.points, self.weights = np.concatenate(points), np.concatenate(weights)
        self.triangles = np.concatenate(triangles)
        for f in range(5):  # the skin reaches past the last bone
            ray = self.tips[f]-self.joints[f]
            ray /= np.linalg.norm(ray)
            reach = ((self.points-self.joints[f]) @ ray)[self.weights[:, f] > .6]
            self.tips[f] = self.joints[f]+ray*reach.max()

    def pose(self, thickness=(.8,)*5):
        """Six 3x2 maps from the palm frame to the table: palm, then fingers."""
        joints, tips = table(JOINTS[self.side]), table(TIPS[self.side])
        known = np.column_stack([self.joints, np.ones(6)])
        palm = np.linalg.lstsq(known, joints, rcond=None)[0]
        middle = joints[1:].mean(0)  # fill the palm's traced width
        palm[:, 0] = (palm[:, 0]-[0, 0, middle[0]])*1.10+[0, 0, middle[0]]
        maps = [palm]
        for f in range(5):
            # Turn on the matched knuckle, reach the filmed tip.
            pivot, start = self.joints[f] @ palm[:2]+palm[2], self.joints[f]
            along, goal = self.tips[f]-start, tips[f]-pivot
            u, v = along/np.linalg.norm(along), goal/np.linalg.norm(goal)
            across = lambda d: np.array([-d[1], d[0]])
            linear = np.outer(u, v)*np.linalg.norm(goal)/np.linalg.norm(along)+np.outer(across(u), across(v))*thickness[f]
            maps.append(np.vstack([linear, pivot-start @ linear]))
        return np.array(maps)

    def place(self, maps):
        homogeneous = np.column_stack([self.points, np.ones(len(self.points))])
        palm = homogeneous @ maps[0]
        moved = palm.copy()
        for f in range(5):
            moved += self.weights[:, f:f+1]*(homogeneous @ maps[f+1]-palm)
        return moved

    def mask(self, maps, factor=1):
        pixels = (self.place(maps)/METRES+[FRAME[0]/2, FRAME[1]/2])*factor
        image = Image.new('L', (int(FRAME[0]*factor), int(FRAME[1]*factor)))
        draw = ImageDraw.Draw(image)
        for triangle in pixels[self.triangles]:
            draw.polygon([tuple(p) for p in triangle], fill=1)
        return np.asarray(image, bool)


def fit(rig, side):
    """Best finger thickness for this hand; returns (hand, maps, overlap)."""
    hand, factor = Hand(rig, side), .25
    target = outline()[::4, ::4].copy()
    half = target.shape[1]//2
    target[:, half:] &= side == 1
    target[:, :half] &= side == 0
    hand_rows = np.arange(target.shape[0])[:, None] < 150  # above the wrist
    score = lambda t: ((hand.mask(hand.pose(t), factor) ^ target) & hand_rows).sum()
    thickness = [.8]*5
    for _ in range(2):
        for f in range(5):
            options = [thickness[:f]+[value]+thickness[f+1:] for value in (.5, .58, .66, .74, .82, .92, 1.02)]
            thickness = min(options, key=score)
    maps = hand.pose(thickness)
    mask = hand.mask(maps, factor)
    return hand, maps, float((mask & target & hand_rows).sum()/((mask | target) & hand_rows).sum())
