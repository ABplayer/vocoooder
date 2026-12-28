// SPDX-License-Identifier: GPL-2.0-only
#include "slices.h"
#include "player.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace slices;
static void testArticulation(){
    // Every accepted guitar pitch is at most 1.5 semitones from a root.
    for(int hz=70;hz<=1400;hz++){
        auto l=fixed::chooseLayer(float(hz),2);
        double key=69+12*std::log2(double(hz)/440);
        assert(std::abs(fixed::rootKey(l)-key)<=1.5001);
        assert(fixed::chooseLayer(float(hz),0)==fixed::chooseLayer(float(hz),1));
    }
    // A pure low vowel should not acquire a second pitch. Aperiodic
    // transients have an independent end and can be interrupted early.
    Audio x(5760);
    for(int i=0;i<int(x.size());i++) x[i]=std::sin(i*6.2831853f/240);
    fixed::Player p;
    auto& d=p.detail[0];
    d.prepare(x.data(),{0,5760,4000,200});
    assert(d.samples.empty());
    uint32_t state=42;
    for(float& a:x){state=1664525u*state+1013904223u;a=(state>>8)/8388608.f-1.f;}
    d.prepare(x.data(),{0,5760,1800,200});
    auto shortEnd=d.samples.size();
    d.prepare(x.data(),{0,5760,4000,200});
    assert(shortEnd>480 && shortEnd<=2520 && d.samples.size()>shortEnd);
    assert(d.samples.back()==0);
    p.detailEnd=int(d.samples.size());
    float energy=0;
    for(int i=0;i<960;i++){float h=p.mix(0); energy+=h*h;}
    assert(energy>.01);
    p.release();
    for(int i=0;i<240;i++) p.mix(0);
    for(int i=0;i<5760;i++) assert(p.mix(0)==0);
}

static void testSelection(){
    Project p;
    p.audio.resize(60000);
    for(int start:{5000,24000,44000})
        for(int j=0;j<10000;j++)p.audio[start+j]=.6f*std::sin(6.2831853f*j/240);
    p.cuts=detect(p.audio,70);
    assert(p.cuts.size()==3);
    auto kept=selectRange(p,24000,34000,Selection::ReplaceOverlaps);
    assert(kept.size()==3 && kept[0].begin==p.cuts[0].begin && kept[1].begin==24000 &&
           kept[1].end==34000 && kept[2].begin==p.cuts[2].begin);
    auto one=selectRange(p,6000,14500,Selection::Solo);
    assert(one.size()==1 && one[0].usable());
    auto inside=selectRange(p,19200,59000,Selection::DetectInside);
    assert(inside.size()==2 && inside[0].center>24000 && inside[1].end<=59000);
    auto merged=selectRange(p,8000,26000,Selection::ReplaceOverlaps);
    assert(merged.size()==2 && merged[0].begin==8000 && merged[1].begin==p.cuts[2].begin);
    for(auto pair:{std::pair<int,int>{0,3839},{0,60001},{-1,4800},{54000,43000}}){
        try{selectRange(p,pair.first,pair.second,Selection::Solo);assert(false);}catch(const Error&){}
    }
    assert(selectRange(p,0,minimum,Selection::Solo).front().end==minimum);
    assert(p.cuts.size()==3 && p.audio.size()==60000);
    p.audio.resize(17*minimum);
    p.cuts.clear();
    for(int j=0;j<16;j++) p.cuts.push_back({j*minimum,(j+1)*minimum});
    try{selectRange(p,16*minimum,17*minimum,Selection::ReplaceOverlaps);assert(false);}catch(const Error&){}
    assert(selectRange(p,minimum,2*minimum,Selection::ReplaceOverlaps).size()==16);
}

