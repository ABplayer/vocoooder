// SPDX-License-Identifier: GPL-2.0-only
#include "../dsp/engine.h"
#include "player.h"

struct Engine {
    fixed::Player player;
    std::vector<float> samples;
    Engine(float gate):samples(fixed::frames){
        player.init(samples.data());
        player.reference=gate;
    }
};
Engine* engine_new(float g){return new Engine(g);}
void engine_free(Engine* e){delete e;}
void engine_gate(Engine* e,float g){e->player.reference=g;}
void engine_auto_gate(Engine* e,int a){e->player.automatic=a!=0;}
float engine_threshold(const Engine* e){return e->player.gate;}
int engine_frozen(const Engine*){return 0;}
int engine_sustaining(const Engine*){return 0;}
void engine_timing(const Engine* e,int* picks,int* heads,int* headMs,int* vowelMs,int* carried){
    const auto& p=e->player;
    *picks=p.pickCount; *heads=p.headStarts; *headMs=p.headDelay;
    *vowelMs=p.vowelDelay; *carried=p.carried;
}
void engine_rewind(Engine* e){e->player.rewind();}
int engine_process(Engine* e,const float* x,float* y,int n,float* hz){
    e->player.process(x,y,n);
    *hz=e->player.hz;
    return e->player.count;
}

#include "slices.h"
// The caller only binds a bank to a new engine, before starting the device.
void engine_bank(Engine* e,const slices::Bank& bank){
    e->samples=bank.data;
    e->player.bind(e->samples.data(),bank.zones,bank.count,bank.attacks);
}
void engine_style(Engine* e,int style){e->player.requestedStyle=style;}
void engine_articulation(const Engine* e,int* style,int* root,int* end){
    const auto& p=e->player;
    *style=p.style;
    *root=p.held?fixed::rootKey(p.layer):-1;
    *end=p.held?p.detailEnd/48:0;
}
