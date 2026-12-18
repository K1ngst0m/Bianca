"""Find an item in an existing Japanese PC segment. No game calls or writes."""
import argparse
import json
from pathlib import Path
import struct
import unicodedata
import subprocess

from observe import bound_view, party, snapshot

# Search hints only. The item names themselves come from the verified state.
ALIASES = {
    "ribbon": "biankanoribon", "mirror": "ra-nokagami", "wing": "kimeranotsubasa",
    "herb": "yakusou", "holy-water": "seisui", "key": "kagi", "map": "chizu",
    "zenithian-sword": "tenkuunotsurugi", "torch": "taimatsu", "boomerang": "bu-meran",
    "lamp": "ranpu", "hat": "boushi", "sword": "tsurugi", "father": "papasu",
}
LOCAL_ALIASES = Path(__file__).resolve().parents[1] / ".local/invest/pockets-aliases.json"
ITEMS = 0x7526E0


def romanize(text):
    """Produce searchable Latin labels for kana, retaining long vowels as hyphens."""
    parts = []
    double = False
    for c in unicodedata.normalize("NFKC", text):
        name = unicodedata.name(c, "")
        if name == "KATAKANA-HIRAGANA PROLONGED SOUND MARK":
            part = "-"
        elif name.startswith(("HIRAGANA LETTER ", "KATAKANA LETTER ")):
            token = name.split()[-1].lower()
            small = " SMALL " in name
            if small and token == "tu":
                double = True
                continue
            part = {"si": "shi", "ti": "chi", "tu": "tsu", "hu": "fu",
                    "zi": "ji", "di": "ji", "du": "zu"}.get(token, token)
            if small and parts and token in ("ya", "yu", "yo") and parts[-1].endswith("i"):
                stem = parts.pop()[:-1]
                part = stem + (part[1:] if stem.endswith(("sh", "ch", "j")) else part)
            elif small and parts and token in "aiueo" and parts[-1].endswith("e"):
                part = parts.pop()[:-1] + part
        else:
            part = c if c.isascii() else f"[U+{ord(c):04X}]"
        parts.append((part[:1] if double else "") + part)
        double = False
    return "".join(parts)


def search_terms(terms):
    aliases = ALIASES.copy()
    if LOCAL_ALIASES.is_file():
        aliases.update(json.loads(LOCAL_ALIASES.read_text(encoding="utf-8")))
    return [romanize(aliases.get(t.lower(), t)).lower() for t in terms]


def label(ram, address, width):
    raw, end, _ = bytes(ram[address:address+width]).partition(b'\0')
    if not end or not raw:
        raise ValueError(f'unknown name layout at {address:#x}')
    name = raw.decode('cp932')
    if not all(c.isprintable() or c.isspace() and unicodedata.category(c) == "Zs" for c in name):
        raise ValueError(f'unexpected text at {address:#x}')
    return romanize(name)


def item_name(ram, number):
    if not 0 < number < 260:
        raise ValueError(f'unknown item {number}')
    return label(ram, ITEMS + 160*number, 24)


def inventories(ram):
    team = party(ram)
    if not team or label(ram, 0x79ADFC, 10) != 'fukuro' or label(ram, ITEMS, 24) != 'nashi':
        raise ValueError('cannot confirm the party or JP inventory tables')
    for index, row in enumerate(team, 1):
        base = 0x788030 + 0x15C*row['slot']
        owner = f"{index} {label(ram, base+0x3A, 10)}"
        items = struct.unpack_from('<12H', ram, base+0x108)
        yield owner, base, items, [1]*len(items)
    shared = struct.unpack_from('<260H', ram, 0x79AE06)
    counts = struct.unpack_from('<260H', ram, 0x79B00E)
    n = shared.index(0) if 0 in shared else len(shared)
    if any(not 1 <= q <= 99 for q in counts[:n]):
        raise ValueError('unverified bag quantities')
    yield 'Bag', None, shared[:n], counts[:n]


def battle_choice(ram, bags):
    # Two columns of three. Reject stale cursor data unless the visible list also matches.
    if bound_view(ram) != 'battle':
        return None
    cell, page = struct.unpack_from('<H2xH', ram, 0x747EB0)
    if cell >= 6 or page > 1:
        return None
    idx = page*6 + (cell % 3)*2 + cell//3
    matches = []
    for owner, base, items, _ in bags:
        if base is None or not items[idx]:
            continue
        shown = struct.unpack_from('<6H', ram, base+0xE8)
        if tuple(x & 0x7FFF for x in shown) == items[page*6:page*6+6]:
            matches.append((owner, idx))
    return matches[0] if len(matches) == 1 else None


def locate(segment, terms):
    proof, ram = snapshot(segment)
    bags = list(inventories(ram))
    selected = battle_choice(ram, bags)
    view = bound_view(ram)
    print(f"{segment}  f{proof['end']}  {view}")
    if selected:
        owner, idx = selected
        number = next(v[idx] for o, _, v, _ in bags if o == owner)
        print(f"Possible battle cursor  {owner}  slot {idx+1} {item_name(ram, number)}")
    hits = 0
    for owner, base, items, counts in bags:
        line = []
        for i, (number, q) in enumerate(zip(items, counts)):
            if not number:
                continue
            name = item_name(ram, number)
            if terms and not any(t in name.lower() or t == f'#{number}' for t in terms):
                continue
            mark = '*' if selected == (owner, i) else ''
            where = f'{i+1:02}' if base else f'{i+1:02}×{q}'
            if base and view == "battle" and (terms or selected):
                where += f'[page {i//6+1}, row {i%6//2+1}, {("left", "right")[i%2]}]'
            line.append(f'{mark}{where} {name}')
            hits += 1
        if line:
            print(owner + '  ' + '  '.join(line))
    if not hits:
        print('No match in the party or bag. Try a name fragment or omit the search terms.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('segment')
    parser.add_argument('terms', nargs='*', help='Match a name fragment, #itemID or English alias, e.g. ribbon, wing, mirror.')
    args = parser.parse_args()
    try:
        locate(args.segment, search_terms(args.terms))
    except (OSError, ValueError, KeyError, struct.error, subprocess.CalledProcessError) as error:
        parser.error(str(error))
