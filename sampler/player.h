// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "bank.h"
#ifdef VOCO_SAMPLER
#include "articulation.h"
#endif
#include "../dsp/input.h"
#include "../dsp/vocoder.h"
#include <bellows/analysis/pitch.h>
#include <bellows/engines/sampler.h>

namespace fixed {
constexpr int hop=240;
struct Player {
    voc::Mains mains;
    voc::PickDetector pick;
    voc::Sensitivity sensitivity;
    bellows::SampleZone zones[pitchLayers*16]{};
    bellows::SamplerBank banks[2]{};
    bellows::SampleZone playing[2]{};
    const float* heads=nullptr;
    static constexpr int headFrames=3840;
    int headPos=headFrames, headSlot=0, headFade=0;
    int pickCount=0, headStarts=0, headDelay=-1, vowelDelay=-1;
    int overlap=0, unsupported=0, carried=0;
#ifdef VOCO_SAMPLER
    // A preset is latched on a new pick. Changing the UI during sustain
    // never retunes, restarts or advances the current syllable.
    int requestedStyle=2, style=2;
    Consonant detail[16];
    int detailSlot=0, detailPos=0, detailEnd=0, detailStart=0;
    void cutDetail(){
        if(detailEnd>detailPos) detailEnd=std::min(detailEnd,detailPos+240);
    }
#endif
    void beginHead(){
        headSlot=count%slots;
        headPos=headFade=0;
        headDelay=(pending-1)*5;
        ++headStarts;
    }
    void fadeHead(){
        if(headPos<headFrames && !headFade) headFade=384;
    }
    bellows::Sampler voice[2]{};
    bellows::Sampler::Params params;
    float history[192]{}, scratch[96]{}, sub=0, power=0;
    float gate=.012589254f, reference=gate, hz=0, clarity=0, candidate=0;
    int slots=16;
    int count=0, phase=0, pending=-1, current=0, shifts=0, layer=0, missing=0;
    bool automatic=true, held=false;
    float notePeak=0, envelope=1, target=1;
#ifdef VOCO_PCM16
    void bind(const float* storage, const Clip layout[pitchLayers][16],
              const int16_t* source, const uint32_t* lengths, int stride){
        const int size=16;
        for(int i=0;i<size;i++)
            detail[i].samples={storage+size*headFrames+i*stride,int(lengths[i])};
#else
    void init(float* storage){
        for(int j=0;j<frames;++j) storage[j]=pcm[j]/32768.f;
#ifdef VOCO_SAMPLER
        bind(storage,clips,16,attacks);
#else
        bind(storage,clips,16);
#endif
    }
    // Bind only before starting a stream. The backing array must outlive playback.
    void bind(const float* storage, const Clip layout[pitchLayers][16], int size
#ifdef VOCO_SAMPLER
              , const Attack* onsets
#endif
              ){
#ifdef VOCO_SAMPLER
        for(int i=0;i<size;i++) detail[i].prepare(storage,onsets[i]);
#endif
#endif
        heads=storage;
        slots=size;
        for(int l=0;l<pitchLayers;l++) for(int i=0;i<slots;i++){
            auto& z=zones[l*16+i];
            const auto& c=layout[l][i];
#ifdef VOCO_PCM16
            z.data=source+c.offset;
#else
            z.data=storage+c.offset;
#endif
            z.frames=c.length;
            z.root_key=rootKey(l); z.sample_rate=48000;
            z.has_loop_start=z.has_loop_end=true;
            z.loop_start=c.start; z.loop_end=c.end;
            z.loop_mode=bellows::LoopMode::kLoop;
            z.gain_db=20*std::log10(c.gain);
        }
        params.attack=.002f; params.release=.010f;
        // The offline wrap already has guard samples. An equal-power
        // blend of correlated cycles would boost the level once per pass.
        params.loop_xfade=0;
        params.veltrack=0;
    }
    void release(){
#ifdef VOCO_SAMPLER
        cutDetail();
#endif
        if(held) voice[current].NoteOff();
        held=false; hz=0; shifts=0; missing=unsupported=0;
        fadeHead();
    }
    void rewind(){release();count=0;pending=-1;}
    void start(float f){
        vowelDelay=pending>0 ? (pending-1)*5:0;
        release();
#ifdef VOCO_SAMPLER
        layer=chooseLayer(f,style);
#else
        layer=(f<138.59f?0:f<277.18f?1:f<554.36f?2:3);
#endif
        current^=1;
        // The head has already played at source speed. Enter the pitched
        // clip at the same time, without replaying the initial consonant.
        auto& z=playing[current];
        z=zones[layer*16+count%slots];
        const int skip=headDelay>=0 && headSlot==count%slots ?
            std::min(headPos,int(z.loop_start)-480):0;
#ifdef VOCO_SAMPLER
        // Finish the unpitched transient on its own clock. Never restart a
        // consonant that was skipped or finished while waiting for pitch.
        detailSlot=count%slots;
        detailPos=detailStart=headPos;
        detailEnd=style && headDelay>=0 && headSlot==detailSlot && headPos<headFrames
            ? int(detail[detailSlot].samples.size()) : 0;
#endif
        z.data+=skip; z.frames-=skip; z.loop_start-=skip; z.loop_end-=skip;
        banks[current].Init(&z,1);
        voice[current].Init(48000,&banks[current],params);
        voice[current].NoteOn(f,1);
        ++count; held=true; hz=f; pending=-1;
    }
    // A decaying string can leave an overtone stronger than the fundamental.
    // Only correct near-integer jumps in an already sounding, fading note.
    float follow(float f,float level) const {
        if(hz<=0 || level>.32f*notePeak) return f;
        for(float ratio:{.5f,2.f,3.f,4.f}){
            float normalized=f/ratio;
            if(std::abs(normalized-hz)<.035f*hz) return normalized;
        }
        return f;
    }
    void analyze(){
        const float raw=std::sqrt(mains.raw/hop);
        float level=std::min(raw,std::sqrt(power/hop));
        power=0;
        const bool hum=mains.humOnly();
        if(raw<.023f && hum && (pick.quiet>=2 || mains.lineHops>=6)) level=0;
        sensitivity.update(level,reference,pick.quiet>=2,count>0);
        gate=automatic?sensitivity.threshold:reference;
        if(pick.update(level,gate)){
            ++pickCount;
#ifdef VOCO_SAMPLER
            style=requestedStyle;
            cutDetail();
#endif
            headDelay=vowelDelay=-1;
            fadeHead();
            pending=overlap=0;
            notePeak=level;
        }
        notePeak=std::max(level,notePeak);
        // Retain sustain through brief input dips. Let fading notes soften.
        if(pending>=0) target=1;
        else if(held && notePeak>0)
            target=.6f+.4f*std::min(1.f,std::sqrt(level/notePeak));
        if(pick.quiet>=2){
            release();pending=-1;
        }else if(held || pending>=0){
            bellows::MpmResult result{};
            const bool valid=bellows::Mpm(history,192,6000,scratch,96,&result)
                && result.freq>=70 && result.freq<=1400 && result.clarity>=.55f;
            clarity=result.clarity;
            const float f=pending>=0 ? result.freq : follow(result.freq,level);
            // Bellows computes the normalized square difference curve in
            // scratch even if no peak passed the tracker acceptance test.
            const float support=held && hz>=70 && level>gate*2 ?
                scratch[std::clamp(int(6000/hz+.5f),1,95)]:0.f;
            if(pending>=0){
                // A second block rejects isolated spikes. Articulate before
                // pitch lock, but advance the sequence only with the vowel.
                ++pending;
                // Ignore a fading, sub-threshold scrape with no pitch evidence.
                if(pending>=2 && pending<5 && headDelay<0 && headPos==headFrames && level>=.65f*gate &&
                   (level>=gate || notePeak>1.5f*gate || clarity>.30f))
                    beginHead();
                // Two strings briefly sounding together can confuse MPM.
                // Accept the previous pitch only when its period still has
                // support in consecutive windows of a strong ringing note.
                overlap=(pending>=5 && support>.21f) ? overlap+1:0;
                if(valid && pending>=4 && (clarity>.8f || (pending>=5 && clarity>.66f) || pending>=7)) start(f);
                else if(pending>=8 && overlap>=2 && !valid){++carried;start(hz);}
                else if(pending>=20){release();pending=-1;}
            }else if(!valid){
                // A quiet gate always wins. While held, require evidence
                // near the current period instead of indefinitely freezing.
                unsupported=support>.28f ? 0:unsupported+1;
                if(++missing>=120 || unsupported>=40) release();
            }else{
                missing=unsupported=0;
                // Only a pick advances the index. Ignore isolated octave errors.
                if(std::abs(hz-f)<.09f*hz){
                    hz+=.60f*(f-hz); shifts=0;
                }else{
                    if(std::abs(candidate-f)>.055f*f) shifts=0;
                    candidate=f;
                    if(++shifts>=4){hz=f;shifts=0;}
                }
                voice[current].SetFrequency(hz);
            }
        }
        std::move(history+30,history+192,history);
    }
    float mix(float body){
        float h=0;
        if(headPos<headFrames){
            h=heads[headFrames*headSlot+headPos++];
            if(headFade){
                h*=headFade/384.f;
                if(!--headFade) headPos=headFrames;
            }
        }
#ifdef VOCO_SAMPLER
        if(detailPos<detailEnd){
            // Ramp in against the original 8 ms fade. A new pick or
            // mute can shorten this window at any time.
            float w=std::min({1.f,(detailPos-detailStart)/384.f,(detailEnd-detailPos)/240.f});
            h+=w*detail[detailSlot].samples[detailPos++];
        }
#endif
        return std::clamp(body*envelope+h,-.98f,.98f);
    }
    void process(const float* input,float* output,int n){
        float right[hop];
        while(n>0){
            int size=std::min(n,hop-phase);
            for(int j=0;j<size;++j){
                const float v=mains.tick(input[j],pick.quiet>=2);
                pick.push(v,gate);
                power+=v*v;
                sub+=v;
                if(++phase%8==0){history[161+phase/8]=sub*.125f;sub=0;}
            }
            std::fill_n(output,size,0.f);
            std::fill_n(right,size,0.f);
            for(auto& v:voice) v.Process(output,right,0,size);
            for(int j=0;j<size;++j){
                envelope+=(target-envelope)*(target>envelope?.002f:.00045f);
                output[j]=mix(output[j]);
            }
            if(phase==hop){phase=0;analyze();}
            n-=size; input+=size;output+=size;
        }
    }
};
}
