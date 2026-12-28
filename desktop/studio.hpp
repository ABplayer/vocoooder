#pragma once
#include "../dsp/engine.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
constexpr int SR=48000, N=240;
constexpr const char* tracks[]={"01-Dry.wav","02-Wet.wav","03-Out.wav"};
inline float db(float x) { return 20*std::log10(std::max(.000001f,x)); }
inline float lin(int d) {return std::pow(10.f,d/20.f);}

struct Block {
    float data[3][N]{};
    bool rescue=false, vocoder=false, frozen=false;
    int n=0, note=0, mode=0, gate=0, mix=0, gain=0;
    float hz=0, us=0, threshold=0;
    bool automatic=true;
#ifdef VOCO_SAMPLER
    int style=2,rootKey=-1,detailMs=0;
    int picks=0,heads=0,headMs=-1,vowelMs=-1,carried=0;
#endif
    uint64_t start=0;
};
struct Stats {
    float peak[3]{}, rms[3]{};
    int clips[3]{};
    explicit Stats(const Block& b) {
        for(int c=0;c<3;++c) {
            for(int i=0;i<b.n;++i) {
                float x=std::abs(b.data[c][i]);
                peak[c]=std::max(peak[c],x);
                rms[c]+=x*x;
                clips[c]+=x>=.99997f;
            }
            rms[c]=std::sqrt(rms[c]/b.n);
        }
    }
};

// Device thread publishes 5 ms blocks. Only the window thread touches files.
struct Studio {
    std::unique_ptr<Engine,decltype(&engine_free)> engine{engine_new(.012f),engine_free};
    bool vocoder=false; // constant for one stream
    std::atomic<bool> automatic{true};
    std::atomic<int> mode{0}, gate{-38}, gain{-12};
#ifdef VOCO_SAMPLER
    std::atomic<int> style{2};
#endif
    std::atomic<bool> rewind{false};
    std::atomic<unsigned> dropped{0}, head{0}, tail{0};
    static constexpr unsigned capacity=1024;
    std::array<Block,capacity> ring;
    Block current;
    uint64_t position=0;
    float wetGain=0;
    void publish(){
        if(!current.n) return;
        unsigned h=head.load(std::memory_order_relaxed), next=(h+1)%capacity;
        if(next==tail.load(std::memory_order_acquire)) ++dropped;
        else {
            ring[h]=current;
            head.store(next,std::memory_order_release);
        }
        current.n=0;
    }
    bool pop(Block& b){
        unsigned t=tail.load(std::memory_order_relaxed);
        if(t==head.load(std::memory_order_acquire)) return false;
        b=ring[t];
        tail.store((t+1)%capacity,std::memory_order_release);
        return true;
    }
    // Stereo input pair from WASAPI, one instrument channel selected. Mono demo uses stride 1.
    void process(const float* input, int stride, float* stereo, int frames){
        while(frames>0){
            auto t=Clock::now();
            auto& b=current;
            if(!b.n){
                b.start=position;
                b.mode=mode.load()==2 ? 2 : 0; b.mix=100; b.gain=gain.load(); b.gate=gate.load();
                b.us=0; b.rescue=false; b.frozen=false; b.vocoder=vocoder;
                engine_gate(engine.get(),lin(b.gate));
                b.automatic=automatic.load();
                engine_auto_gate(engine.get(),b.automatic);
#ifdef VOCO_SAMPLER
                engine_style(engine.get(),style.load());
#endif
                if(rewind.exchange(false)) engine_rewind(engine.get());
            }
            int count=std::min(N-b.n,frames);
            for(int i=0;i<count;++i) b.data[0][b.n+i]=input?input[i*stride]:0.f;
            b.note=engine_process(engine.get(),b.data[0]+b.n,b.data[1]+b.n,count,&b.hz);
            b.threshold=engine_threshold(engine.get());
#ifdef VOCO_SAMPLER
            engine_articulation(engine.get(),&b.style,&b.rootKey,&b.detailMs);
            engine_timing(engine.get(),&b.picks,&b.heads,&b.headMs,&b.vowelMs,&b.carried);
#endif
            b.frozen|=engine_frozen(engine.get())!=0;
            b.rescue|=engine_sustaining(engine.get())!=0;
            // Keep DI available for analysis, but never route it to live output.
            float g=b.mode==2?lin(b.gain):0.f;
            for(int i=0;i<count;++i){
                wetGain+=.025f*(g-wetGain);
                int j=b.n+i;
                float v=std::clamp(wetGain*b.data[1][j],-1.f,1.f);
                b.data[2][j]=v;
                if(stereo) stereo[2*i]=stereo[2*i+1]=v;
            }
            if(input) input+=count*stride;
            if(stereo) stereo+=2*count;
            position+=count;
            frames-=count;
            b.n+=count;
            b.us+=std::chrono::duration<float,std::micro>(Clock::now()-t).count();
            if(b.n==N) publish();
        }
    }
};

