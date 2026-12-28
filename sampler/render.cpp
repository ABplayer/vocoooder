// SPDX-License-Identifier: GPL-2.0-only
// Desktop-only bank preparation. No WORLD calls are made in the device callback.
#include "slices.h"
#include "player.h"
#include <world/cheaptrick.h>
#include <world/d4c.h>
#include <world/synthesis.h>
#include <algorithm>
#include <cmath>

namespace slices {
using namespace std;
namespace {
constexpr int fft=2048, bins=fft/2+1, head=3840;
constexpr double pi=3.141592653589793;
using Row=vector<double>;
struct Matrix {
    vector<Row> data;
    vector<double*> rows;
    explicit Matrix(int n):data(n,Row(bins)){
        for(auto& r:data) rows.push_back(r.data());
    }
};
double smooth(double x){
    x=clamp(x,0.,1.);
    return x*x*(3-2*x);
}
double interp(const Row& row,double i){
    int j=clamp(int(i),0,bins-2);
    return row[j]+(row[j+1]-row[j])*clamp(i-j,0.,1.);
}
double curve(double freq,const Row& positions,const Row& y){
    for(size_t i=1;i<positions.size();i++) if(freq<=positions[i])
        return y[i-1]+(y[i]-y[i-1])*(freq-positions[i-1])/(positions[i]-positions[i-1]);
    return y.back();
}
double rms(const Row& a,int lo,int hi){
    double sum=0;
    for(int i=lo;i<hi;i++) sum+=a[i]*a[i];
    return sqrt(sum/(hi-lo)+1e-16);
}

struct Vowel {
    Row wave, times;
    int anchor;
    double root;
    Matrix env, noise;
    explicit Vowel(const Audio& samples,const Cut& cut):
        wave(samples.begin()+cut.begin,samples.begin()+cut.end),
        anchor(cut.center-cut.begin),root(cut.root*exp2(cut.octave)),
        env(min(anchor/hop,70)+8),noise(min(anchor/hop,70)+8){
        if(!cut.usable() || root<75 || root>950) throw Error{L"元音不够稳定。请把黄线移到清晰的人声中段。"};
        double peak=1e-8;
        for(double x:wave) peak=max(peak,abs(x));
        for(auto& x:wave) x/=peak;
        int n=int(env.rows.size());
        // Align the grid to the selected vowel, including both neighbours.
        // Limit analysis work on long recordings. Keep the leading transient
        // and the 11 frames around the selected point at 5 ms spacing.
        int mid=n-8;
        for(int i=0;i<n;i++){
            int frame=anchor+(i-mid)*hop;
            if(anchor/hop>70 && i<mid-5) frame=int((anchor-5*hop)*double(i)/(mid-5));
            times.push_back(clamp(frame,480,int(wave.size())-480)/double(rate));
        }
        Row f(n,root);
        CheapTrickOption opt;
        InitializeCheapTrickOption(rate,&opt);
        opt.fft_size=fft;
        CheapTrick(wave.data(),int(wave.size()),rate,times.data(),f.data(),n,&opt,env.rows.data());
        D4COption ap;
        InitializeD4COption(&ap);
        ap.threshold=0;
        D4C(wave.data(),int(wave.size()),rate,times.data(),f.data(),n,fft,&ap,noise.rows.data());
        for(int i=0;i<n;i++) for(int j=0;j<bins;j++){
            double& v=env.data[i][j];
            if(!isfinite(v) || !isfinite(noise.data[i][j])) throw Error{L"元音分析失败，请换一个延音位置。"};
            v=log(max(1e-12,v));
        }
    }

    void onset(Bank& bank,int slot) const {
        int n=std::min(5760,int(wave.size()));
        bank.attacks[slot]={int(bank.data.size()),n,min(n,anchor),float(root)};
        bank.data.insert(bank.data.end(),wave.begin(),wave.begin()+n);
        auto out=bank.data.data()+slot*head;
        // Keep the source consonant at normal speed while the tracker locks.
        double lp=0;
        double gain=.103/max(.015,rms(wave,0,head));
        for(int i=0;i<head;i++){
            lp+=.12*(wave[i]-lp);
            double x=(wave[i]-.72*lp)*gain*smooth(i/52.)*smooth((head-i-1)/1800.);
            out[i]=float(clamp(x,-.4,.4));
        }
    }

