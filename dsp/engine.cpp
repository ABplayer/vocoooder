// Mono 48 kHz. All vectors are prepared before the first process() call.
#include <algorithm>
#include "engine.h"
#include "input.h"
#include "sustain.h"
#include "vocoder.h"
#include <array>
#include <cmath>
#include <vector>

namespace {
constexpr int rate = 48000, hop = 240;
constexpr float pi = 3.14159265f;
struct Clip {
    std::vector<float> data;
    std::vector<int> marks;
    int radius = 0, anchor = 0;
    SustainTable tail;
    voc::Modulator mod;
    Clip(const float* x, int n, float root) : data(x, x+n), tail(x,n), mod(x,n) {
        if (!root) return;
        const float period = rate/root;
        radius = std::lround(period);
        // Phase-lock successive epochs to the local positive crest. Carry
        // fractional period forward to avoid cumulative rounding drift.
        float predicted = radius;
        while (predicted + 1.3f*radius < n) {
            int lo = std::max(radius, int(predicted - .23f*period));
            int hi = std::min(n-radius, int(predicted + .23f*period)+1);
            int pos = std::max_element(x+lo, x+hi)-x;
            if (!marks.empty()) {
                // Align the complete waveform, even when a harmonic dominates.
                int last=marks.back();
                float best=-2;
                for (int m=lo; m<hi; ++m) {
                    float dot=0, a=0, b=0;
                    for (int j=-radius/2; j<=radius/2; j+=2) {
                        float v=x[last+j], w=x[m+j];
                        dot+=v*w;
                        a+=v*v;
                        b+=w*w;
                    }
                    float score=dot/std::sqrt(a*b+1e-18f) - .1f*std::abs(m-predicted)/period;
                    if (score>best) { best=score; pos=m; }
                }
            }
            marks.push_back(pos);
            predicted += period + .65f*(pos-predicted);
        }
        if (marks.size()<3) {marks.clear(); return;}
        // Pick an energetic, periodic vowel grain for sustained portions.
        float best=-1;
        for (size_t i=marks.size()/3; i<marks.size()*4/5; ++i) {
            int m=marks[i];
            float dot=0, energy=0;
            for (int j=0; j<radius; ++j) {
                dot+=x[m+j]*x[m+j-radius];
                energy+=x[m+j]*x[m+j]+x[m+j-radius]*x[m+j-radius];
            }
            float score=dot/std::sqrt(energy+1e-12f);
            if (score>best || !anchor) { anchor=m; best=score; }
        }
    }
};

struct Voice {
    const Clip* clip = nullptr;
    int age = 0, cursor = 0;
    float until = 0;
    float tailMix=0, tailPhase=0, sourcePower=0;
    int weak=0;
    std::array<float,4096> sum{}, weight{};

    void grain(float target) {
        const auto& marks = clip->marks;
        // Read the original time line at normal speed, then loop the vowel.
        int stop = marks[marks.size()*4/5], start = marks[marks.size()*2/5];
        int t = age < stop ? age : start+(age-stop)%(stop-start);
        auto it = std::lower_bound(marks.begin(), marks.end(), t);
        if (it!=marks.begin() && t-*(it-1)<*it-t) --it;
        int r = clip->radius;
        // Stretch grains for large downward intervals to avoid gaps.
        int width = std::max(r, int(std::ceil(.85f*target)));
        // Preserve vowel movement until the loop, then settle on a stable grain.
        float sustain=std::clamp((age-stop*.65f)/2880.f,0.f,.8f);
        for (int j=-width; j<=width; ++j) {
            int k = (cursor+width+j)&4095;
            float w = .5f+.5f*std::cos(pi*j/width);
            float pos = *it+std::clamp((j-until)/width,-1.f,1.f)*r;
            int a = std::clamp(int(pos),0,int(clip->data.size())-2);
            float v = clip->data[a]+(clip->data[a+1]-clip->data[a])*(pos-a);
            int ref=std::clamp(a+clip->anchor-*it,0,int(clip->data.size())-2);
            float base=clip->data[ref]+(clip->data[ref+1]-clip->data[ref])*(pos-a);
            v+=sustain*(base-v);
            // On large downward shifts a stretched grain lowers all the
            // formants. Restore detail using a native-rate window at the epoch.
            if(width>r && age<stop){
                int pos0=std::clamp(*it+j,0,int(clip->data.size())-1);
                float mix=std::min(.34f,float(width-r)/width)*(1-sustain);
                v+=mix*(clip->data[pos0]-v);
            }
            sum[k] += w*v;
            weight[k] += w;
        }
    }

