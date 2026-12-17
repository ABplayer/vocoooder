"""Build reproducible test signals without external media."""
import json
from pathlib import Path
import wave
import numpy as np

SR = 48000
DEST = Path(__file__).resolve().parent / 'build' / 'fixtures'


def write(name, x):
    with wave.open(str(DEST / name), 'wb') as out:
        out.setparams((1, 2, SR, 0, 'NONE', ''))
        out.writeframes((np.clip(x, -1, 1)*30000).astype('<i2').tobytes())


def main():
    DEST.mkdir(parents=True, exist_ok=True)
    notes = [220, 247, 262, 294, 330, 392, 440, 392,
             330, 349.23, 294, 262, 330, 392, 440, 220]
    t = np.arange(SR//2)/SR
    rng = np.random.default_rng(23)
    bank, guitar, sequence = [], [], []
    for i, hz in enumerate(notes):
        phase = 2*np.pi*hz*t
        pluck = sum(np.sin(k*phase)*np.exp(-k*2*t)/k**1.5 for k in range(1, 9))
        pluck += rng.normal(0, .1, len(t))*np.exp(-t*180)
        guitar.append(.6*pluck*np.clip((.4-t)/.005, 0, 1))

        # Alternate long and short voiced sounds to exercise freeze and release.
        root = 200 + 20*(i % 4)
        n = int(SR*(.58 if i%2 == 0 else .18))
        u = np.arange(n)/SR
        voice = sum(np.sin(k*2*np.pi*root*u)/k**1.2 for k in range(1, 15))
        voice *= np.clip((n/SR-u)/.01, 0, 1)
        voice *= .92/np.max(np.abs(voice))
        write(f'{i+1:03}.wav', voice)
        bank.append({'root_hz': root})
        sequence.append(np.pad(voice, (0, SR*3//4-n)))
    write('pluck.wav', np.concatenate(guitar))
    write('sequence.wav', np.concatenate(sequence))
    (DEST/'bank.json').write_text(json.dumps({'slices': bank}), encoding='utf8')


if __name__ == '__main__':
    main()