// Mono 24-bit PCM. Refresh headers periodically so an interrupted take is recoverable.
#include "report.hpp"
struct Take {
    int slotCount=16;
    Report report;
    fs::path folder;
    std::ofstream wav[3],csv;
    uint32_t frames=0;
    int previous=0, triggers=0;
    float peaks[3]{}, maxUs=0;
    double energy[3]{};
    uint64_t clips[3]{};
    bool active=false;
    static void header(std::ofstream& f,uint32_t n){
        uint32_t size=n*3, riff=size+36+(size&1), rate=SR, bytes=SR*3, fmt=16;
        uint16_t pcm=1,mono=1,align=3,bits=24;
        auto put=[&](auto v){f.write(reinterpret_cast<const char*>(&v),sizeof v);};
        f.seekp(0);
        f.write("RIFF",4); put(riff); f.write("WAVEfmt ",8); put(fmt);
        put(pcm); put(mono); put(rate); put(bytes); put(align); put(bits);
        f.write("data",4); put(size);
        f.seekp(44+size);
    }
    bool open(const fs::path& dest, int note){
        std::error_code ec;
        if(!fs::create_directories(dest,ec)) return false;
        folder=dest;
        previous=note;
        for(int i=0;i<3;i++){
            wav[i].open(dest/tracks[i],std::ios::binary);
            header(wav[i],0);
        }
        csv.open(dest/"metrics.csv");
        csv<<"time_s,frames,sequence_count,slot,input_hz,mode,wet_percent,level_db,gate_db,process_us,rescue_active,algorithm,freeze_active,auto_gate,effective_gate_dbfs";
        for(auto key:{"dry","wet","out"})
            csv<<","<<key<<"_peak_dbfs,"<<key<<"_rms_dbfs,"<<key<<"_clip_samples";
#ifdef VOCO_SAMPLER
        csv<<",pick_count,head_count,head_wait_ms,vowel_wait_ms,carried_count,articulation_mode,zone_midi,detail_end_ms";
#endif
        csv<<",version\n";
        active=good();
        return active;
    }
    bool good() const {return csv && wav[0] && wav[1] && wav[2];}
    bool append(const Block& b,const Stats& s){
        report.sample(s,b);
        csv<<std::setprecision(10)<<frames/double(SR)<<','<<b.n<<','<<b.note<<','<<(b.note?(b.note-1)%slotCount+1:0)
           <<','<<b.hz<<','<<b.mode<<','<<b.mix<<','<<b.gain<<','<<b.gate<<','<<b.us<<','<<b.rescue<<','
#ifdef VOCO_SAMPLER
           <<"sampler"
#else
           <<(b.vocoder?"vocoder":"psola")
#endif
           <<','<<b.frozen<<","<<b.automatic<<","<<db(b.threshold);
        for(int c=0;c<3;c++){
            char buffer[N*3];
            for(int i=0;i<b.n;i++){
                int32_t v=std::lround(std::clamp(b.data[c][i],-1.f,1.f)*8388607.f);
                std::memcpy(buffer+i*3,&v,3);
            }
            wav[c].write(buffer,b.n*3);
            energy[c]+=double(s.rms[c])*s.rms[c]*b.n;
            peaks[c]=std::max(peaks[c],s.peak[c]);
            clips[c]+=s.clips[c];
            csv<<','<<db(s.peak[c])<<','<<db(s.rms[c])<<','<<s.clips[c];
        }
#ifdef VOCO_SAMPLER
        csv<<','<<b.picks<<','<<b.heads<<','<<b.headMs<<','<<b.vowelMs<<','<<b.carried
           <<','<<b.style<<','<<b.rootKey<<','<<b.detailMs;
#endif
        csv<<','<<VOCO_VERSION<<'\n';
        maxUs=std::max(maxUs,b.us);
        triggers+=std::max(0,b.note-previous);
        previous=b.note;
        frames+=b.n;
        if(frames%SR==0){
            for(auto& f:wav){header(f,frames); f.flush();}
            csv.flush();
        }
        return good();
    }
    bool close(unsigned dropped){
        if(!active) return false;
        active=false;
        for(auto& f:wav){
            header(f,frames);
            if(frames%2) f.put(0);
            f.close();
        }
        csv.close();
        std::ofstream summary(folder/"summary.csv");
        summary<<"track,seconds,peak_dbfs,rms_dbfs,clip_samples,triggers,max_process_us,dropped_blocks\n";
        for(int c=0;c<3;++c)
            summary<<tracks[c]<<','<<frames/double(SR)<<','<<db(peaks[c])<<','
                   <<db(std::sqrt(energy[c]/std::max(1u,frames)))<<','<<clips[c]<<','
                   <<triggers<<','<<maxUs<<','<<dropped<<'\n';
        summary.close();
        return good() && summary.good() && report.write(folder,frames,triggers,dropped,peaks,energy,clips);
    }
};