int main(int argc,char** argv){
    testArticulation();testSelection();
    assert(argc==4);
    try{
        bool manual=std::stoi(argv[3])==2;
        auto project=load(argv[1],std::stoi(argv[2]),manual);
        if(manual){
            assert(!project.audio.empty() && project.cuts.empty());
            assert(!selectRange(project,0,12000,Selection::Solo).empty());
            return 0;
        }
        std::cout<<project.cuts.size()<<" "<<project.channelFallback<<"\n";
        for(auto& c:project.cuts){
            std::cout<<c.begin<<" "<<c.end<<" "<<c.center<<" "<<c.root<<" "<<c.usable()<<"\n";
            assert(c.begin+minimum<=c.end && c.center>=c.begin+margin && c.center<=c.end-margin);
        }
        if(std::stoi(argv[3])==0) return 0;
        project.cuts.front().octave=1;
        save(project,"saved.vcs");
        auto restored=load("saved.vcs",70);
        assert(restored.audio==project.audio && restored.cuts.size()==project.cuts.size());
        for(size_t i=0;i<project.cuts.size();i++){
            auto a=project.cuts[i],b=restored.cuts[i];
            assert(a.begin==b.begin && a.end==b.end && a.root==b.root && a.center==b.center && a.octave==b.octave);
            auto preview=audition(restored,int(i),i%2?110:220);
            assert(preview.size()==50400);
            for(auto f:preview) assert(std::isfinite(f));
        }
        std::atomic<int> done{0};
        auto bank=render(restored,&done);
        assert(done==fixed::pitchLayers*bank.count);
        fixed::Player player;
        player.bind(bank.data.data(),bank.zones,bank.count,bank.attacks);
        float left[240],right[240];
        // Monitor preview must match the actual head/voice transition.
        for(int style=0;style<3;style++){
            auto reference=audition(restored,0,220,style);
            fixed::Player live;
            live.bind(bank.data.data(),bank.zones,bank.count,bank.attacks);
            live.style=style;live.pending=2;live.beginHead();
            for(int i=0;i<720;i++) assert(live.mix(0)==reference[i]);
            live.start(220);
            assert(live.layer==fixed::chooseLayer(220,style));
            assert(style || !live.detailEnd);
            for(int j=720;j<48000;j+=240){
                std::fill_n(left,240,0.f);std::fill_n(right,240,0.f);
                live.voice[live.current].Process(left,right,0,240);
                for(int i=0;i<240;i++) assert(std::abs(live.mix(left[i])-reference[i+j])<1e-6f);
            }
        }
        // Switch during sustain. The current vowel stays in its original
        // zone, and only the next accepted pick uses the requested style.
        fixed::Player changing;
        changing.bind(bank.data.data(),bank.zones,bank.count,bank.attacks);
        changing.style=0;
        changing.start(220);
        changing.requestedStyle=2;
        changing.pick.quiet=0;
        changing.pick.cooldown=100;
        for(int k=0;k<5;k++){
            for(int j=0;j<240;j++) left[j]=.15f*std::sin((j+240*k)*6.2831853f*220/48000);
            changing.process(left,right,240);
            assert(changing.style==0 && changing.count==1 && changing.held);
        }
        std::fill_n(left,240,0.f);
        for(int k=0;k<15;k++) changing.process(left,right,240);
        assert(!changing.held);
        for(int k=0;k<12;k++){
            for(int j=0;j<240;j++) left[j]=.15f*std::sin((j+240*k)*6.2831853f*220/48000);
            changing.process(left,right,240);
        }
        assert(changing.style==2 && changing.count==2 && changing.held);
        assert(changing.layer==fixed::chooseLayer(220,2));
        for(int l=0;l<fixed::pitchLayers;l++){
            player.rewind();
            for(int k=0;k<2*bank.count+1;k++){
                int slot=k%bank.count;
                auto& clip=bank.zones[l][slot];
                auto p=bank.data.data()+clip.offset;
                assert(p[clip.start-1]==p[clip.end-1]);
                for(int i=0;i<4;i++) assert(p[clip.start+i]==p[clip.end+i]);
                player.beginHead();
                assert(player.headSlot==slot);
                player.start(440.f*std::exp2((fixed::rootKey(l)-69)/12.f));
                assert(player.layer==l);
                auto& v=player.voice[player.current];
                assert(player.playing[player.current].data==p);
                for(int block=0;block<240;block++){
                    std::fill_n(left,240,0.f);std::fill_n(right,240,0.f);
                    v.Process(left,right,0,240);
                    float energy=0;
                    for(float x:left){assert(std::isfinite(x) && std::abs(x)<1);energy+=x*x;}
                    if(block>80) assert(energy>.00001f);
                }
                player.release();
                for(int j=0;j<8;j++) v.Process(left,right,0,240);
                assert(!v.Active());
            }
        }
        return 0;
    }catch(const Error&){return 2;}
}
