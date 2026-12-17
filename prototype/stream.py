"""48 kHz mono C++ engine host, either file blocks or a full duplex device."""
import argparse
import ctypes as ct
import json
import time
from pathlib import Path

import numpy as np

from library_bank import read_bank
from render import SR, load, save


class Engine:
    def __init__(self, bank, gate=.012, vocoder=False):
        if not bank or not 0 < gate < 1:
            raise ValueError('Provide a nonempty bank and a gate between 0 and 1')
        lib = self.lib = ct.CDLL(str(Path(__file__).with_name('engine.so')))
        ptr = ct.c_void_p
        lib.engine_new.argtypes = [ct.c_float]
        lib.engine_new.restype = ptr
        lib.engine_free.argtypes = [ptr]
        lib.engine_free.restype = None
        lib.engine_add.argtypes = [ptr, ptr, ct.c_int, ct.c_float]
        lib.engine_add.restype = None
        lib.engine_set_vocoder.argtypes = [ptr, ct.c_int]
        lib.engine_set_vocoder.restype = None
        lib.engine_frozen.argtypes = [ptr]
        lib.engine_frozen.restype = ct.c_int
        lib.engine_sustaining.argtypes = [ptr]
        lib.engine_sustaining.restype = ct.c_int
        lib.engine_process.argtypes = [ptr, ptr, ptr, ct.c_int, ct.POINTER(ct.c_float)]
        lib.engine_process.restype = ct.c_int
        self.ptr = lib.engine_new(gate)
        lib.engine_set_vocoder(self.ptr, int(vocoder))
        self.hz = ct.c_float()
        self.count = 0
        for _, clip, root in bank:
            x = np.ascontiguousarray(clip, dtype=np.float32)
            if x.ndim != 1 or x.size < 1680 or (root is not None and not 50 <= root <= 2000):
                raise ValueError('Invalid sample')
            lib.engine_add(self.ptr, x.ctypes.data, len(x), root or 0.)

    def __del__(self):
        if getattr(self, 'ptr', None):
            self.lib.engine_free(self.ptr)

    @property
    def frozen(self):
        return bool(self.lib.engine_frozen(self.ptr))

    @property
    def rescuing(self):
        return bool(self.lib.engine_sustaining(self.ptr))

    def process(self, block):
        x = np.ascontiguousarray(block, dtype=np.float32)
        if x.ndim != 1:
            raise ValueError('Expected mono input')
        y = np.empty_like(x)
        self.count = self.lib.engine_process(self.ptr, x.ctypes.data, y.ctypes.data,
                                             len(x), ct.byref(self.hz))
        return y


def offline(engine, audio, block=64):
    output = np.empty_like(audio)
    events, times = [], []
    for i in range(0, len(audio), block):
        count = engine.count
        start = time.perf_counter_ns()
        output[i:i+block] = engine.process(audio[i:i+block])
        times.append((time.perf_counter_ns()-start)/1000)
        if engine.count != count:
            events.append(dict(note=engine.count, block_end_s=min(len(audio), i+block)/SR,
                               hz=round(engine.hz.value, 2)))
    return output, dict(events=events, block_size=block, p99_us=np.percentile(times, 99),
                        max_us=max(times))


def live(engine, virtual=False):
    import miniaudio as ma
    frames = 0

    def callback():
        nonlocal frames
        data = yield b''
        while True:
            audio = np.frombuffer(data, dtype=np.float32)
            result = engine.process(audio)
            frames += len(result)
            data = yield result.tobytes()

    with ma.DuplexStream(capture_format=ma.SampleFormat.FLOAT32, capture_channels=1,
                         playback_format=ma.SampleFormat.FLOAT32, playback_channels=1,
                         sample_rate=SR, buffersize_msec=5,
                         backends=[ma.Backend.NULL] if virtual else None) as device:
        if not virtual and device.backend.lower() == 'null':
            raise RuntimeError('No physical audio device')
        gen = callback()
        next(gen)
        device.start(gen)
        print('Backend', device.backend, '· Ctrl+C to stop', flush=True)
        try:
            while not virtual or frames < SR:
                previous = frames
                time.sleep(.5)
                if frames == previous:
                    raise RuntimeError('Audio callback stopped')
        except KeyboardInterrupt:
            pass
    print(frames, 'frames,', engine.count, 'triggers')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('bank', type=Path)
    mode = p.add_mutually_exclusive_group(required=True)
    mode.add_argument('--wav', nargs=2, type=Path, metavar=('INPUT', 'OUTPUT'))
    mode.add_argument('--live', action='store_true')
    mode.add_argument('--virtual', action='store_true')
    p.add_argument('--gate', type=float, default=.012)
    p.add_argument('--vocoder', action='store_true', help='use the 24-band guitar carrier')
    args = p.parse_args()
    engine = Engine(read_bank(args.bank), args.gate, args.vocoder)
    if args.wav:
        source, dest = args.wav
        log = dest.with_suffix('.json')
        if (dest.suffix.lower() != '.wav' or any(f.resolve() == source.resolve()
                or args.bank.resolve() in f.resolve().parents for f in (log, dest))):
            p.error('Choose an output WAV separate from the input and bank')
        wet, info = offline(engine, load(source))
        save(dest, wet)
        log.write_text(json.dumps(info, indent=2))
        print(json.dumps(info))
    else:
        live(engine, args.virtual)
