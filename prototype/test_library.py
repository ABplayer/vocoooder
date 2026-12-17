import tempfile
import unittest
from pathlib import Path

import numpy as np

from demo import fixtures
from library_bank import build, read_bank
from render import save, render_bank, SR


class ImportTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        self.dest = self.base / 'bank'
        self.x, self.y = fixtures()

    def test_recording(self):
        take = self.base / 'take.wav'
        save(take, self.y)
        build(take, self.dest)
        clips = read_bank(self.dest)
        self.assertEqual(len(clips), 3)
        wet, events = render_bank(self.x, clips)
        self.assertEqual([e['syllable'] for e in events], [1, 2, 3, 1])
        self.assertGreater(abs(wet).max(), .05)
        with self.assertRaises(FileExistsError):
            build(take, self.dest)

    def test_manual_take_and_validation(self):
        take = self.base / 'take.wav'
        save(take, self.y.reshape(3, -1)[:, :19200].flatten())
        build(take, self.dest, [.4, .8])
        self.assertEqual(len(read_bank(self.dest)), 3)
        save(self.dest / '001.wav', self.y)
        with self.assertRaises(ValueError):
            read_bank(self.dest)

    def test_batch_and_unpitched(self):
        save(self.base / '10.wav', self.y)
        save(self.base / '2.wav', np.random.default_rng(4).normal(0, .1, SR//5))
        save(self.base / '._2.wav', self.y)
        info = build(self.base, self.dest)
        self.assertEqual([s['source'] for s in info['slices']], ['2.wav', '10.wav'])
        clips = read_bank(self.dest)
        self.assertIsNone(clips[0][2])
        wet, events = render_bank(self.x, clips)
        self.assertGreater(abs(wet).max(), .01)
        self.assertEqual(len(events), 4)
