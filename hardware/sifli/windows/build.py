# SPDX-License-Identifier: GPL-2.0-only
"""Build a local, version-bound console utility. Inputs stay in the SDK build tree."""
from pathlib import Path
import hashlib
import json
import os
import subprocess
import sys
import zipfile

root = Path(sys.argv[1]).resolve()
tool = Path(sys.argv[2]).read_bytes()
# From SiFli-SDK tools/tools.json (0.2.7 win64)
if hashlib.sha256(tool).hexdigest() != '3339fa9fb851f53f3f1fe6395e26bef0f31317e7165f5b45741cc71c408787ee':
    sys.exit('Unexpected sftool zip. Use the pinned 0.2.7 Windows x64 archive.')
src = Path(__file__).resolve().parent
subprocess.run([sys.executable, src.parent/'check_image.py', root], check=True)
report = json.loads((root/'voco.json').read_text())
with zipfile.ZipFile(sys.argv[2]) as z:
    exe = z.read('sftool.exe')
(root/'sftool.exe').write_bytes(exe)
hashes = {key: val['sha256'] for key, val in report['files'].items()}
hashes['sftool.exe'] = hashlib.sha256(exe).hexdigest()
header = ['#define HAS_BANK ' + str(int('voice.bin' in hashes)),
          'const char build_version[] = ' + json.dumps(report['version']+' / '+report['profile']) + ';',
          'const struct { const char *name, *sha; } images[] = {']
header.extend('    {"%s", "%s"},' % item for item in hashes.items())
(root/'images.h').write_text('\n'.join(header + ['};', '']))
subprocess.run([os.getenv('MINGW_CXX', 'x86_64-w64-mingw32-g++-posix'), '-std=c++17',
                '-O2', '-Wall', '-Wextra', '-static', '-s', '-I', root, src/'Nano.cpp',
                '-ladvapi32', '-o', root/'Nano.exe'], check=True)
