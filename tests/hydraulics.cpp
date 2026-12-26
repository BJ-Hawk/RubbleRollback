// SPDX-License-Identifier: GPL-3.0-only
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../src/audio_win.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <vector>

using namespace rb;
using namespace rb::hydraulics;
using Block=std::array<int16_t,Output::frames*2>;

static double rms(const std::vector<int16_t>& data){
    double p=0;
    for(int x:data)p+=double(x)*x;
    return std::sqrt(p/data.size())/32768;
}
static void checkMixer(Clips clips){
    assert(clips.valid()&&clips.pump.size()>sampleRate*3);
    assert(clips.valve.size()>sampleRate/5&&clips.valve.size()<sampleRate);
    assert(std::abs(clips.pump.back()-clips.pump[loopStart])<1400);
    assert(!pcm(nullptr,0).size());
    assert(!pcm(clips.pump.data(),clips.pump.size_bytes()).size());
    BedMotion move{11,{},1,false};
    const auto right=perspective(move,{5,0,0},0,.6f);
    const auto left=perspective(move,{-5,0,0},0,.6f);
    assert(right.right>right.left&&right.left==left.right&&right.right==left.left);
    assert(perspective(move,{5,0,0},3.14159265f,.6f).left>right.left);
    assert(perspective(move,{50,0,0},0,.6f).right<right.right/4);
    assert(!perspective(move,{},0,0).left&&!perspective(move,{},0,0).right);
    move.speed=.35f;assert(perspective(move,{5,0,0},0,.6f).pitch<right.pitch);
    move.speed=-1;
    auto lift=perspective(move,{},0,.6f);assert(lift.pitch>right.pitch);
    move.loaded=true;
    auto heavy=perspective(move,{},0,.6f);assert(heavy.pitch<lift.pitch&&heavy.left>lift.left);
    Mixer m{};
    Block b{};
    assert(m.render(clips,b)==0);
    for(int i=0;i<1000;++i){
        m.drive(move.serial,heavy);
        assert(m.render(clips,b)==int(Output::frames)&&m.cursor<clips.pump.size());
        for(size_t j=0;j<b.size();j+=2)assert(b[j]==b[j+1]&&std::abs(int(b[j]))<32767);
        if(i>10)assert(m.cursor>=loopStart||i<45);
    }
    const float prior=m.cursor;
    m.drive(move.serial,left);
    assert(prior==m.cursor); // Reversing without a stop doesn't retrigger the click.
    int tail=0;
    for(int i=0;i<60;++i){m.drive(0,{});tail+=m.render(clips,b);}
    assert(tail==int(clips.valve.size())&&!m.owner);
    m.drive(11,right);m.render(clips,b);
    m.drive(0,{});m.render(clips,b);
    auto last=b.back();
    m.drive(11,left);assert(!m.cursor&&m.powered&&!m.release);
    m.render(clips,b);assert(b[1]==last);m.drive(12,right);
    assert(!m.cursor&&m.owner==12&&m.current.right==right.right);
}

static std::vector<int16_t> cycle(Clips clips){
    Mixer m{};
    std::vector<int16_t> out;
    auto run=[&](float speed,bool loaded,int ticks){
        BedMotion movement{speed!=0?11u:0u,{},speed,loaded};
        for(int i=0;i<ticks;++i){
            m.drive(movement.serial,perspective(movement,{1,7,0},0,.60f));
            Block b{};m.render(clips,b);
            out.insert(out.end(),b.begin(),b.end());
        }
    };
    run(0,false,10);
    run(1,false,275);run(0,false,55);
    run(-1,true,275);run(0,true,50);
    assert(out.size()==2*Output::frames*665);
    assert(rms(out)>.012&&rms(out)<.1);
    for(size_t i=out.size()-sampleRate/2;i<out.size();++i)assert(out[i]==0);
    return out;
}

static void preview(const std::vector<int16_t>& data,const char* file){
    std::ofstream out(file,std::ios::binary);
    auto put=[&](uint32_t x){out.write(reinterpret_cast<const char*>(&x),4);};
    const uint32_t bytes=uint32_t(2*data.size());
    out.write("RIFF",4);put(bytes+36);out.write("WAVEfmt ",8);put(16);
    put(0x00020001);put(sampleRate);put(4*sampleRate);put(0x00100004);
    out.write("data",4);put(bytes);out.write(reinterpret_cast<const char*>(data.data()),bytes);
    assert(out.good());
}

int main(int argc,char** argv){
    const auto clips=sounds(GetModuleHandleW(nullptr));
    checkMixer(clips);
    const auto data=cycle(clips);
    if(argc==3&&!std::strcmp(argv[1],"--preview"))preview(data,argv[2]);
    // Opt-in check on a machine with an audio device. Render zero gain
    // without changing Windows or game volume. CI needs no speakers.
    if(argc==2&&!std::strcmp(argv[1],"--silent-device")){
        Output device{};
        for(int cycleIndex=0;cycleIndex<2;++cycleIndex){
            for(int i=0;i<24;++i){
                if(!device.update(11,{0,0,1})){device.close();puts("No playback device");return 2;}
                Sleep(12);
            }
            Sleep(160);
            assert(device.update(0,{})&&!device.owner);
            assert(device.update(12,{0,0,1})&&device.owner==12);
            device.quiet();assert(!device.owner&&!device.voice);
            device.close();assert(!device.engine&&!device.library&&!device.cookie);
        }
        puts("Silent XAudio2 device, pause drain and reopen passed");
    }
    std::printf("Hydraulics passed. Loop, load, direction, camera, handover, valve tail and silence. Cycle RMS %.2f dBFS\n",
                20*std::log10(rms(data)));
}
