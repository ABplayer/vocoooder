"""Reproducible synthetic test, not a guitar DI or hardware latency measurement."""
import numpy as np

from demo import fixtures
from render import bank, SR
from stream import Engine, offline


def exercise():
    rng = np.random.default_rng(17)
    expected = []
    chunks = []
    for i in range(100):
        f = 82.407 * 2**(rng.integers(0, 45)/12)
        t = np.arange(9600)/SR
        phase = 2*np.pi*f*t+rng.uniform(-np.pi, np.pi)
        note = sum(np.sin(k*phase)*np.exp(-k*6*t)/k**1.6 for k in range(1, 9))
        note += rng.normal(0, .06, len(t))*np.exp(-100*t)
        chunks.append(note * rng.uniform(.12, .7))
        chunks.append(np.zeros(2400))
        expected.append((.25*i, f))
    return np.concatenate(chunks), expected


if __name__ == '__main__':
    signal, expected = exercise()
    audio, log = offline(Engine(bank(fixtures()[1])), signal)
    events = log.pop('events')
    errors = []
    delays = []
    for start, hz in expected:
        match = [e for e in events if start <= e['block_end_s'] < start+.1]
        if match:
            errors.append(abs(1200*np.log2(match[0]['hz']/hz)))
            delays.append(1000*(match[0]['block_end_s']-start))
    print('Matched', len(errors), 'of 100, extra', len(events)-len(errors))
    if errors:
        print('Initial pitch median absolute cents', np.median(errors))
        print('P95 onset to trigger block end, ms', np.percentile(delays, 95))
    print(log)
    if len(errors)!=100 or len(events)!=100 or np.median(errors)>15 or not np.isfinite(audio).all():
        raise SystemExit(1)
