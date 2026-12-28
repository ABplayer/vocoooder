# SPDX-License-Identifier: GPL-2.0-only
"""Validate SDK output for the R16N16 only. No device access."""
import hashlib
import json
from pathlib import Path
import struct
import sys

from elftools.elf.elffile import ELFFile

BOARD = 'sf32lb52-nano_n16r16_hcpu'
BASE = 0x12000000
APP = BASE + 0x20000
FILES = {
    'ftab.bin': (BASE, 0x8000),
    'bootloader/output/bootloader.bin': (BASE + 0x10000, 0x10000),
    'output/main.bin': (APP, 7 * 1024 * 1024),
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check(root):
    version = (Path(__file__).resolve().parents[2] / 'VERSION').read_text().strip()
    params = json.loads((root / 'sftool_param.json').read_text())
    require(params['chip'] == 'SF32LB52' and params['memory'] == 'NOR', 'Wrong target')
    config = (root / 'rtconfig.h').read_text()
    require('#define BSP_USING_BOARD_SF32LB52_NANO_N16R16 1' in config, 'Not Nano R16N16')
    require('#define BF0_HCPU 1' in config, 'Wrong CPU')
    images = params['write_flash']['files']
    require(len(images) == len(FILES) and
            {i['path'].replace('\\', '/'): int(i['address'], 0) for i in images} ==
            {p: a for p, (a, _) in FILES.items()}, 'Unexpected image paths or offsets')
    manifest = {}
    for path, (base, limit) in FILES.items():
        data = (root / path).read_bytes()
        require(32 <= len(data) <= limit, f'Invalid image length: {path}')
        manifest[path] = dict(address=hex(base), size=len(data), sha256=hashlib.sha256(data).hexdigest())
    table = (root / 'ftab.bin').read_bytes()
    require(struct.unpack_from('<II', table) == (0x53454346, BASE), 'Wrong NOR header')
    require(struct.unpack_from('<III', table, 0x44) == (APP, FILES['output/main.bin'][1], APP),
            'Application partition mismatch')
    data = (root / 'output/main.bin').read_bytes()
    stack, reset = struct.unpack_from('<II', data)
    require(0x20000000 < stack <= 0x20080000 and stack % 8 == 0 and
            reset & 1 and APP < reset < APP + len(data), 'Invalid HCPU vectors')
    require(f'voco {version} R16N16'.encode() in data, 'Firmware version mismatch')
    with (root / 'main.elf').open('rb') as f:
        elf = ELFFile(f)
        syms = elf.get_section_by_name('.symtab')
        for entry in ('__fsym___cmd_voco', 'on_rx', 'on_tx', 'voco_process',
                      '__rt_init_rt_bf0_audio_prc_init', '__rt_init_rt_bf0_audio_codec_init'):
            require(syms.get_symbol_by_name(entry), f'Missing {entry}')
        bank, = syms.get_symbol_by_name('bank_storage')
        start, size = bank['st_value'], bank['st_size']
        require(size == 6400000 and 0x60000000 <= start <= 0x60800000 - size and
                elf.get_section(bank['st_shndx'])['sh_type'] == 'SHT_NOBITS',
                'Float bank must reside in the board PSRAM window')
        pcm, = syms.get_symbol_by_name('_ZN5fixed3pcmE')
        count, = syms.get_symbol_by_name('_ZN5fixed6framesE')
        n, = struct.unpack_from('<I', data, count['st_value'] - APP)
        offset = pcm['st_value'] - APP
        require(61440 < n <= 1600000 and pcm['st_size'] == n * 2 and
                0 <= offset <= len(data) - n * 2, 'PCM bank bounds')
        section = elf.get_section(pcm['st_shndx'])
        pos = pcm['st_value'] - section['sh_addr']
        require(data[offset:offset + n * 2] == section.data()[pos:pos + n * 2], 'ELF/bin bank mismatch')
    print(f'{BOARD} {version} / {len(data)} app bytes / {n} PCM frames / {size} PSRAM bytes')
    return dict(board=BOARD, version=version, frames=n, files=manifest)


if __name__ == '__main__':
    directory = Path(sys.argv[1])
    report = check(directory)
    (directory / 'voco.json').write_text(json.dumps(report, indent=2) + '\n')
