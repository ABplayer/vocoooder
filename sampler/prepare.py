# SPDX-License-Identifier: GPL-2.0-only
"""Build the local sampler bank. See THIRD_PARTY.md for dependency licenses."""
import argparse
import ctypes as c
import json
import pathlib as p
import numpy as np
from scipy import signal
from scipy.ndimage import maximum_filter1d, gaussian_filter1d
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

def sustain(y, hz, speech):
    # For the sustained vowel, favour voiced
    # midrange and suppress the fixed high-frequency buzz of stretched sibilants.
    attack=signal.sosfiltfilt(signal.butter(2,6700,fs=SR,output='sos'),y)
    attack=signal.sosfiltfilt(signal.butter(2,55,fs=SR,btype='high',output='sos'),attack)
    cutoff=np.interp(hz,[98,196,392,784],[2450,3000,3650,4200])
    voiced=signal.sosfiltfilt(signal.butter(2,cutoff,fs=SR,output='sos'),attack)
    voiced+=.60*signal.sosfiltfilt(signal.butter(1,550,fs=SR,output='sos'),voiced)
    p=SR/hz
    # Compare adjacent cycles. A high-energy loop boundary alone can pick a
    # consonant, or an unvoiced tail, and repeat it indefinitely.
    starts=np.arange(int(2.6*p)+2,len(y)-int(2.6*p)-2,24)
    grid=np.arange(len(y))
    offsets=np.arange(-2,2.001,1/p)
    windows=np.interp(starts[:,None]+p*offsets,grid,voiced)
    lags=np.interp(starts[:,None]+p*(offsets[:len(offsets)//2]+1),grid,voiced)
    left=windows[:,:lags.shape[1]]
    corr=2*np.mean(left*lags,axis=1)/(rms(left)**2+rms(lags)**2)
    volume=rms(windows)
    merit=corr+.24*volume/volume.max()+.08*starts/len(y)
    anchor=starts[np.argmax(merit)]
    # Stack neighbouring cycles of the actual vowel. Vary the weights slowly
    # across a many-period loop so that a single frozen period isn't repeated.
    turns=max(12,round(.195*hz))
    length=round(turns*p)
    period=length/turns
    # Keep the whole articulation, even if the most stable vowel for
    # the loop occurs early. Stop before trailing near-silence.
    env=gaussian_filter1d(speech*speech,192)**.5
    last=np.flatnonzero(env>.18*np.max(env))[-1]+1
    end_attack=min(len(speech),18240,max(3840,last))
    overlap=min(round(end_attack*.43),4080)
    start=end_attack
    t=(np.arange(start+length+4)-start)/period
    phase=t-np.floor(t)
    cycles=phase[:,None]+np.arange(-3,3)
    drift=.80*np.sin(2*np.pi*t/turns)
    weight=np.maximum(0,1-((cycles-drift[:,None])/2.1)**2)**2
    pieces=np.interp(anchor+cycles*p,grid,voiced)
    body=np.sum(weight*pieces,axis=1)/weight.sum(axis=1)
    body-=np.mean(body[start:start+length])
    # Slow changes in the blend can make a loop throb. Partially even its
    # power across adjacent periods, with a circular window at the seam.
    loop=body[start:start+length]
    energy=gaussian_filter1d(loop*loop,sigma=.625*period,mode='wrap')
    adjust=np.clip((np.mean(energy)/np.maximum(energy,1e-12))**.32,.84,1.18)
    body*=adjust[(np.arange(len(body))-start)%length]
    # Align the extended attack with the original sustain loop.
    attack=speech
    if end_attack!=anchor:
        i=np.arange(start-overlap,start)
        shifts=np.arange(-round(period/2),round(period/2)+1)
        choices=body[start+(i[:,None]-start+shifts)%length]
        shift=shifts[np.argmax(attack[i]@choices)]
        body=body[start+(np.arange(len(body))-start+shift)%length]
    dry=attack[:start].copy()
    dry*=.168/max(.00001,rms(dry))
    body*=.150/max(.00001,rms(body[start:start+length]))
    # Crossfade once. Start and end have identical phase, including guard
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

def prepare(src,originals=None,reverse=False):
    meta=json.loads((src/'bank.json').read_text(encoding='utf8'))['slices']
    if len(meta)!=16:
        raise ValueError("Expected exactly 16 slices in bank.json")
    items=[]
    for i,info in enumerate(meta,1):
        x,raw=source_clip(src,originals,i,info)
        root=float(info["root_hz"])
        if not np.isfinite(root) or root<=0:
            raise ValueError(f"Invalid root_hz for slice {i}")
        profile=info.get("articulation","natural")
        if profile not in ("natural","nasal","sibilant"):
            raise ValueError(f"Unknown articulation for slice {i}")
        items.append((x,raw,root,profile))
    if reverse:
        items.reverse()  # Reverse slot order only, never reverse an audio buffer.
    samples=[np.round(onset(raw,profile)*32767).astype(np.int16)
             for _,raw,_,profile in items]
    regions=[]
    pos=sum(map(len,samples))
    for key in [43,55,67,79]:
        layer=[]
        for x,raw,root,profile in items:
            pad=4800
            ratio=440*2**((key-69)/12)/root
            padded=np.pad(x,pad)
            y=shift(padded,ratio)[pad:pad+len(x)]
            formant=y.copy()
            # With full formant preservation a deep downward shift can leave
            # almost all the power in high partials. Blend the same recording
            # shifted without formant compensation, matched for level.
            blend=np.clip(.30*np.log2(1/ratio),0,.55)
            if blend>0:
                low=shift(padded,ratio,False)[pad:pad+len(x)]
                y=y*(1-blend)+low*(blend*rms(y)/rms(low))
            assert len(x)==len(y) and np.isfinite(y).all() and max(abs(y))>.0001
            hz=440*2**((key-69)/12)
            # Lengthen existing short syllables offline. Time stretching is
            # confined to their natural attack; note release remains immediate.
            duration=min(1.6,max(1.,.205*SR/len(x)))
            speech=raw.astype('f')
            if duration>1:
                off=round(pad*duration)
                speech=shift(np.pad(speech,pad),1.,True,duration)[off:off+round(len(raw)*duration)]
                full=shift(padded,ratio,True,duration)[off:off+len(speech)]
            else:
                full=.80*formant+.20*y
            n=min(len(speech),len(full))
            attack=articulation(speech[:n],full[:n],profile)
            y,start,end=sustain(y.astype(float),hz,attack)
            gain=np.max(np.abs(y))/.88
            assert 0<gain<1.0 and np.isfinite(y).all()
            y/=gain
            layer.append('{%d,%d,%d,%d,%.7ff}'%(pos,len(y),start,end,gain))
            samples.append(np.round(y*32767).astype(np.int16))
            pos+=len(y)
        regions.append('{'+',\n'.join(layer)+'}')
    if pos>1600000:
        raise ValueError('Bank exceeds Seed3 sample storage. Use shorter clips.')
    out=p.Path('build')
    out.mkdir(exist_ok=True)
    with (out/'bank.cpp').open('w') as f:
        f.write('#include "bank.h"\nnamespace fixed {\nconst Clip clips[4][16]={\n')
        f.write(',\n'.join(regions)+'};\nconst int frames='+str(pos)+';\nconst int16_t pcm[]={\n')
        data=np.concatenate(samples)
        for j in range(0,pos,32):
            f.write(','.join(map(str,data[j:j+32]))+',\n')
        f.write('};\n}\n')
    print(pos,'samples',pos*2,'bytes')
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("src",type=p.Path)
    parser.add_argument("originals",type=p.Path,nargs="?")
    parser.add_argument("--reverse",action="store_true",help="Reverse the order of the 16 slots")
    args=parser.parse_args()
    prepare(args.src,args.originals,args.reverse)
