"""Use full logical DVD digests for language selection, including converted CHDs."""
import csv
import hashlib
import json
import re
import tempfile
from pathlib import Path

def records(filename, label):
    prefix = label + "("
    for row in Path(__file__).with_name(filename).read_text("ascii").splitlines():
        if not (row.startswith(prefix) and row.endswith(")")):
            raise ValueError(f"invalid {label} record")
        yield next(csv.reader([row[len(prefix):-1]], skipinitialspace=True))


OPTIONS = {name: (key, default or None, choices.split())
           for name, key, default, choices in records("options.inc", "OPTION")}


def editions():
    for lang, name, disc, elf, sector, size in records("editions.inc", "EDITION"):
        yield lang, (name, disc, elf, int(sector), int(size))


EDITIONS = dict(editions())
DIGESTS = {lang: row[1] for lang, row in EDITIONS.items()}
LABELS = {lang: row[0] for lang, row in EDITIONS.items()}


def build_version(root):
    version = (root / "linux/version").read_text("ascii")
    if not re.fullmatch(r"[1-9][0-9]{0,9}\n", version):
        raise ValueError("invalid compatibility version")
    return version.strip()


def verified_edition(disc, elf):
    for lang, (_, expected, program, _, _) in EDITIONS.items():
        if disc == expected and elf == program:
            return lang
    raise ValueError("unrecognized logical disc and executable pair")


def identity(path):
    stat = path.stat()
    return [stat.st_dev, stat.st_ino, stat.st_size, stat.st_mtime_ns, stat.st_ctime_ns]


def save(path, text):
    with tempfile.TemporaryDirectory(dir=path.parent) as directory:
        tmp = Path(directory) / "new"
        tmp.write_text(text)
        tmp.replace(path)


def fingerprint(path, work):
    path = path.resolve()
    cache = work / "fingerprints"
    cache.mkdir(exist_ok=True)
    key = hashlib.sha256(str(path).encode()).hexdigest()
    record = cache / key
    before = identity(path)
    if record.exists():
        data = json.loads(record.read_text())
        if data["identity"] == before:
            return data["sha256"]
    with path.open("rb") as fp:
        digest = hashlib.file_digest(fp, "sha256").hexdigest()
    if before != identity(path):
        raise ValueError("disc changed during identification")
    save(record, json.dumps({"identity": before, "sha256": digest}))
    return digest
