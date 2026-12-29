# SPDX-License-Identifier: GPL-2.0-only
"""Build the local sampler bank. See THIRD_PARTY.md for dependency licenses."""
import argparse
import ctypes as c
import json
import pathlib as p
import numpy as np
import pyworld as pw
from scipy import signal
from scipy.ndimage import maximum_filter1d, gaussian_filter1d, gaussian_filter
from scipy.io.wavfile import read
rb=c.CDLL('librubberband.so.2')
rb.rubberband_new.restype=c.c_void_p
def ptr(x):return c.byref(c.c_void_p(x.ctypes.data))
def shift(x,f,keep=True,duration=1.):
 s=c.c_void_p(rb.rubberband_new(48000,1,0x23000000 if keep else 0x22000000,c.c_double(duration),c.c_double(f)))
 assert rb.rubberband_get_engine_version(s)==3
 rb.rubberband_set_expected_input_duration(s,len(x))
 rb.rubberband_set_max_process_size(s,len(x))
 rb.rubberband_study(s,ptr(x),len(x),1)
 rb.rubberband_process(s,ptr(x),len(x),1)
 size=rb.rubberband_available(s)
 assert size>0
 y=np.zeros(size,'f')
 got=rb.rubberband_retrieve(s,ptr(y),len(y))
 if got!=size: raise RuntimeError('Incomplete Rubber Band export')
 rb.rubberband_delete(s)
 return y

SR=48000


def rms(x):
    return np.sqrt(np.mean(np.square(x),axis=-1)+1e-15)

def smoothstep(t):
    u=np.clip(t,0,1)
    return u*u*(3-2*u)

def filter_band(x, cutoff, kind):
    return signal.sosfiltfilt(signal.butter(3,cutoff,fs=SR,btype=kind,output='sos'),x)

def articulation(x, shifted, profile):
    # Bring the broad vowel envelope back towards the original recording.
    # Retain the phase of the pitched take. Preserve short, unpitched detail
    # from the original in the top band, only on the non-looping attack.
    def spectrum(z):
        return signal.stft(z,fs=SR,nperseg=1440,noverlap=1200,nfft=2048)[2]
    def contour(z):
        return gaussian_filter1d(abs(z)**2,10,axis=0)**.5
    src=spectrum(x/rms(x))
    pitched=spectrum(shifted/rms(shifted))
    eq=(contour(src)+.002)/(contour(pitched)+.002)
    gain=gaussian_filter1d(np.clip(eq,.13,6),1.2,axis=1)**.83
    voiced=signal.istft(pitched*gain,fs=SR,nperseg=1440,noverlap=1200,nfft=2048)[1][:len(x)]
    voiced=filter_band(voiced,5400,'lowpass')
    air=filter_band(filter_band(x/rms(x),3600,'highpass'),10600,'lowpass')
    soft=gaussian_filter1d(air**2,144)**.5
    # Prevent a bright consonant from overwhelming the vowel.
    result=voiced+.52*air/np.maximum(1.,soft/.64)
    if profile in ("nasal","sibilant"):
        # Limit the extended fricative and retain the existing vowel/nasal
        # component. A slow release into the bright vowel avoids a second hit.
        t=np.arange(len(result))/SR
        if profile=="nasal":
            mix=.70-.60*smoothstep((t-.024)/.067)+.28*smoothstep((t-.130)/.160)
            bottom=filter_band(result,650,'lowpass')
            result+=mix*(2.3*bottom-result)
        else:
            result-=.48*filter_band(result,3600,'highpass')*smoothstep((t-.048)/.080)
    return result

def onset(x,profile):
    # Same first consonant for all pitch layers. Short upper-band preview
    # while the tracker collects enough cycles for the vowel.
    x=filter_band(x,9200,'lowpass')
    start=filter_band(x,1050,'highpass')+.12*x
    head=start[:3840]
    if profile=="nasal":head=filter_band(x,850,'lowpass')[:3840]+.16*head
    power=gaussian_filter1d(head*head,192)**.5
    assert len(head)==3840 and rms(head)>1e-7
    head=head*(.073/np.maximum(power,.28*rms(head)))
    head*=smoothstep(np.arange(len(head))/52)*smoothstep((len(head)-1-np.arange(len(head)))/960)
    return np.clip(head,-.48,.48)

# WORLD uses 5 ms frames. Leave 25 ms on both sides of the vowel plus
# 10 ms of margin. The anchor is shared by all four pitch layers.
HOP = SR // 200
MARGIN = 7 * HOP
FFT_SIZE = 2048