    float tick(float hz, bool held) {
        if (!clip) return 0;
        float y=0;
        if (clip->marks.empty()) {
            if (age<int(clip->data.size())) y=clip->data[age];
        } else {
            if (until<=0) {
                float period = rate/hz;
                grain(period);
                until += period;
            }
            --until;
            y = sum[cursor]/std::max(.5f,weight[cursor]);
            sum[cursor]=weight[cursor]=0;
            cursor=(cursor+1)&4095;
            // Preserve the original consonant transient.
            if (age<960) {
                float mix = std::clamp((age-480)/480.f,0.f,1.f);
                y = (1-mix)*clip->data[age] + mix*y;
            }
        }
        const auto& tail=clip->tail;
        if(tail.end){
            // Crossfade once per note. Never restart the consonant or start
            // a rescue after a mute or while waiting for a new attack.
            constexpr int fade=480;
            sourcePower+=y*y;
            if((age+1)%hop==0){
                weak=sourcePower<hop*tail.floorPower ? weak+1 : 0;
                sourcePower=0;
            }
            bool ending=clip->marks.empty() && age>=tail.end-fade;
            bool fading=age>=6*hop && weak>=2;
            if(tailMix>0 || (held && (ending || fading))){
                tailMix=std::min(1.f,tailMix+1.f/fade);
                y+=tailMix*(tail.sample(tailPhase)-y);
                tailPhase+=hz*tail.size/rate;
                if(tailPhase>=tail.size) tailPhase-=tail.size;
            }
        }
        ++age;
        return y;
    }
};

} // namespace

struct Engine {
    std::vector<Clip> bank;
    Voice voice;
    voc::Vocoder vocoder;
    bool useVocoder=false, automatic=true;
    voc::Mains mains;
    voc::Sensitivity sensitivity;
    float reference=.012f;
    std::array<float,360> history{};
    int phase=0, blocks=0, pending=-1, count=0, quiet=0;
    int missing=0, release=0;
    bool reacquire=false;
    float candidate=0;
    int consistent=0;
    void releaseNote(int frames){
        if(volume>0){
            volume=0;
            release=frames;
        }
    }
    float power=0, sub=0, gain=0, volume=0, hz=0, gate=.012f;

    float yin() const {
        float d[225]={}, total=0, best=.62f, fallback=0;
        for(int lag=1;lag<=224;++lag) {
            float v=0;
            int span=std::min(192,360-lag);
            for(int j=0;j<span;++j) {
                float delta=history[j]-history[j+lag];
                v+=delta*delta;
            }
            v*=192.f/span;
            total+=v;
            d[lag]=total>1e-9f ? v*lag/total : 1.f;
            if(lag>=10 && d[lag-1]<best && d[lag-2]>d[lag-1] && d[lag]>=d[lag-1]) {
                float left=d[lag-2]-d[lag-1], right=d[lag]-d[lag-1];
                float pitch=12000.f/(lag-1+.5f*(left-right)/(left+right));
                if(d[lag-1]<.18f) return pitch;
                // Allow a weaker periodic component when adjacent strings ring.
                best=d[lag-1];
                fallback=pitch;
            }
        }
        return fallback;
    }

