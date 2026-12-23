"""Bounded native line queries for a session started with BLVR_DIAGNOSTIC_RAYS.

The request runs in the game's camera callback. Hits describe line segments,
not full character/vehicle clearance. Never change actor transforms here.
"""
import argparse
import json
import math
from pathlib import Path
import time


def query(session, rays, timeout=5):
    session = Path(session)
    receipt = json.loads((session / 'receipt.json').read_text())
    if not 0 < len(rays) <= 64:
        raise ValueError('One request must contain 1..64 rays')
    if any(len(r) != 6 or any(not math.isfinite(v) or abs(v) > 100000 for v in r) for r in rays):
        raise ValueError('Each ray needs six finite, bounded endpoint coordinates')
    path = session / 'rays.request'
    request_id = time.time_ns()
    temporary = path.with_suffix('.new')
    temporary.write_text(f'{request_id} {len(rays)}\n' + '\n'.join(' '.join(map(str, r)) for r in rays))
    temporary.replace(path)
    result = Path(str(path) + '.result')
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            lines = result.read_text().splitlines()
            header = list(map(int, lines[0].split()))
        except (OSError, ValueError, IndexError):
            time.sleep(.05)
            continue
        if header[0] != request_id:
            time.sleep(.05)
            continue
        if header[1] != receipt['game_pid'] or header[4] != 1 or len(lines) != len(rays) + 1:
            raise RuntimeError('Native ray adapter rejected the request or session')
        hits = []
        for i, line in enumerate(lines[1:]):
            parts = line.split()
            index, status = map(int, parts[:2])
            values = list(map(float, parts[2:9]))
            if index != i or status not in (0, 1) or not all(math.isfinite(v) for v in values):
                raise RuntimeError('Native ray failed or returned invalid data')
            if not 0 <= values[0] <= 1:
                raise RuntimeError('Native hit fraction lies outside the segment')
            hits.append(dict(ray=rays[i], hit=bool(status), fraction=values[0],
                             position=values[1:4], normal=values[4:7],
                             material=int(parts[9]), actor=int(parts[10])))
        return dict(request_id=request_id, game_pid=header[1], thread_id=header[2],
                    filter=0x15, hits=hits)
    raise TimeoutError('No response from the native camera callback')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('session', type=Path)
    parser.add_argument('rays', type=Path, help='JSON array of six-coordinate rays')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    args.out.write_text(json.dumps(query(args.session, json.loads(args.rays.read_text())), indent=2))
