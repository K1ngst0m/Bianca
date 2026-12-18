"""Compare existing JP branches from the same parent without executing the game."""
import argparse
import hashlib
import json
import math
import re
import subprocess
from collections import defaultdict
from observe import DISC, ROOT, observe, segment

DIRECTIONS = {'up':'↑', 'down':'↓', 'left':'←', 'right':'→'}


def proof(name):
    row = json.loads((segment(name) / 'proof.json').read_text())
    if row['id'] != name or row['source'] != DISC:
        raise ValueError('not a matching JP segment')
    return row


def branches(prefix):
    # Proofs only. Do not decompress other maps or start an indexed database.
    result = defaultdict(list)
    for d in ROOT.iterdir():
        if not d.name.startswith(prefix):
            continue
        try:
            entry = proof(d.name)
        except (OSError, ValueError, KeyError):
            continue
        result[entry['parent']].append(entry)
    return result


def buttons(entry):
    raw = (segment(entry['id']) / 'input.txt').read_bytes()
    if hashlib.sha256(raw).hexdigest() != entry['input']:
        raise ValueError('input hash mismatch')
    down, events = {}, []
    for line in raw.decode('ascii').splitlines():
        if not line.strip():
            continue
        tick, key, edge = line.split()
        if edge == 'down' and key not in down:
            down[key] = int(tick)
        elif edge == 'up' and key in down and int(tick) >= down[key]:
            start = down.pop(key)
            events.append((start, DIRECTIONS.get(key, key), int(tick)-start))
        else:
            raise ValueError('unexpected input edge')
    if down:
        raise ValueError('incomplete input')
    groups = defaultdict(list)
    for tick, key, duration in sorted(events):
        groups[tick, duration].append(key)
    return ' '.join(f"+{t}:{''.join(keys)}×{n}" for (t,n), keys in sorted(groups.items())) or '—'


def point(row):
    place = row.get('map') or row['view']
    if row.get('load_map') and row['map'] != row['load_map']:
        place += '→' + row['load_map']
    if 'xyz' in row:
        x,y,z = row['xyz']
        return f'{place} X{x:g} Z{z:g} Y{y:g}'
    if row.get('world'):
        world = row['world']
        return f"{place} X{world['x']:g} angle {world['angle_deg']:g}°"
    return place


def compare(start, end):
    result = []
    if start['map'] and start['map'] == end['map'] and start.get('xyz') and end.get('xyz'):
        x,y,z = [b-a for a,b in zip(start['xyz'], end['xyz'])]
        result.append(f'ΔXZ({x:+.1f},{z:+.1f}) Y{y:+.1f}')
        if math.hypot(x,z)<0.05 and abs(y)<0.05:
            before, after = start.get('facing_xz'), end.get('facing_xz')
            result.append('turned in place' if before and after and before != after else 'same endpoint')
    elif start.get('world') and end.get('world'):
        a,b=start['world'],end['world']
        angle=(b['angle_deg']-a['angle_deg']+180)%360-180
        result.append(f"ΔX{b['x']-a['x']:+.1f} Δangle {angle:+.2f}°")
    elif start['map'] and end['map'] and start['map']!=end['map']:
        result.append('map change')
    if end.get('hint') == 'encounter transition candidate':
        result.append('possible encounter transition')
    if end.get('warning'):
        result.append('unsettled scene')
    if end.get('message'):
        result.append('message state '+str(end['message']))
    return ' '.join(result)


def show(root, depth=1, prefix=''):
    origin = proof(root)
    choices = branches(prefix)
    first = observe(root)
    print(f"{root} f{first['frame']} {point(first)}")
    def descend(parent, start, level):
        for row in sorted(choices[parent['id']], key=lambda e:(e['end'], e['id'])):
            label = '  '*level + row['id']
            try:
                if (parent['end'], parent['state'], parent['card']) != (row['start'], row['start_state'], row['start_card']):
                    raise ValueError('parent boundary mismatch')
                end = observe(row['id'])
                print(f"{label} f{end['frame']} {buttons(row)} ⇒ {point(end)} {compare(start,end)}".rstrip())
            except (ValueError, OSError, KeyError, subprocess.CalledProcessError) as error:
                print(label, 'unverified', error)
                continue
            if level<depth:
                descend(row, end, level+1)
    descend(origin, first, 1)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('root', help='List branches from this existing segment')
    cli.add_argument('--depth', type=int, choices=(1,2,3), default=1)
    cli.add_argument('--prefix', help='Filter child names by prefix (default: root prefix before first digit, empty string: all)')
    args = cli.parse_args()
    prefix = re.sub('[0-9].*$', '', args.root) if args.prefix is None else args.prefix
    try:
        show(args.root, args.depth, prefix)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        cli.error(str(error))