    void layer(Bank& bank,int slot,int l) const {
        double hz=440.*exp2((fixed::rootKey(l)-69)/12.);
        int turns=int(round(.267*hz));
        int length=int(round(turns*rate/hz));
        int start=clamp(anchor+1680,head,18240);
        int warmup=12*hop, wrap=6*hop;
        int n=(warmup+start+length+wrap)/hop+6;
        Matrix spectra(n),ap(n);
        Row pitches(n,hz),tilt(bins),lower(bins),upper(bins);
        double scale=clamp(pow(hz/root,.105),.855,1.04);
        const Row bands={0,800,1400,2400,3700,5000};
        for(int b=0;b<bins;b++){
            double freq=b*double(rate)/fft;
            lower[b]=curve(freq,bands,{.03,.18,.28,.44,.62,.85});
            upper[b]=curve(freq,bands,{.10,.32,.41,.57,.72,.98});
            tilt[b]=curve(freq,{0,500,1800,3200,4500,6000,10000},
                                {1.25,1.16,.95,.8,.50,.21,.025});
        }
        int mid=int(times.size())-8;
        for(int i=0;i<n;i++){
            int sample=i*hop-warmup;
            double angle=2*pi*(sample-start)/length;
            double mix=smooth((sample-start+3000)/2520.);
            double src=clamp(sample/double(start-1680),0.,1.)*mid;
            double pos=src*(1-mix)+(mid+2.5*sin(angle))*mix;
            pitches[i]*=1+mix*(.003*sin(angle)+.0015*sin(3*angle)+.001*sin(7*angle));
            // Average log power over adjacent frames, retaining the movement
            // of the original vowel without pulling another consonant into it.
            double total=0;
            int base=int(pos);
            Row lp(bins),air(bins);
            for(int k=max(0,base-4);k<=min(int(times.size())-1,base+5);k++){
                double w=exp(-.5*(pos-k)*(pos-k)/3.24);
                total+=w;
                for(int b=0;b<bins;b++){
                    lp[b]+=env.data[k][b]*w;
                    air[b]+=noise.data[k][b]*w;
                }
            }
            double sum=0;
            for(int b=0;b<bins;b++){
                double p=exp(interp(lp,b/scale)/total)*tilt[b]*tilt[b];
                spectra.data[i][b]=p;
                sum+=p;
                ap.data[i][b]=clamp(interp(air,b/scale)/total,lower[b],upper[b]);
            }
            for(auto& v:spectra.data[i]) v/=sum;
        }
        Row y(n*hop);
        Synthesis(pitches.data(),n,spectra.rows.data(),ap.rows.data(),fft,5.,rate,int(y.size()),y.data());
        // One continuous pitched articulation flowing into a circular vowel.
        // Fade the two wrap edges at the same mean pitch and phase.
        int first=warmup+start;
        for(int i=0;i<wrap;i++){
            double w=smooth(i/double(wrap-1));
            y[first+i]=y[first+i]*w+y[first+length+i]*(1-w);
        }
        double level=rms(y,first,first+length);
        if(!isfinite(level) || level<1e-7) throw Error{L"元音合成电平无效，请换一个元音。"};
        double gain=.145/level;
        int offset=int(bank.data.size());
        bank.zones[l][slot]={offset,start+length+4,start,start+length,1};
        bank.data.resize(offset+start+length+4);
        auto out=bank.data.data()+offset;
        for(int i=0;i<start+length;i++){
            double v=y[warmup+i]*gain;
            if(i<start) v*=.28+.72*smooth((i-480)/2200.);
            if(!isfinite(v)) throw Error{L"合成失败，请换一个元音。"};
            // Soft knee only on exceptional peaks. Preserve the ordinary waveform.
            if(abs(v)>.72) v=copysign(.72+.15*tanh((abs(v)-.72)/.15),v);
            out[i]=float(v);
        }
        out[start-1]=out[start+length-1];
        copy_n(out+start,4,out+start+length);
    }
};
}

Bank render(const Project& project,atomic<int>* progress){
    Bank bank;
    if(project.cuts.empty() || project.cuts.size()>maxSlots) throw Error{L"请准备 1–16 个音节。"};
    bank.count=int(project.cuts.size());
    bank.data.resize(bank.count*head);
    for(int i=0;i<bank.count;i++){
        const auto& c=project.cuts[i];
        if(c.begin<0 || c.end>int(project.audio.size()) || c.end-c.begin<minimum ||
           c.center<c.begin+margin || c.center>c.end-margin || !c.usable())
            throw Error{L"第 "+to_wstring(i+1)+L" 片没有找到可靠元音。请调整黄线，或删除该片。"};
        Vowel vowel(project.audio,c);
        vowel.onset(bank,i);
        for(int l=0;l<fixed::pitchLayers;l++){
            vowel.layer(bank,i,l);
            if(progress) progress->store(fixed::pitchLayers*i+l+1);
        }
    }
    return bank;
}

Audio audition(const Project& p,int index,float hz,int style){
    // Preview the actual playback path, with a 15 ms lead for pitch lock.
    const auto& c=p.cuts.at(index);
    Bank bank;
    bank.data.resize(head);
    Vowel v(p.audio,c);
    v.onset(bank,0);
    int layer=fixed::chooseLayer(hz,style);
    v.layer(bank,0,layer);
    for(int i=0;i<fixed::pitchLayers;i++) bank.zones[i][0]=bank.zones[layer][0];
    fixed::Player player;
    player.bind(bank.data.data(),bank.zones,1,bank.attacks);
    player.style=style;
    player.pending=2;
    player.beginHead();
    Audio out(rate+2400);
    for(int i=0;i<720;i++) out[i]=player.mix(0);
    player.start(hz);
    float right[hop]{};
    for(int j=720;j<int(out.size());j+=hop){
        if(j==rate) player.release();
        fill_n(right,hop,0.f);
        player.voice[player.current].Process(out.data()+j,right,0,hop);
        for(int i=0;i<hop;i++) out[j+i]=player.mix(out[j+i]);
    }
    return out;
}
}