def vowel_center(source, root, duration, vowel_ms=None):
    """Select a voiced patch, or use a point marked before time stretching."""
    limit = min(len(source) - MARGIN, round(.304 * SR))
    if limit < MARGIN:
        raise ValueError("Vowel source must contain at least 70 ms of audio")
    if vowel_ms is not None:
        position = float(vowel_ms) * duration * SR / 1000
        if not MARGIN <= position <= limit:
            raise ValueError("vowel_ms falls outside the usable vowel region")
        index = round(position)
        if rms(source[index - 840:index + 840]) < 1e-6:
            raise ValueError("vowel_ms is in silence")
        return index

    centers = np.arange(MARGIN, limit + 1, HOP // 2)
    indices = centers[:, None] + np.arange(-840, 840)
    left = source[indices]
    right = np.interp(indices + SR / root, np.arange(len(source)), source)
    energy = (left**2 + right**2).mean(axis=1)
    if not np.isfinite(energy).all() or energy.max() < 1e-12:
        raise ValueError("No audible vowel found. Trim leading silence or check the slice.")
    periodicity = 2 * (left * right).mean(axis=1) / (energy + 1e-12)
    level = np.sqrt(energy / energy.max())
    last = centers[np.flatnonzero(level >= .24)[-1]]
    # Avoid the initial transient, trailing silence and weak periodic noise.
    score = .45 * periodicity + .62 * np.minimum(level, .88) - .5 * abs(centers / last - .63)
    score[level < .18] = -np.inf
    return centers[np.argmax(score)]


def vowel_loop(attack, source, hz, root, center, length):
    """Resynthesize one seamless loop from this syllable's own vowel."""
    times = (center + np.arange(-5, 6) * HOP) / SR
    # This FFT size can resolve about three periods at 71 Hz. Keep the
    # analysis window valid even for very low metadata roots. The playback
    # pitch and transposition still use the actual layer and source roots.
    analysis_floor = 3 * SR / (FFT_SIZE - 3) + 1
    original_pitch = np.full(len(times), max(analysis_floor, float(root)))
    power = pw.cheaptrick(source, original_pitch, times, SR, fft_size=FFT_SIZE)
    noise = pw.d4c(source, original_pitch, times, SR, fft_size=FFT_SIZE, threshold=0.)
    freq = np.linspace(0, SR / 2, power.shape[1])
    # Allow a modest change in vocal tract colour for large transpositions.
    # Moving all formants by the pitch ratio makes low vowels indistinct.
    scale = np.clip((hz / root)**.105, .855, 1.04)

    def warp(frames):
        return np.array([np.interp(freq / scale, freq, row) for row in frames])

    spectrum = warp(gaussian_filter1d(np.log(power + 1e-12), 2, axis=0))
    broad = gaussian_filter1d(spectrum, 340 / (SR / FFT_SIZE), axis=1)
    spectrum += .22 * np.clip(spectrum - broad, -2, 1.6)

    # Match the colour of the actual pitched attack without inheriting its
    # instantaneous pitch errors. Interpolate spectral envelopes in log power.
    local_times = np.clip(times, .025, len(attack) / SR - .025)
    pitched = pw.cheaptrick(attack, np.full(len(times), float(hz)),
                            local_times, SR, fft_size=FFT_SIZE)
    spectrum = .76 * spectrum + .24 * gaussian_filter(np.log(pitched + 1e-12), [2, 7])

    # Keep some air in the vowel while avoiding sustained consonant hiss.
    bands = [0, 800, 1400, 2400, 3700, 5000]
    lower = np.interp(freq, bands, [.03, .18, .28, .44, .62, .85])
    upper = np.interp(freq, bands, [.10, .32, .41, .57, .72, .98])
    noise = np.clip(warp(gaussian_filter1d(noise, 2, axis=0)), lower, upper)
    tilt = np.interp(freq, [0, 500, 1800, 3200, 4500, 6000, 10000],
                     [1.25, 1.16, .95, .8, .5, .21, .025])
    spectrum += np.log(tilt**2)
    spectrum -= np.log(np.exp(spectrum).sum(axis=1, keepdims=True))
    if not np.all(np.isfinite(spectrum)) or not np.all(np.isfinite(noise)):
        raise ValueError("Invalid WORLD analysis. Check the source vowel and root_hz.")

    # Traverse adjacent frames smoothly, never replaying the consonant.
    # Warm up WORLD before the loop and render past the wrap for the splice.
    warmup = 16
    phase = (np.arange(round(length / HOP) + 36) - warmup) * HOP / length
    angle = 2 * np.pi * phase
    pos = 5 + 2.5 * np.sin(angle)

    def stretch(frames):
        i = pos.astype(int)
        return frames[i] + (frames[i + 1] - frames[i]) * (pos - i)[:, None]

    # Slight periodic pitch variation with zero mean over the full loop.
    pitch = hz * (1 + .003*np.sin(angle) + .0015*np.sin(3*angle) + .001*np.sin(7*angle))
    y = pw.synthesize(pitch, np.exp(stretch(spectrum)), stretch(noise), SR)
    y = y[warmup * HOP:]
    n = 6 * HOP
    fade = smoothstep(np.arange(n) / n)
    y[:n] = y[:n] * fade + y[length:length + n] * (1 - fade)
    return y[:length]


def sustain(attack, hz, source, root, center):
    turns = round(.267 * hz)
    length = round(turns * SR / hz)
    period = length / turns
    env = gaussian_filter1d(attack**2, 480)**.5
    last = np.flatnonzero(env > .18 * np.max(env))[-1] + 1
    # Keep the articulation and enter the loop before the slice decays.
    start = min(len(attack), max(3840, min(last, center + round(.038 * SR))))
    overlap = min(round(start * .45), 3456)
    loop = vowel_loop(attack, source, hz, root, center, length)
    energy = gaussian_filter1d(loop * loop, sigma=.9 * period, mode='wrap')
    loop *= np.clip((np.mean(energy) / np.maximum(energy, 1e-16))**.34, .78, 1.24)
    loop *= .141 / rms(loop)

    # Choose the phase with the best correlation over the one-time splice.
    dry = attack[:start].copy()
    dry *= .168 / max(.00001, rms(dry))
    i = np.arange(start - overlap, start)
    shifts = np.arange(-round(period / 2), round(period / 2) + 1)
    choices = loop[(i[:, None] - start + shifts) % length]
    offset = shifts[np.argmax(dry[i] @ choices)]
    body = loop[(np.arange(start + length + 4) - start + offset) % length]
    # Crossfade once. Start and end share loop phase, including guard
    # samples used by Bellows' cubic interpolator.
    fade=smoothstep((np.arange(start)-start+overlap)/(overlap-1))
    body[:start]=(body[:start]*fade+dry*(1-fade))/np.sqrt(fade**2+(1-fade)**2)
    # Limit attack outliers locally. Global peak normalization alone can
    # turn one loud consonant into an inaudible sustained vowel.
    peaks=maximum_filter1d(np.abs(body),size=481)
    reduction=np.minimum(1.,.78/np.maximum(peaks,1e-6))
    reduction=gaussian_filter1d(reduction,sigma=48,truncate=4)
    body[:start-1]*=1+(reduction[:start-1]-1)*smoothstep((start-2-np.arange(start-1))/240)
    body*=min(1,.84/np.max(abs(body)))
    # Explicit cubic guard samples on both sides of the wrap.
    body[start-1]=body[start+length-1]
    body[-4:]=body[start:start+4]
    return body,start,start+length

def source_clip(src, originals, i, info):
    sr,x=read(src/f'{i:03}.wav')
    assert sr==SR and x.ndim==1 and x.dtype==np.int16 and len(x)>=3840
    speech=x.astype(float)/32768
    if originals:
        # The original numbered bounces include a silent pad after each word.
        sr,wav=read(originals/p.Path(info["source"]).name)
        assert sr==SR and wav.dtype.kind=='i'
        w=wav.astype(float)
        if w.ndim==2:w=w.mean(axis=1)
        w/=max(np.max(abs(w)),1.)
        e=gaussian_filter1d(w*w,48)**.5
        tail=np.flatnonzero(e>np.max(e)*.009)[-1]+1
        speech=w[:min(len(w),tail+192)]
    assert len(speech)>=3840 and rms(speech)>1e-5
    return x.astype('f')/32768,speech

def prepare(src,originals=None,reverse=False,desktop=False):
    meta=json.loads((src/'bank.json').read_text(encoding='utf8'))['slices']
    if len(meta)!=16:
        raise ValueError("Expected exactly 16 slices in bank.json")
    items=[]
    pad = 4800
    for i,info in enumerate(meta,1):
        x,raw=source_clip(src,originals,i,info)
        root=float(info["root_hz"])
        if not np.isfinite(root) or root<=0:
            raise ValueError(f"Invalid root_hz for slice {i}. Expected a positive frequency.")
        profile=info.get("articulation","natural")
        if profile not in ("natural","nasal","sibilant"):
            raise ValueError(f"Unknown articulation for slice {i}")
        # Prepare the same unpitched vowel only once for all layers.
        duration = min(1.6, max(1., .205 * SR / len(x)))
        speech = raw.astype('f')
        if duration > 1:
            off = round(pad * duration)
            speech = shift(np.pad(speech, pad), 1., True, duration)[off:off+round(len(raw)*duration)]
            # The stretched pitch layers include the trailing fade into padding.
            speech = speech[:round(len(x)*duration) + off]
        else:
            speech = speech[:len(x)]
        center = vowel_center(speech.astype(float), root, duration, info.get("vowel_ms"))
        items.append((x, raw, root, profile, duration, speech, center))
    if reverse:
        items.reverse()  # Reverse slot order only, never reverse an audio buffer.
    samples=[np.round(onset(raw,profile)*32767).astype(np.int16)
             for _,raw,_,profile,*_ in items]
    regions=[]
    pos=sum(map(len,samples))
    # Desktop keeps the four original roots and fills the gaps. Raw attacks
    # are separate from the baseline onset so A/B shares the exact same PCM.
    roots = list(range(37, 89, 3)) if desktop else [43,55,67,79]
    attacks = []
    if desktop:
        for x,raw,root,profile,duration,_,center in items:
            a = raw[:min(5760, len(x))]
            a = a / max(1e-6, np.max(abs(a)))
            anchor = min(len(a), round(center / duration))
            attacks.append('{%d,%d,%d,%.6ff}' % (pos,len(a),anchor,root))
            samples.append(np.round(a * 32767).astype(np.int16))
            pos += len(a)
    for key in roots:
        layer=[]
        hz = 440 * 2**((key - 69) / 12)
        for x, _, root, profile, duration, speech, center in items:
            padded = np.pad(x, pad)
            ratio = hz / root
            if duration > 1:
                off = round(pad * duration)
                full = shift(padded, ratio, True, duration)[off:off+len(speech)]
            else:
                full = shift(padded, ratio)[pad:pad+len(x)]
                blend = np.clip(.30*np.log2(1/ratio), 0, .55)
                if blend > 0:
                    low = shift(padded, ratio, False)[pad:pad+len(x)]
                    mix = full*(1-blend) + low*(blend*rms(full)/rms(low))
                    full = .80*full + .20*mix
            n = min(len(speech), len(full))
            attack = articulation(speech[:n], full[:n], profile)
            y, start, end = sustain(attack, hz, speech[:n].astype(float), root, center)
            gain=np.max(np.abs(y))/.88
            assert 0<gain<1.0 and np.isfinite(y).all()
            y/=gain
            layer.append('{%d,%d,%d,%d,%.7ff}'%(pos,len(y),start,end,gain))
            samples.append(np.round(y*32767).astype(np.int16))
            pos+=len(y)
        regions.append('{'+',\n'.join(layer)+'}')
    if not desktop and pos>1600000:
        raise ValueError('Bank exceeds Seed3 sample storage. Use shorter clips.')
    out=p.Path('build')
    out.mkdir(exist_ok=True)
    name = 'desktop-bank.cpp' if desktop else 'bank.cpp'
    with (out/(name+'.tmp')).open('w') as f:
        f.write('#include "bank.h"\nnamespace fixed {\n')
        if desktop:
            f.write('const Attack attacks[16]={'+',\n'.join(attacks)+'};\n')
        f.write('const Clip clips[%d][16]={\n' % len(roots))
        f.write(',\n'.join(regions)+'};\nconst int frames='+str(pos)+';\nconst int16_t pcm[]={\n')
        data=np.concatenate(samples)
        for j in range(0,pos,32):
            f.write(','.join(map(str,data[j:j+32]))+',\n')
        f.write('};\n}\n')
    (out/(name+'.tmp')).replace(out/name)
    print(pos,'samples',pos*2,'bytes')
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("src",type=p.Path)
    parser.add_argument("originals",type=p.Path,nargs="?")
    parser.add_argument("--reverse",action="store_true",help="Reverse the order of the 16 slots")
    parser.add_argument("--desktop",action="store_true",help="Build the 18-zone Windows bank with independent consonants")
    args=parser.parse_args()
    prepare(args.src,args.originals,args.reverse,args.desktop)
