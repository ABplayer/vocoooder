# SPDX-License-Identifier: GPL-2.0-only
"""Run via make slice-test. Generate isolated voice-like test signals locally."""
from pathlib import Path
from tempfile import TemporaryDirectory
import struct
import subprocess
import unittest
import numpy as np
from scipy.io.wavfile import write


class SliceTests(unittest.TestCase):
    def setUp(self):
        self.tmp = TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.file = Path(self.tmp.name) / '测试.wav'

    def run_import(self, *, gap=70, render=False, reject=False):
        binary = Path(__file__).parent / 'build' / 'test-slices'
        if not binary.exists():
            self.skipTest('Run make slice-test to build the native tests')
        proc = subprocess.run([binary.resolve(), self.file, str(gap), str(int(render))],
                              cwd=self.tmp.name, capture_output=True, text=True, timeout=40)
        self.assertEqual(proc.returncode, 2 if reject else 0, proc.stderr)
        if not reject:
            lines = proc.stdout.splitlines()
            n, channel = map(int, lines[0].split())
            self.assertEqual(n, len(lines)-1)
            return np.array([list(map(float, line.split())) for line in lines[1:]]), channel

    def voice(self, ms=300, rate=48000, pitch=196):
        phase = 2*np.pi*pitch*np.arange(round(rate*ms/1000))/rate
        return .36*np.sin(phase)+.12*np.sin(2*phase)+.06*np.sin(5*phase)

    def test_three_slots_and_project(self):
        x = np.r_[self.voice(), np.zeros(7200), self.voice(260, pitch=320),
                  np.zeros(7200), self.voice(240, pitch=126)]
        write(self.file, 48000, np.int16(x*32767))
        cuts, _ = self.run_import(render=True)
        self.assertEqual(len(cuts), 3)
        np.testing.assert_allclose(cuts[:, 3], [196, 320, 126], rtol=.025)
        self.assertTrue(np.all(cuts[:, 4]))
        saved = (self.file.parent/'saved.vcs').read_bytes()
        for bad in (saved[:-1], saved[:12]+struct.pack('<I', 0xffffffff)+saved[16:],
                    saved[:24]+struct.pack('<I', 4)+saved[28:],
                    saved[:-4]+struct.pack('<f', np.nan)):
            self.file.write_bytes(bad)
            self.run_import(reject=True)

    def test_rates_and_stereo_cancellation(self):
        for sr in (16000, 44100, 48000, 96000):
            x = self.voice(rate=sr)
            for right in (.7, -1):
                write(self.file, sr, np.stack([x, x*right], axis=1).astype('f'))
                cuts, channel = self.run_import()
                self.assertEqual(channel, int(right<0))
                self.assertAlmostEqual(cuts[0, 3], 196, delta=2)

    def test_minimum_and_silence(self):
        for ms in (80, 120, 250, 500):
            write(self.file, 48000, self.voice(ms).astype('f'))
            cuts, _ = self.run_import(render=ms==80)
            self.assertEqual(cuts[0, 4], 1)
        for x in (self.voice(79), np.zeros(16000), np.full(24000, np.nan),
                  np.stack([self.voice()]*3, axis=1), np.zeros(48000*61)):
            write(self.file, 48000, x.astype('f'))
            self.run_import(reject=True)

    def test_gap_weak_and_limits(self):
        x = self.voice()
        write(self.file, 48000, np.r_[x, np.zeros(4800), x*.16].astype('f'))
        self.assertEqual(len(self.run_import(gap=70)[0]), 2)
        self.assertEqual(len(self.run_import(gap=120)[0]), 1)
        for n in (16, 17):
            write(self.file, 48000, np.tile(np.r_[x, np.zeros(7200)], n).astype('f'))
            result = self.run_import(reject=n>16)
            if n==17:
                subprocess.run([(Path(__file__).parent / "build" / "test-slices").resolve(), str(self.file), "70", "2"],check=True)
            if n==16:
                self.assertEqual(len(result[0]), n)

    def test_noise_and_bad_wav(self):
        write(self.file, 48000, np.random.default_rng(3).normal(0, .1, 48000).astype('f'))
        self.assertEqual(self.run_import()[0][0, 4], 0)
        self.run_import(render=True, reject=True)
        self.file.write_bytes(self.file.read_bytes()[:300])
        self.run_import(reject=True)
        self.file.write_bytes(b'not a real wave file')
        self.run_import(reject=True)


if __name__ == '__main__':
    unittest.main(verbosity=2)
