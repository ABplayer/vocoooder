// SPDX-License-Identifier: GPL-2.0-only
#include "player.h"
#include "daisy_seed.h"

static daisy::DaisySeed board;
static fixed::Player player;
static float DSY_SDRAM_BSS samples[1600000];
static daisy::CpuLoadMeter load;
static int ledLeft=0;

static void Audio(daisy::AudioHandle::InputBuffer in,daisy::AudioHandle::OutputBuffer out,size_t n){
    load.OnBlockStart();
    int last=player.count;
    player.process(in[0],out[0],int(n));
    for(size_t i=0;i<n;++i) out[1][i]=out[0][i]*=.25118864f;
    if(last!=player.count) ledLeft=1920;
    board.SetLed(ledLeft>0);
    if(ledLeft>0) ledLeft-=int(n);
    load.OnBlockEnd();
}
int main(){
    board.Init(true);
    board.SetAudioSampleRate(daisy::SaiHandle::Config::SampleRate::SAI_48KHZ);
    board.SetAudioBlockSize(120);
    board.SetLed(true);
    player.init(samples);
    load.Init(board.AudioSampleRate(),board.AudioBlockSize());
    board.SetLed(false);
    board.StartAudio(Audio);
    while(true) __WFI();
}
