// SPDX-License-Identifier: GPL-2.0-only
#include "slices.h"
#include "player.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace slices;
int main(int argc,char** argv){
    assert(argc==4);
    try{
        auto project=load(argv[1],std::stoi(argv[2]));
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
            auto preview=audition(restored,int(i),i%2?98:196);
            assert(preview.size()==50400);
            for(auto f:preview) assert(std::isfinite(f));
        }
        std::atomic<int> done{0};
        auto bank=render(restored,&done);
        assert(done==4*bank.count);
        fixed::Player player;
        player.bind(bank.data.data(),bank.zones,bank.count);
        float left[240],right[240];
        for(int l=0;l<4;l++){
            player.rewind();
            for(int k=0;k<2*bank.count+1;k++){
                int slot=k%bank.count;
                auto& clip=bank.zones[l][slot];
                auto p=bank.data.data()+clip.offset;
                assert(p[clip.start-1]==p[clip.end-1]);
                for(int i=0;i<4;i++) assert(p[clip.start+i]==p[clip.end+i]);
                player.beginHead();
                assert(player.headSlot==slot);
                player.start(float(98<<l));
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
