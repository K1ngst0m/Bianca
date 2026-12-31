#!/usr/bin/env python3
"""Exercise the Deck shortcut without running a game or changing user data."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

SOURCE = Path(__file__).resolve().parents[1] / 'linux/deck-launch.sh'


class DeckLaunch(unittest.TestCase):
    def test_complete_package_and_owned_data(self):
        with tempfile.TemporaryDirectory(prefix='Bianca launch ') as temp:
            base = Path(temp)
            (base / 'bin').mkdir()
            (base / 'recomplauncher').mkdir()
            entry = base / 'bin/recomplauncher'
            shutil.copy2(SOURCE, entry)
            image = base / 'recomplauncher/DQ5-v0.4.4-Linux-x64.AppImage'
            image.write_text('#!/usr/bin/env python3\nimport json,os,sys\n'
                             'print(json.dumps({"args":sys.argv[1:],"cwd":os.getcwd(),'
                             '"data_env":os.getenv("RECOMPLAUNCHER_DATA"),'
                             '"audio":os.getenv("SDL_AUDIODRIVER"),'
                             '"video":os.getenv("SDL_VIDEODRIVER")}))\n')
            image.chmod(0o700)
            env = {**os.environ, 'RECOMPLAUNCHER_DATA': '/wrong-profile'}
            env.pop('SDL_AUDIODRIVER', None)
            env['DISPLAY'] = ':1'
            for args in ([], ['--help'], ['--prepare'], ['--language', 'zh'], ['--font-style', 'ds'],
                         ['--translation', 'ds-en'], ['--translation=original']):
                result = subprocess.run([entry, *args], env=env, capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                actual = json.loads(result.stdout)
                self.assertEqual(actual['args'], [f'--data={base}/recomplauncher/recompdata',
                                                 *(args or ['--fullscreen', '--mode', 'hd', '--r3-speed'])])
                self.assertEqual(actual['cwd'], str(base / 'recomplauncher'))
                self.assertIsNone(actual['data_env'])
                self.assertEqual(actual['audio'], 'pulseaudio')
                self.assertEqual(actual['video'], 'x11')
            for args in (['--data=/other'], ['--data', '/other']):
                result = subprocess.run([entry, *args], capture_output=True)
                self.assertEqual(result.returncode, 2)
                self.assertEqual(result.stdout, b'')
            for version in ("0.4.3", "0.4.2", "0.4.1", "0.3.3", "0.3.2", "0.3.1", "0.3.0"):
                stable = image.with_name(f'DQ5-v{version}-Linux-x64.AppImage')
                image.rename(stable)
                result = subprocess.run([entry], env=env, capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                stable.rename(image)
            unpacked = image.with_name('dq5')
            shutil.copy2(image, unpacked)
            image.with_name('version').write_text('11\n')
            image.unlink()
            result = subprocess.run([entry, '--compat'], env=env, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(result.stdout)['args'][-1], '--compat')
            unpacked.unlink()
            result = subprocess.run([entry], capture_output=True)
            self.assertEqual(result.returncode, 69)


if __name__ == '__main__':
    unittest.main()
