"""Resolve pinned open-font inputs on the build host only."""

import hashlib
import os
from pathlib import Path
import subprocess
import tempfile


def verify(path, expected):
    if not path.is_file():
        return False
    with path.open("rb") as data:
        return hashlib.file_digest(data, "sha256").hexdigest() == expected


def prepare(folder):
    fonts = folder / "fonts"
    fonts.mkdir(parents=True, exist_ok=True)
    for row in Path(__file__).with_name("ui-fonts.lock").read_text().splitlines():
        expected, name, url = row.split()
        path = fonts / name
        if verify(path, expected):
            continue
        if os.environ.get("BIANCA_FONT_DIR"):
            raise ValueError(f"Missing or unexpected local font {path}")
        with tempfile.TemporaryDirectory(dir=folder) as work:
            partial = Path(work) / name
            subprocess.run(["curl", "-fLsS", "--retry", "3", url, "-o", partial], check=True)
            if not verify(partial, expected):
                raise ValueError(f"Font checksum mismatch for {name}")
            partial.replace(path)


if __name__ == "__main__":
    prepare(Path(os.environ["XDG_DATA_HOME"]))
