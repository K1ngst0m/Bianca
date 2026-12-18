"""Collect upstream license files at packaging time, never on the player's PC."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import io
from pathlib import Path
import subprocess
import tarfile
import tomllib

out = Path('notices')
out.mkdir(exist_ok=True)


def fetch(url, checksum):
    data = subprocess.check_output(['curl', '-fsSL', '--retry', '3', url])
    if hashlib.sha256(data).hexdigest() != checksum:
        raise ValueError('Source checksum mismatch: ' + url)
    return data


def crate(info):
    name, version = info['name'], info['version']
    label = f'{name}-{version}'
    dest = out / 'crates' / (label + '.txt')
    if dest.exists():
        return
    url = f'https://static.crates.io/crates/{name}/{label}.crate'
    blob = fetch(url, info['checksum'])
    with tarfile.open(fileobj=io.BytesIO(blob),mode='r:gz') as archive:
        meta = tomllib.loads(archive.extractfile(label+'/Cargo.toml').read().decode())['package']
        content = [label, url, meta.get('license', ''), ', '.join(meta.get('authors', []))]
        for entry in archive:
            leaf = Path(entry.name).name.upper()
            if entry.isfile() and leaf.startswith(('LICENSE','LICENCE','COPYING','NOTICE','COPYRIGHT')):
                content += [entry.name, archive.extractfile(entry).read().decode('utf8', 'replace')]
    if len(content) == 4:
        print('No embedded text', label, meta.get('license'), meta.get('repository'))
    dest.write_text('\n'.join(content)+'\n')


if __name__ == '__main__':
    sources = {
        'objc2.txt': ('madsmtm/objc2/8852b424193ca41602281b3d7540d7c8ed51e49a/LICENSE.md','7f976f7e9cb2d87df7230606feb932c3f21ac0e664045a775b600046ff850c54'),
        'musl.txt': ('ifduyue/musl/master/COPYRIGHT','b870108ec5e7790e9f9919064f1b9421d62d5f9b0e6c230c6adf7ea2da62e97b'),
        'libfuse.txt': ('libfuse/libfuse/master/LGPL2.txt','dc626520dcd53a22f727af3ee42c770e56c97a64fe3adb063799d8ab032fe551'),
        'squashfuse.txt': ('vasi/squashfuse/master/LICENSE','9e909cc8a8ba27b1a649c964cf9eda37de911f3138c2b64e6d2f01703904ac13'),
        'zstd.txt': ('facebook/zstd/dev/LICENSE','7055266497633c9025b777c78eb7235af13922117480ed5c674677adc381c9d8'),
        'zlib.txt': ('madler/zlib/master/LICENSE','e32ff4e00d9d94930537635291da39e7e612703334bf6fde8c7f1686fe8a45a2'),
        'rust-std-Apache.txt': ('rust-lang/rust/master/LICENSE-APACHE','62c7a1e35f56406896d7aa7ca52d0cc0d272ac022b5d2796e7d6905db8a3636a'),
        'rust-std-MIT.txt': ('rust-lang/rust/master/LICENSE-MIT','b71bd43a069ca0641a9ecfe585ca7b3c53b5cc1608f8b68321168698e28b5ea1'),
        'fmt.txt': ('fmtlib/fmt/12.2.1/LICENSE','a65fcc5a1095fc33cc37e4fff69366e49d7e92f613558a2b95ed1b70e33758b4'),
        'runtime.txt': ('AppImage/type2-runtime/main/LICENSE','aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1'),
        'wgpu-Cargo.lock': ('gfx-rs/wgpu-native/v29.0.1.1/Cargo.lock','9f780c3e7e792c19ae22e708cf899eb177b5696c9ab61215c6ae235adcecbdb0'),
        'wgpu-native-LICENSE.APACHE': ('gfx-rs/wgpu-native/v29.0.1.1/LICENSE.APACHE','a6cba85bc92e0cff7a450b1d873c0eaa2e9fc96bf472df0247a26bec77bf3ff9'),
        'wgpu-native-LICENSE.MIT': ('gfx-rs/wgpu-native/v29.0.1.1/LICENSE.MIT','c7fea58d1cfe49634cd92e54fc10a9d871f4b275321a4cd8c09e449122caaeb4')
    }
    for name,(url,checksum) in sources.items():
        dest=out/name
        if not dest.exists() or hashlib.sha256(dest.read_bytes()).hexdigest()!=checksum:
            dest.write_bytes(fetch('https://raw.githubusercontent.com/'+url,checksum))
    (out/'crates').mkdir(exist_ok=True)
    with ThreadPoolExecutor(6) as pool:
        list(pool.map(crate, (p for p in tomllib.loads((out/'wgpu-Cargo.lock').read_text())['package'] if 'checksum' in p)))
