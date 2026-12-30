// SPDX-License-Identifier: GPL-2.0-only
#include "session.hpp"
#include <cassert>
#include <iostream>

// Uses the same callback boundary as a two-channel interface. No physical device needed.
int main(int argc,char** argv){
    if(argc!=4)return 2;
    auto file=std::ifstream(argv[1],std::ios::binary);
    std::vector<float> x(8*SR),in(2*x.size()),out(in.size());
    file.read(reinterpret_cast<char*>(x.data()),x.size()*sizeof(float));
    if(!file)return 3;
    for(size_t i=0;i<x.size();i++)in[i*2+1]=x[i];
    mac::Session s;
    for(int custom=0;custom<2;custom++){
        if(custom){s.load(argv[2],70);s.bank=s.building.get();assert(s.bank.count==16);}
        s.prepare(2,1);
        assert(s.start(argv[3]));
        s.audio->mode=2;
        for(size_t i=0;i<x.size();i+=128){
            s.process(in.data()+i*2,out.data()+i*2,128);
            assert(s.poll());
        }
        assert(s.finish());
        assert(s.take->frames==x.size()&&s.take->triggers==16);
        assert(s.take->peaks[1]>0&&s.audio->dropped==0);
        for(size_t i=0;i<x.size();i++)assert(out[2*i]==out[2*i+1]);
        assert(fs::exists(s.take->folder/"report.html"));
        std::cout<<s.take->frames<<" frames, "<<s.take->triggers<<" triggers\n";
        s.audio.reset();
    }
}
