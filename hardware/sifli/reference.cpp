// SPDX-License-Identifier: GPL-2.0-only
// Float desktop player in its own executable (different zone sample type).
#include "player.h"
#include "stimulus.h"
#include <cassert>

int main(int argc,char**) {
    fixed::Player p;
    std::vector<float> b(fixed::frames);
    p.init(b.data());
    int16_t x[480]; float in[480],wet[480];
    for(int i=0; source_block(x,i,argc>1);i++) {
        for(int j=0;j<480;j++) in[j]=x[j]/32768.f;
        for(int j=0;j<480;j+=120) p.process(in+j,wet+j,120);
        for(int j=0;j<480;j++) x[j]=int16_t(wet[j]*.25118864f*32768.f);
        uint32_t events[]={uint32_t(p.pickCount),uint32_t(p.count)};
        assert(std::fwrite(x,sizeof x,1,stdout)==1);
        assert(std::fwrite(events,sizeof events,1,stdout)==1);
    }
    assert(!std::ferror(stdin));
}
