import unittest
import numpy as np
from stream import Engine, offline
from render import SR


def tone(ms, hz=220, level=.4):
    return level*np.sin(np.arange(48*ms)*2*np.pi*hz/SR)


def voc(*clips):
    return Engine([(0, x, None) for x in clips], vocoder=True)


class VocoderTests(unittest.TestCase):
    def test_audio_drives_freeze_not_file_length_or_guitar_pitch(self):
        # Same file length, different active tails, identical guitar input.
        for length in (80, 180):
            sample = np.r_[tone(length, 660), np.zeros(48*(400-length))]
            e = voc(sample)
            e.process(tone(length))
            self.assertFalse(e.frozen)
            e.process(tone(15))
            self.assertTrue(e.frozen)
            self.assertFalse(e.rescuing)
            y = e.process(tone(400, 330))
            self.assertGreater(np.std(y[-4800:]), .01)
            self.assertEqual(e.count, 1)
            self.assertFalse(e.process(np.zeros(4800))[480:].any())
            self.assertFalse(e.frozen)

    def test_internal_gap_is_not_tail(self):
        e = voc(np.r_[tone(50), np.zeros(4800), tone(50, 1320)])
        e.process(tone(125))
        self.assertFalse(e.frozen)
        e.process(tone(100))
        self.assertTrue(e.frozen)

    def test_freeze_keeps_carrier_pitch_moving(self):
        e = voc(tone(80, 440))
        e.process(tone(200))
        for hz in (220, 247, 294):
            y = e.process(tone(300, hz))[-9600:]
            spec = abs(np.fft.rfft(y*np.hanning(len(y)), SR))
            self.assertGreater(spec[hz], .08*spec.max())
            self.assertGreater(spec[hz], 20*spec[hz+30])
            self.assertTrue(e.frozen)
        self.assertEqual(e.count, 1)

    def test_modulator_spectrum_changes_output(self):
        # Identical carrier and input level, different modulator formants.
        x = tone(400)
        powers = []
        for freq in [220, 1540]:
            y = voc(tone(100, freq)).process(x)[-9600:]
            spec = abs(np.fft.rfft(y*np.hanning(len(y)), SR))
            powers.append(spec[1540]/spec[220])
        self.assertGreater(powers[1], powers[0]*10)
        self.assertFalse(voc(np.zeros(4800)).process(x).any())

    def test_repeated_attacks_above_gate(self):
        # No gaps, steady fundamental and RMS, only pick transients distinguish notes.
        x = tone(800)
        for i in range(1, 8):
            x[i*4800:i*4800+240] += tone(5, 4800, .1)
        e = voc(tone(45), tone(95))
        y = e.process(x)
        self.assertEqual(e.count, 8)
        self.assertTrue(np.isfinite(y).all())
        self.assertLess(abs(y).max(), 1)
        self.assertFalse(voc(tone(45)).process(np.zeros(SR)).any())

    def test_short_note_does_not_hold_or_wait_for_yin(self):
        e = voc(tone(60))
        y = e.process(np.r_[tone(25), np.zeros(4800)])
        self.assertEqual(e.count, 1)
        self.assertGreater(np.std(y[300:900]), .005)
        self.assertFalse(y[48*35:].any())
        self.assertFalse(e.frozen)

    def test_repeatable_order_and_streaming(self):
        x = np.tile(np.r_[tone(150), np.zeros(2400)], 3)
        bank = [tone(60, 220), tone(60, 1540)]
        full = voc(*bank).process(x)
        chunks, trace = offline(voc(*bank), x, 127)
        np.testing.assert_array_equal(full, chunks)
        self.assertEqual(len(trace['events']), 3)
        a,b,c = np.split(full, 3)
        self.assertGreater(np.corrcoef(a,c)[0,1], .98)
        self.assertLess(np.corrcoef(a,b)[0,1], .8)
