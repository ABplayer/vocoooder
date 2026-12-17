"""Pack a P1.1 bank and the pluck demo as Windows resources."""
import json
from pathlib import Path
import struct
import sys
import wave


def pcm(path):
    with wave.open(str(path)) as w:
        assert (w.getframerate(), w.getnchannels(), w.getsampwidth()) == (48000, 1, 2)
        return w.readframes(w.getnframes())


bank = Path(sys.argv[1])
info = json.loads((bank/'bank.json').read_text(encoding='utf8'))
payload = bytearray()
for i, meta in enumerate(info['slices'], 1):
    samples = pcm(bank/f'{i:03}.wav')
    root = meta['root_hz'] or 0
    assert len(samples) >= 3360 and (root == 0 or 50 <= root <= 2000)
    payload.extend(struct.pack('<If', len(samples)//2, root))
    payload.extend(samples)
assert len(info['slices']) == 16
Path('build/bank.bin').write_bytes(payload)
Path('build/demo.bin').write_bytes(pcm(Path(sys.argv[2])))