    void analyze() {
        ++blocks;
        float level=std::sqrt(power/hop);
        float raw=std::sqrt(mains.raw/hop);
        bool mainsOnly=mains.humOnly();
        if(raw<.023f && mainsOnly && (vocoder.detector.quiet>=2 || mains.lineHops>=6)) level=0;
        level=std::min(level,raw);
        power=0;
        sensitivity.update(level,reference,vocoder.detector.quiet>=2,count>0);
        gate=automatic?sensitivity.threshold:reference;
        if(useVocoder){
            // Free-voice/CC64 equivalent: advance exactly once per pick.
            // The counter survives rests. YIN is a meter, not a trigger.
            if(vocoder.detector.update(level,gate)){
                vocoder.trigger(bank[count%bank.size()].mod);
                ++count;
            } else if(vocoder.detector.quiet>=2) vocoder.stop();
            hz=level>gate*.65f ? yin() : 0;
            std::move(history.begin()+60,history.end(),history.begin());
            return;
        }
        if(vocoder.detector.update(level,gate) && pending<0) pending=blocks;
        quiet=vocoder.detector.quiet;
        // Two silent hops confirm a mute. The 15 ms fade fits inside
        // the analysis delay, so even staccato notes have no length floor.
        if(quiet>=2) { reacquire=false; releaseNote(3*hop); pending=-1; }
        float f=!quiet ? yin() : 0;
        missing=f>0 ? 0 : missing+1;
        if(missing>=12 && pending<0 && volume>0) {reacquire=true; releaseNote(hop); }
        // Reacquire after a noisy attack instead of waiting for a new pick.
        if(reacquire && f>0 && pending<0 && volume==0 && !release && level>gate)
            pending=blocks-5;
        if(pending>=0) {
            // Start closing the previous voice one hop before replacement.
            if(blocks-pending==4 && f>0) releaseNote(hop);
            if(blocks-pending>=5 && f>0) {
                reacquire=false;
                voice=Voice{};
                voice.clip=&bank[count%bank.size()];
                ++count;
                gain=0; release=0;
                volume=std::min(1.f,std::sqrt(level*3.f));
                consistent=0;
                hz=f;
                pending=-1;
            } else if(blocks-pending>=12) { pending=-1; reacquire=true; }
        } else if(f>0 && volume>0) {
            // Reject isolated period jumps from another ringing string.
            if(std::abs(f-hz)<.09f*hz){
                hz+=.6f*(f-hz);
                consistent=0;
            } else {
                if(std::abs(candidate-f)>.055f*f) consistent=0;
                candidate=f;
                if(++consistent>=4){ hz=f; consistent=0; }
            }
        }
        std::move(history.begin()+60,history.end(),history.begin());
    }

    float tick(float x) {
        float detect=mains.tick(x,vocoder.detector.quiet>=2);
        power+=detect*detect;
        sub+=detect;
        if(++phase%4==0) {
            history[299+phase/4]=sub*.25f;
            sub=0;
        }
        vocoder.detector.push(detect,gate);
        if(phase==hop) { phase=0; analyze(); }
        if(useVocoder) return vocoder.tick(x);
        if(release>0){
            gain*=float(release-1)/release;
            --release;
        } else gain+=(volume-gain)*.012f;
        if(gain<1e-5f && volume==0) {voice.clip=nullptr;return 0;}
        return std::clamp(voice.tick(hz,volume>0 && quiet==0 && pending<0 && missing<3)*gain,-1.f,1.f);
    }
};

extern "C" {
void engine_set_vocoder(Engine* e,int enabled){
    // Set once before the first audio block (no mid-note mode changes).
    e->useVocoder=enabled!=0;
}
void engine_auto_gate(Engine* e,int enabled){e->automatic=enabled!=0;}
float engine_threshold(const Engine* e){return e->gate;}
int engine_frozen(const Engine* e){return e->vocoder.frozen;}
int engine_sustaining(const Engine* e){
    return e->voice.clip && e->voice.tailMix>0;
}
void engine_gate(Engine* e, float gate) { e->reference=gate; }
void engine_rewind(Engine* e) {
    e->count=0;
    e->vocoder.stop();
    e->voice.clip=nullptr;
    e->volume=e->gain=0;
    e->pending=-1;
    e->reacquire=false;
    e->release=e->missing=0;
}
Engine* engine_new(float gate) {
    auto* e=new Engine;
    e->reference=gate;
    return e;
}
void engine_free(Engine* e) { delete e; }
void engine_add(Engine* e,const float* x,int n,float root) {
    e->bank.emplace_back(x,n,root);
}
int engine_process(Engine* e,const float* x,float* y,int n,float* hz) {
    for(int i=0;i<n;++i) y[i]=e->tick(x[i]);
    *hz=(e->useVocoder || e->volume>0) ? e->hz : 0;
    return e->count;
}
}
