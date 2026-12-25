"""Read a character animation from a locally owned Brütal Legend installation.

Layout read from the retail sampler (0x419500, 0x427bd0, 0x6871e0). A clip is a
run of blocks. Each block opens with one pose, marks with one bit per bone and
frame where that bone has a further key, then lists those keys in order. The
next block's opening pose closes the last span.
"""
import struct

import numpy as np

KEY = 6  # bytes in a packed rotation, and in three half floats
ROTATION, SCALE, POSITION = range(3)


def aligned(count, step):
    return (count+step-1)//step*step


def rotations(data, at, count):
    """Big endian: three signed 15-bit parts, then which part was left out."""
    raw = np.frombuffer(data, np.uint8, count*KEY, at).reshape(count, KEY)
    word = np.zeros(count, np.uint64)
    for column in raw.T:
        word = word << np.uint64(8) | column.astype(np.uint64)
    parts = np.stack([(word >> np.uint64(shift) & np.uint64(0x7fff)).astype(np.float32)
                      for shift in (32, 17, 2)], 1)
    parts = (parts-16383)*(2**.5/32767)
    whole = np.zeros((count, 4), np.float32)
    left_out = (word & np.uint64(3)).astype(int)
    kept = np.arange(4)[None] != left_out[:, None]
    whole[kept] = parts.ravel()
    whole[~kept] = np.sqrt(np.clip(1-(parts**2).sum(1), 0, 1))
    return whole


def vectors(data, at, count):
    return np.frombuffer(data, '<f2', count*3, at).reshape(count, 3).astype(np.float32)


READ = rotations, vectors, vectors


def between(marked, keys, opening, closing):
    """One bone at every frame of a block, straight lines between its keys."""
    times = np.concatenate([[0], np.flatnonzero(marked)+1, [len(marked)+1]])
    points = np.vstack([opening, keys, closing])
    if points.shape[1] == 4:
        for i in range(1, len(points)):  # turn the short way round
            points[i] *= -1 if points[i] @ points[i-1] < 0 else 1
    return np.stack([np.interp(np.arange(len(marked)+1), times, axis) for axis in points.T], 1)


def clip(data):
    """Return frames per second, bone indices, and [rotation, scale, position].

    Each channel is frames x bones x components, NaN where the clip leaves that
    bone at rest.
    """
    u16 = lambda at: struct.unpack_from('<H', data, at)[0]
    u32 = lambda at: struct.unpack_from('<I', data, at)[0]
    bones = list(data[14:14+data[12]])
    base = data.index(b'dnap')
    if data[base+0x1c:base+0x20] != b'\2\1\1\1':
        raise ValueError('Unsupported animation packing')
    rate = struct.unpack_from('<f', data, base+8)[0]
    frames, blocks = u16(base+16), u16(base+22)
    pointer = lambda field: base+field+u32(base+field)
    sizes, spans, *fixed_at = (pointer(0x44+4*i) for i in range(5))
    fixed, moving = [], []
    cursor = base+0x60
    for tracks, counts in ((fixed, 0x34), (moving, 0x36)):
        for channel in range(3):
            count = u16(base+counts+4*channel)
            tracks.append(np.frombuffer(data, '<u2', count, cursor))
            cursor += 2*aligned(count, 4 if channel else 8)

    result = []
    for channel, read in enumerate(READ):
        track = np.full((frames, len(bones), 3 if channel else 4), np.nan, np.float32)
        track[:, fixed[channel]] = read(data, fixed_at[channel], len(fixed[channel]))
        result.append(track)

    def opening(block):
        """Where the block starts, and the pose it opens with."""
        head = base+u32(sizes+block*8+4)
        at, poses = head+u16(head+0x22), []
        for channel, read in enumerate(READ):
            poses.append(read(data, at, len(moving[channel])))
            at += u16(head+2*channel)
        return head, at+u16(head+6)+data[head+8]+data[head+9], poses

    head, at, poses = opening(0)
    for block in range(blocks):
        start, length = struct.unpack_from('<2H', data, spans+block*4)
        if block+1 == blocks:
            for channel in range(3):
                result[channel][start:, moving[channel]] = poses[channel]
            break
        following = opening(block+1)
        marks = []
        for channel in range(3):
            size = u16(head+10+2*channel)
            bits = np.unpackbits(np.frombuffer(data, np.uint8, size, at))
            marks.append(bits[:len(moving[channel])*length].reshape(-1, length))
            at += size
        at += u16(head+16)+data[head+18]+data[head+19]
        for channel, read in enumerate(READ):
            keys = read(data, at, int(marks[channel].sum()))
            at += u16(head+20+2*channel)
            used = 0
            for track, bone in enumerate(moving[channel]):
                count = int(marks[channel][track].sum())
                result[channel][start:start+length+1, bone] = between(
                    marks[channel][track], keys[used:used+count], poses[channel][track], following[2][channel][track])
                used += count
        head, at, poses = following
    result[ROTATION] /= np.linalg.norm(result[ROTATION], axis=2, keepdims=True)
    return rate, bones, result
