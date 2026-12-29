// SPDX-License-Identifier: GPL-2.0-only
#include "slices.h"
#include "../desktop/audio.h"
#include <bellows/analysis/pitch.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <numeric>

namespace slices {
using namespace std;

static float energy(const Audio& x,int a,int b){
    double total=0;
    for(int i=a;i<b;i++) total+=x[i]*x[i];
    return float(sqrt(total/max(1,b-a)));
}

// Measure a local 40 ms voiced window, not the pitch of the initial fricative.
struct Frame {
    int pos;
    float rms, pitch=0, clarity=0;
};
static Frame measure(const Audio& x,int pos){
    Frame f{pos,energy(x,pos-960,pos+960)};
    if(f.rms<.00001f) return f;
    float v[240],scratch[120];
    float dc=0;
    for(int i=0;i<240;i++){
        auto at=x.begin()+pos-960+i*8;
        v[i]=accumulate(at,at+8,0.f)/8;
        dc+=v[i]/240;
    }
    // De-emphasize upper formants. Otherwise a strong high partial can
    // push the strongest correlation out to a multiple of the true period.
    float previous=v[0];
    for(int i=0;i<239;i++){
        float current=v[i];
        v[i]=.25f*(previous+2*current+v[i+1])-dc;
        previous=current;
    }
    v[239]-=dc;
    bellows::MpmResult r{};
    if(!bellows::Mpm(v,240,6000,scratch,120,&r)) return f;
    // On a formant-rich vowel MPM may select a period spanning several
    // cycles. Prefer a shorter divisor only with a substantial local peak.
    float hz=r.freq, clarity=r.clarity;
    for(int tau=6;tau<=80 && r.freq<280;tau++){
        float a=scratch[tau-1],b=scratch[tau],c=scratch[tau+1];
        if(b<=a || b<c || b<max(.46f,.78f*r.clarity)) continue;
        float shift=.5f*(a-c)/(a+c-2*b);
        float shorter=6000.f/(tau+shift);
        float ratio=shorter/r.freq;
        if(shorter<=950 && ratio>=1.87f && abs(ratio-round(ratio))<.09f){
            hz=shorter;clarity=min(1.f,b-.25f*(a-c)*shift);
            break;
        }
    }
    if(hz>=75 && hz<=950){f.pitch=hz;f.clarity=clarity;}
    return f;
}

void analyze(const Audio& x,Cut& c,int preferred){
    if(c.begin<0 || c.end>int(x.size()) || c.end-c.begin<minimum)
        throw Error{L"每片至少需要 80 ms，请扩大边界或合并相邻片段。"};
    const int lo=c.begin+margin, hi=c.end-margin;
    vector<Frame> frames;
    float peak=1e-6f;
    for(int p=lo;p<=hi;p+=hop){
        frames.push_back(measure(x,p));
        peak=max(peak,frames.back().rms);
    }
    // Long words may finish with a different vowel. Prefer the first strong,
    // stable one, leaving the end available for an explicit user selection.
    int best=0, run=0;
    float top=-1e9f;
    for(int i=0;i<int(frames.size());++i){
        const auto& f=frames[i];
        int stable=0;
        for(int direction:{-1,1}){
            for(int k=i+direction;k>=0 && k<int(frames.size()) && abs(k-i)<=12;k+=direction){
                const auto& other=frames[k];
                if(other.clarity<.45f || other.rms<.10f*peak || abs(other.pitch-f.pitch)>.095f*f.pitch) break;
                stable++;
            }
        }
        float target=c.begin+min(.54f*(c.end-c.begin),.185f*rate);
        float score=f.clarity+.35f*min(f.rms/peak,.9f)+.025f*min(stable,14)
                    -.20f*min(2.f,abs(f.pos-target)/7200.f);
        if(f.rms<.10f*peak) score-=2;
        if(preferred>=0) score=-float(abs(f.pos-clamp(preferred,lo,hi)));
        if(score>top){top=score;best=i;run=stable;}
    }
    auto f=frames[best];
    // Prefer a stable full-frequency patch over a weak subharmonic picked
    // inside a noisy transition. Leave a manually placed marker untouched.
    if(preferred<0 && f.pitch>0 && f.pitch<240 && f.clarity<.72f){
        int longest=0, n=0;
        for(int i=0;i<int(frames.size());i++){
            auto& q=frames[i];
            if(q.clarity>.48f && abs(q.pitch-2*f.pitch)<.13f*f.pitch && q.rms>.15f*peak) ++n;
            else n=0;
            if(n>longest){longest=n;best=i-n/2;}
        }
        if(longest>=6){f=frames[best];run=longest-1;}
    }
    c.center=f.pos;
    c.root=f.pitch;
    c.clarity=f.rms>=.07f*peak?f.clarity:0.f;
    c.stableMs=f.pitch>0 ? min((c.end-c.begin)/48,40+5*run) : 0;
}

// Adaptive gate with hysteresis. Gaps, rather than words or beats, define
// syllables. Leading/trailing guards keep aspirated onsets and avoid clicks.
vector<Cut> detect(const Audio& x,int gapMs){
    if(x.size()<minimum || x.size()>maxFrames) throw Error{L"WAV 长度应为 80 ms 到 60 秒。"};
    vector<float> env;
    for(int i=0;i<int(x.size());i+=hop) env.push_back(energy(x,i,min(i+hop,int(x.size()))));
    auto sorted=env;
    sort(sorted.begin(),sorted.end());
    float high=sorted.back(), floor=sorted[sorted.size()/10];
    if(high<.0001f) throw Error{L"录音接近静音，请检查输入电平。"};
    float open=clamp(floor*3.5f,high*.028f,high*.13f), close=open*.58f;
    vector<Cut> cuts;
    int first=-1,last=-1;
    auto flush=[&](){
        if(first>=0 && last-first+1>=10){
            int a=max(0,(first-2)*hop), b=min(int(x.size()),(last+4)*hop);
            if(b-a>=minimum){
                if(cuts.size()>=maxSlots)
                    throw Error{L"检测到超过 16 片。可提高分隔间距重试，或只导入一小段。"};
                Cut c{a,b};
                analyze(x,c);
                cuts.push_back(c);
            }
        }
        first=last=-1;
    };
    int gap=clamp(gapMs/5,6,60);
    for(int i=0;i<int(env.size());i++){
        if(first<0){
            if(env[i]>=open) first=last=i;
        } else if(env[i]>=close) last=i;
        else if(i-last>=gap) flush();
    }
    flush();
    if(cuts.empty()) throw Error{L"没有找到有效片段。请录制更长的单音，每字建议 250–500 ms。"};
    return cuts;
}

static uint32_t word(const vector<uint8_t>& data,size_t at){
    if(at+4>data.size()) throw Error{L"文件不完整，请重新导出。"};
    uint32_t v; memcpy(&v,data.data()+at,4);return v;
}

static void checkAudio(const Audio& x){
    for(float a:x) if(!isfinite(a) || abs(a)>4.f) throw Error{L"音频数据异常，请重新导出 PCM WAV。"};
}

// VCS1 stores the actual mono waveform and editable positions. Never store
// or trust precomputed pointer offsets, pitch or gain from external files.
static Project reopen(const vector<uint8_t>& bytes){
    uint32_t n=word(bytes,4),count=word(bytes,8);
    if(n<minimum || n>maxFrames || count<1 || count>maxSlots || bytes.size()!=12+16*count+4*n)
        throw Error{L"音色工程长度或片数不正确。"};
    Project p;
    p.audio.resize(n);
    memcpy(p.audio.data(),bytes.data()+12+16*count,n*4);
    checkAudio(p.audio);
    int last=0;
    for(unsigned j=0;j<count;++j){
        size_t i=12+j*16;
        uint32_t a=word(bytes,i),b=word(bytes,i+4),v=word(bytes,i+8);
        if(a>n || b>n || a<unsigned(last) || b<a+minimum || v<a+margin || v>b-margin)
            throw Error{L"音色工程中的切片边界无效。"};
        Cut c{int(a),int(b)};
        analyze(p.audio,c,int(v));
        auto shift=word(bytes,i+12);
        if(shift>2) throw Error{L"音色工程八度值无效。"};
        c.octave=int(shift)-1;
        p.cuts.push_back(c);last=int(b);
    }
    return p;
}

vector<Cut> selectRange(const Project& p,int a,int b,Selection mode,int gapMs){
    if(a<0 || b>int(p.audio.size()) || b-a<minimum)
        throw Error{L"选区至少需要 80 ms，请向外拖动两侧把手。"};
    if(mode==Selection::DetectInside){
        auto cuts=detect(Audio(p.audio.begin()+a,p.audio.begin()+b),gapMs);
        for(auto& c:cuts){c.begin+=a;c.end+=a;c.center+=a;}
        return cuts;
    }
    vector<Cut> cuts;
    if(mode==Selection::ReplaceOverlaps){
        for(auto& c:p.cuts) if(c.end<=a || c.begin>=b) cuts.push_back(c);
    }
    if(cuts.size()>=maxSlots) throw Error{L"已有 16 片，请删除一片或框选要替换的片段。"};
    Cut c{a,b};
    analyze(p.audio,c);
    auto pos=lower_bound(cuts.begin(),cuts.end(),a,[](const Cut& x,int t){return x.begin<t;});
    cuts.insert(pos,c);
    return cuts;
}

Project load(const filesystem::path& path,int gapMs,bool manualFallback){
    ifstream in(path,ios::binary|ios::ate);
    auto size=in.tellg();
    if(size<12 || size>64*1024*1024) throw Error{L"文件无法读取或超过 64 MB。"};
    vector<uint8_t> data(static_cast<size_t>(size));
    if(!in.seekg(0).read(reinterpret_cast<char*>(data.data()),size)) throw Error{L"读取文件失败。"};
    if(!memcmp(data.data(),"VCS1",4)) return reopen(data);
    if(memcmp(data.data(),"RIFF",4) || memcmp(data.data()+8,"WAVE",4) || word(data,4)>data.size()-8)
        throw Error{L"请选择完整的 WAV 文件或 VCS 音色工程。"};
    bool ok=false,hasData=false;
    // All supported formats have a known block size. Reject invalid sample
    // rates, duplicated format chunks and partial frames before decoding.
    unsigned align=0;
    for(size_t pos=12;pos+8<=data.size();){
        size_t len=word(data,pos+4);
        if(pos+8+len>data.size()) throw Error{L"WAV 音频块不完整。"};
        if(!memcmp(data.data()+pos,"fmt ",4) && len>=16){
            unsigned fmt=word(data,pos+8)&65535,ch=word(data,pos+8)>>16;
            unsigned sr=word(data,pos+12),bits=word(data,pos+20)>>16;
            if(ok) throw Error{L"WAV 格式块重复，建议重新导出。"};
            align=word(data,pos+20)&65535;
            if(fmt==65534 && len>=40) fmt=word(data,pos+32);
            ok=(ch==1||ch==2) && align==ch*(bits/8) && sr>=16000 && sr<=96000 &&
                ((fmt==1 && (bits==16||bits==24||bits==32)) || (fmt==3&&bits==32));
            if(!ok) throw Error{L"要求单声道或立体声，16–96 kHz，PCM 16/24/32 位或 float32。"};
        }
        if(!memcmp(data.data()+pos,"data",4)){
            if(!ok || !align || !len || len%align || hasData) throw Error{L"WAV 数据块无效，请重新导出。"};
            hasData=true;
        }
        pos+=8+len+(len&1);
    }
    if(!ok || !hasData) throw Error{L"WAV 缺少格式或声音数据。"};
    auto cfg=ma_decoder_config_init(ma_format_f32,0,rate);
    cfg.encodingFormat=ma_encoding_format_wav;
    ma_decoder d{};
    if(ma_decoder_init_memory(data.data(),data.size(),&cfg,&d)!=MA_SUCCESS)
        throw Error{L"无法解码。请导出标准 PCM WAV。"};
    struct Finish {ma_decoder* d; ~Finish(){ma_decoder_uninit(d);}} finish{&d};
    const int channels=int(d.outputChannels);
    if(channels<1 || channels>2) throw Error{L"仅支持单声道或立体声。"};
    Audio raw((maxFrames+1)*channels);
    ma_uint64 n=0;
    auto result=ma_decoder_read_pcm_frames(&d,raw.data(),maxFrames+1,&n);
    if((result!=MA_SUCCESS && result!=MA_AT_END) || n<minimum || n>maxFrames)
        throw Error{L"WAV 时长须在 80 ms 和 60 秒之间。"};
    raw.resize(n*channels);
    checkAudio(raw);
    Project p;
    p.audio.resize(n);
    double left=0,right=0,sum=0;
    for(size_t j=0;j<n;j++){
        float l=raw[j*channels],r=raw[j*channels+channels-1];
        p.clipped|=max(abs(l),abs(r))>=.9999f;
        left+=l*l;right+=r*r;sum+=(l+r)*(l+r)*.25;
        p.audio[j]=(l+r)*.5f;
    }
    if(channels==2 && sum<.06*max(left,right)){
        for(size_t j=0;j<n;j++) p.audio[j]=raw[j*2+(right>left)];
        p.channelFallback=true;
    }
    // Remove DC and subsonic rumble before thresholding.
    float dc=0;
    for(float& a:p.audio){dc+=.0046f*(a-dc);a-=dc;}
    try{p.cuts=detect(p.audio,gapMs);}
    catch(const Error&){
        if(!manualFallback) throw;
        // Keep the full waveform for free selection, even for >16 words.
        // An empty draft cannot be saved or applied.
    }
    return p;
}

void save(const Project& p,const filesystem::path& path){
    ofstream out(path,ios::binary);
    auto put=[&](uint32_t v){out.write(reinterpret_cast<const char*>(&v),4);};
    out.write("VCS1",4);put(uint32_t(p.audio.size()));put(uint32_t(p.cuts.size()));
    for(auto& c:p.cuts){put(c.begin);put(c.end);put(c.center);put(c.octave+1);}
    out.write(reinterpret_cast<const char*>(p.audio.data()),p.audio.size()*sizeof(float));
    out.close();
    if(!out) throw Error{L"保存失败，请检查目录权限或磁盘空间。"};
}
}
