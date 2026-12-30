# SPDX-License-Identifier: GPL-2.0-only
"""Validate SDK output for the R16N16 only. No device access."""
import hashlib
import zlib
import re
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
    files = dict(FILES)
    header = (root / 'ptab.h').read_text()
    a1 = 'VOICE_BANK_START_ADDR' in header
    profile = 'A1 clarity18' if a1 else 'A0 original4'
    if a1:
        for field, expected in [('START_ADDR', 0x12300000), ('SIZE', 13 << 20)]:
            value = re.search(r'#define +VOICE_BANK_' + field + r' +\((0x[0-9a-fA-F]+)\)', header)
            require(value and int(value[1], 16) == expected, 'Wrong bank ' + field)
        files['output/main.bin'] = (APP, 2 << 20)
        files['voice.bin'] = (0x12300000, 13 << 20)
    manifest = {}
    for path, (base, limit) in files.items():
        data = (root / path).read_bytes()
        require(32 <= len(data) <= limit, f'Invalid image length: {path}')
        manifest[path] = dict(address=hex(base), size=len(data), sha256=hashlib.sha256(data).hexdigest())
    table = (root / 'ftab.bin').read_bytes()
    require(struct.unpack_from('<II', table) == (0x53454346, BASE), 'Wrong NOR header')
    require(struct.unpack_from('<III', table, 0x44) == (APP, files['output/main.bin'][1], APP),
            'Application partition mismatch')
    data = (root / 'output/main.bin').read_bytes()
    stack, reset = struct.unpack_from('<II', data)
    require(0x20000000 < stack <= 0x20080000 and stack % 8 == 0 and
            reset & 1 and APP < reset < APP + len(data), 'Invalid HCPU vectors')
    require(f'voco {version} R16N16 {profile}'.encode() in data, 'Firmware version mismatch')
    with (root / 'main.elf').open('rb') as f:
        elf = ELFFile(f)
        syms = elf.get_section_by_name('.symtab')
        for entry in ('__fsym___cmd_voco', 'on_rx', 'on_tx', 'voco_process',
                      '__rt_init_rt_bf0_audio_prc_init', '__rt_init_rt_bf0_audio_codec_init'):
            require(syms.get_symbol_by_name(entry), f'Missing {entry}')
        bank, = syms.get_symbol_by_name('bank_storage')
        start, size = bank['st_value'], bank['st_size']
        require(size == (614400 if a1 else 6400000) and 0x60000000 <= start <= 0x60800000 - size and
                elf.get_section(bank['st_shndx'])['sh_type'] == 'SHT_NOBITS',
                'Float bank must reside in the board PSRAM window')
        if a1:
            b = (root / 'voice.bin').read_bytes()
            tag, rate, n, crc = struct.unpack_from('<4sIII', b)
            require(tag == b'VCA1' and rate == 48000 and 61440 < n and
                    len(b) == 374480 + 2*n and zlib.crc32(b[16:]) == crc, 'Corrupt A1 bank')
            require(max(struct.unpack_from('<16I', b, 16)) <= 5760, 'Invalid articulation length')
            for i in range(288):
                off, length, lo, hi, gain = struct.unpack_from('<iiiif', b, 80+i*20)
                require(61440 <= off <= n-length and 480 <= lo < hi <= length-4 and
                        0 < gain < 1000, 'Invalid zone')
            require(all(-.32 <= v <= .32 for v, in struct.iter_unpack('<f', b[5840:374480])),
                    'Invalid consonant data')
            # The SDK knows only the boot images. Generate a separate complete download list.
            images.insert(2, dict(path='voice.bin', address='0x12300000'))
            (root/'a1_flash.json').write_text(json.dumps(params, indent=2)+'\n')
        else:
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
    return dict(profile=profile, board=BOARD, version=version, frames=n, files=manifest)


if __name__ == '__main__':
    directory = Path(sys.argv[1])
    report = check(directory)
    (directory / 'voco.json').write_text(json.dumps(report, indent=2) + '\n')
