// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "../desktop/studio.hpp"
#include "../sampler/slices.h"
#include <array>
#include <ctime>
#include <future>

void engine_bank(Engine*,const slices::Bank&);

namespace mac {
struct Session {
    std::unique_ptr<Studio> audio;
    std::unique_ptr<Take> take;
    slices::Bank bank;
    std::atomic<int> progress{0};
    std::future<slices::Bank> building;
    int channel=0,stride=1,note=0;
    float pitch=0;
    std::array<std::array<float,240>,3> history{};
    size_t offset=0;
    unsigned droppedAtStart=0;
    bool recording()const{return take&&take->active;}
    int slots()const{return bank.count?bank.count:16;}
    void prepare(int channels,int input) {
        audio=std::make_unique<Studio>();
        if(bank.count)engine_bank(audio->engine.get(),bank);
        stride=channels;
        channel=input;
        note=0; pitch=0; history={};
    }
    // Only called from PortAudio, between StartStream and StopStream.
    void process(const float* in,float* out,int frames) {
        audio->process(in?in+channel:nullptr,stride,out,frames);
    }
    // The main thread owns the meter history, WAV writers and CSV report.
    bool poll(){
        if(!audio)return true;
        Block block;
        while(audio->pop(block)){
            Stats stats(block);
            note=block.note; pitch=block.hz;
            for(int c=0;c<3;c++)history[c][offset]=stats.peak[c];
            offset=(offset+1)%history[0].size();
            if(recording()&&!take->append(block,stats)){finish();return false;}
            if(recording()&&take->frames>=3600u*SR)return finish();
        }
        return true;
    }
    bool start(const fs::path& base){
        if(!audio||recording())return false;
        poll();
        auto next=std::make_unique<Take>();
        next->slotCount=slots();
        auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        if(!next->open(base/("Take-"+std::to_string(ms)),note))return false;
        droppedAtStart=audio->dropped.load();
        take=std::move(next);
        return true;
    }
    bool finish(){
        return !recording()||take->close(audio->dropped.load()-droppedAtStart);
    }
    void load(fs::path path,int gap){
        progress=0;
        building=std::async(std::launch::async,[this,path,gap](){
            return slices::render(slices::load(path,gap),&progress);
        });
    }
    bool ready()const{
        return building.valid()&&building.wait_for(std::chrono::seconds(0))==std::future_status::ready;
    }
    ~Session(){if(building.valid())building.wait();}
};
}
