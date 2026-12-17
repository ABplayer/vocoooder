"""Check the Windows executable's --self-test output, with only Python stdlib."""
from pathlib import Path
import csv
import math
import sys
import wave


def verify(path, forced=False):
    def rows(name):
        with (path / name).open(newline='') as f:
            return list(csv.DictReader(f))
    summary = rows('summary.csv')
    data = rows('metrics.csv')
    assert len(summary) == 3 and len(data) == 1600
    vocoder = data[0]['algorithm'] == 'vocoder'
    assert {int(r['slot']) for r in data} == set(range(1 if vocoder else 0,17))
    frozen = {int(r['slot']) for r in data if int(r['freeze_active'])}
    assert all(row['algorithm'] == data[0]['algorithm'] for row in data)
    if vocoder:
        assert {10,14} <= frozen and 1 not in frozen
        assert all(int(data[i*100+1]['slot']) == i+1 for i in range(16))
    else:
        assert not frozen
    assert all(abs(float(r['time_s'])-i*.005) < .00001 and int(r['frames']) == 240
               for i, r in enumerate(data))
    rescued = {int(row['slot']) for row in data if int(row['rescue_active'])}
    if forced:
        assert {10, 14} <= rescued, f'Expected rescue on slots 10 and 14, got {rescued}'
    else:
        assert not rescued, f'Unexpected fallback on calibrated bank: {rescued}'
    for i in range(16):
        rest = data[i*100+(82 if vocoder else 86):(i+1)*100]
        assert not any(int(r['freeze_active']) for r in rest)
        assert all(float(r['wet_peak_dbfs']) <= -100 for r in rest), f'Tail in rest at {i+1}'
    for r in summary:
        assert int(r['triggers']) == 16 and int(r['dropped_blocks']) == 0
        assert int(r['clip_samples']) == 0 and -60 < float(r['rms_dbfs']) < 0
        with wave.open(str(path/r['track'])) as w:
            assert w.getparams()[:4] == (1, 3, 48000, 384000)
            assert len(w.readframes(384000)) == 384000*3
    # A trigger can still go silent early. Allow the 30 ms detection window
    # and 10 ms release tolerance, but check every intervening 5 ms block.
    failures = []
    for i in range(16):
        note = data[i*100+1:i*100+81] if vocoder else data[i*100+6:i*100+84]
        for key in ('wet_rms_dbfs', 'out_rms_dbfs'):
            if any(float(row[key]) < -55 for row in note):
                failures.append((i+1, key))
    assert not failures, f'Premature dropouts: {failures}'
    # Verify actual PCM contains the intended fundamental late in both notes.
    with wave.open(str(path/'02-Wet.wav')) as w:
        for i, hz in [(10, 349.23), (14, 392.)]:
            w.setpos((i-1)*24000+12000)
            raw = w.readframes(7200)
            x = [int.from_bytes(raw[j:j+3], 'little', signed=True)/8388608
                 for j in range(0, len(raw), 3)]
            phase = 2*math.pi*hz/48000
            amp = 2*math.hypot(*(sum(v*f(phase*t) for t,v in enumerate(x))
                                 for f in (math.sin, math.cos)))/len(x)
            assert amp > .01, f'Missing tail fundamental at slot {i}'
    wet, out = (float(r['rms_dbfs']) for r in summary[1:])
    assert abs(wet - out - 12) < .01
    html = (path/'report.html').read_text(encoding='utf8')
    assert html.count('<svg ') == 4 and html.count('<audio ') == 3
    assert all(row['track'] in html for row in summary)
    print('Verified 3 synchronized 24-bit WAV files, 1600 blocks, 16 triggers, -12 dB monitor.')


if __name__ == '__main__':
    verify(Path(sys.argv[1]), '--fallback-test' in sys.argv[2:])
