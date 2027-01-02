"""Check the freshly staged Windows player and create its RecompLauncher ZIP."""
from pathlib import Path
import hashlib
import json
import os
import re
import sys
import zipfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'linux'))
from audit import verify_crt, verify_launcher

tree = Path('Bianca')
manifest = json.loads((tree / 'recomplauncher.json').read_bytes())
version = (tree / 'version').read_text().strip()
expected = json.loads((root / 'recomplauncher.json').read_bytes())
expected['prepare']['done'] = ['{data}/game/' + f for f in ('ready-' + version, 'library-' + version, 'disc.iso', 'play.exe')]
if expected != manifest or not version.isdigit():
    raise ValueError('Incompatible prepare contract')
for action in ('prepare', 'start'):
    if 'dq5.exe' not in manifest[action]['program']:
        raise ValueError('Missing Windows entry')
verify_launcher(manifest)
verify_crt(tree, manifest)
for name in ('companions.bft', 'licenses/cartridge/sources.txt', 'licenses/cartridge/LZMA.txt',
             'licenses/cartridge/stb_image.txt', 'licenses/cartridge/cgltf.txt', 'licenses/ui-fonts.txt', 'licenses/toolchain/libffi.txt', 'licenses/toolchain/llvm-mingw.txt',
             'licenses/toolchain/mingw-w64-libraries/winpthreads/COPYING', 'licenses/SDL2.txt',
             'licenses/ps2-native-recomp.txt', 'licenses/wgpu-Cargo.lock', 'licenses/crt/source.tar.gz',
             'libexec/LICENSE.TXT', 'libexec/libps2runtime.a', 'libexec/icon.o', 'libexec/rewards.hpp', 'libexec/bin/clang++.exe',
             'libexec/bin/ld.lld.exe', 'libexec/libSDL2.a', 'libexec/libwgpu_native.a'):
    if not (tree / name).stat().st_size:
        raise ValueError('Missing component ' + name)
exe = {'dq5.exe', 'libexec/eerecomp.exe', 'libexec/vurecomp.exe', 'libexec/chdunpack.exe',
       'libexec/bin/clang++.exe', 'libexec/bin/clang-23.exe', 'libexec/bin/ld.lld.exe'}
top = {'companions.bft', 'fonts.bft', 'dq5.exe', 'PLAY.txt', 'NOTICE', 'version', 'keys.ini', 'display.wgsl',
       'recomplauncher.json', 'licenses', 'libexec', 'crt'}
if {p.name for p in tree.iterdir()} != top:
    raise ValueError('Unexpected top-level inventory')
output = Path('release/DQ5-v0.5.0-Windows-x64.zip')
output.parent.mkdir(exist_ok=True)
with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED, compresslevel=5) as z:
    for p in sorted(tree.rglob('*')):
        name = p.relative_to(tree).as_posix()
        if p.is_symlink() or set(p.parts) & {'.local', '.git', 'recompdata', 'cache', 'saves', 'gen'}:
            raise ValueError('Unexpected path ' + name)
        if p.is_dir():
            continue
        if p.suffix.lower() in {'.nds', '.7z', '.bchat', '.bwords', '.btext', '.glb', '.bmodel', '.bhd', '.msf', '.credits', '.iso', '.chd', '.elf', '.ps2', '.state', '.cpp', '.py', '.bat', '.cmd', '.sh', '.ps1'}:
            raise ValueError('Unexpected file ' + name)
        data = p.read_bytes()
        if p.suffix.lower() == '.exe':
            exe.remove(name)
            if data[:2] != b'MZ':
                raise ValueError('Not a Windows executable ' + name)
        if any(s in data for s in (os.fsencode(str(Path.home())+'/'), b'/mnt/ssd', b'/.local/run/')):
            raise ValueError('Private path ' + name)
        if b'\0' not in data[:8192] and re.search('[\u3400-\u9fff\uf900-\ufaff]', data.decode('utf8', 'ignore')):
            raise ValueError('Unexpected non-English text ' + name)
        z.writestr(zipfile.ZipInfo(name), data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=5)
if exe:
    raise ValueError(f'Missing programs {exe}')
with zipfile.ZipFile(output) as z:
    if z.testzip():
        raise ValueError('Corrupt ZIP')
    print(len(z.namelist()), 'entries')
print(hashlib.sha256(output.read_bytes()).hexdigest(), output)
