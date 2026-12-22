"""Use full logical DVD digests for language selection, including converted CHDs."""
import hashlib
import json
import tempfile
from pathlib import Path

DIGESTS = {
    "ar": "3a73c85b79d038f6948ad09d5e8939246d9e9c3f132eab134bf9aef4abf9d55d",
    "ja": "d878416ff6f135de5ea98ef08f2b28e94f5705c75b86d2e1f360a2c86d1864a1",
    "en": "e51796e3677f6b5b96a9f3c90159d8cc2cc54d0dc607ac1ce314bffc32d2ce02",
    "zh": "9eeebaf246322b7c2fa0d4e3999a355f67bb97a85d8f83df43286066f7b3217c",
}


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


def register(iso, work):
    digest = fingerprint(iso, work)
    for lang, known in DIGESTS.items():
        if known == digest:
            save(work / f"{lang}.path", str(iso.resolve()))
            print(f"Registered {lang} ({digest})")
            return lang
