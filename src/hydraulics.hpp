// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mechanism.hpp"
#include <cstring>
#include <span>

namespace rb::hydraulics {
constexpr unsigned sampleRate=24000;
constexpr unsigned loopStart=19200; // 0.8 s, after the valve click and spin-up
using Clip=std::span<const int16_t>;
struct Clips {
    Clip pump{},valve{};
    bool valid()const{return pump.size()>loopStart+2&&valve.size()>2;}
};

// Both embedded sounds are canonical 44-byte PCM WAVs. Reject a changed
// format instead of interpreting its metadata as loudspeaker samples.
inline Clip pcm(const void* data,size_t size){
    if(!data||size<48||size>1000000||size%2)return {};
    const auto* p=static_cast<const unsigned char*>(data);
    auto word=[p](int i){uint32_t x;std::memcpy(&x,p+i,4);return x;};
    if(std::memcmp(p,"RIFF",4)||word(4)!=size-8||std::memcmp(p+8,"WAVEfmt ",8)||
       word(16)!=16||word(20)!=0x00010001||word(24)!=sampleRate||word(28)!=2*sampleRate||
       word(32)!=0x00100002||std::memcmp(p+36,"data",4)||word(40)!=size-44)return {};
    return {reinterpret_cast<const int16_t*>(p+44),(size-44)/2};
}

struct Mix {
    float left{},right{},pitch{};
};
inline Mix perspective(BedMotion motion,V toPump,float yaw,float volume){
    if(!toPump.ok()||!std::isfinite(yaw)||!std::isfinite(volume)||!std::isfinite(motion.speed))return {};
    const float d=toPump.length();
    const float pan=std::clamp(toPump.dot({std::cos(yaw),std::sin(yaw),0})/std::max(2.f,d),-.85f,.85f);
    const bool lift=motion.speed<0;
    const float speed=std::min(std::abs(motion.speed),1.f);
    // Retraction works against the load. Lowering has a softer return-flow sound.
    const float pitch=(lift?1.00f:.89f)+.10f*speed-(lift&&motion.loaded?.06f:0.f);
    const float gain=std::clamp(volume,0.f,1.f)*(.66f+.34f*speed)*
        (lift?(motion.loaded?1.f:.89f):.77f)*std::min(1.f,9.f/std::max(d,1.f));
    return {gain*std::sqrt(1-pan),gain*std::sqrt(1+pan),pitch};
}

// One pump per locally operated truck. No callbacks and no infinite buffer.
// All time below is measured in audio samples, independent of script tick rate.
struct Mixer {
    uint32_t owner{};
    Mix current{},target{};
    float cursor{};
    unsigned release{};
    float tailLeft{},tailRight{};
    unsigned blend{};
    bool powered{};
    void drive(uint32_t serial,Mix next){
        if(!serial||!(next.pitch>0.f)){
            if(powered){powered=false;release=0;}
            return;
        }
        if(owner!=serial)*this={};
        if(!powered){
            // A quick reversal can cut into the pressure-release tail. Ramp
            // from its last sample instead of introducing a step at the join.
            if(owner)blend=sampleRate/200;
            owner=serial;cursor=0;release=0;current=next;powered=true;
        }
        target=next;
    }
    int render(Clips clips,std::span<int16_t> stereo){
        if(!owner||!clips.valid())return 0;
        constexpr unsigned fade=sampleRate/24;
        int frames=0;
        for(size_t i=0;i+1<stereo.size();i+=2){
            float sample=0;
            if(powered||release<fade){
                current.left+=(target.left-current.left)*.002f;
                current.right+=(target.right-current.right)*.002f;
                current.pitch+=(target.pitch-current.pitch)*.002f;
                const auto j=static_cast<unsigned>(cursor);
                const auto k=j+1==clips.pump.size()?loopStart:j+1;
                sample=std::lerp(float(clips.pump[j]),float(clips.pump[k]),cursor-j);
                cursor+=current.pitch;
                if(cursor>=clips.pump.size())cursor-=float(clips.pump.size()-loopStart);
            }
            if(!powered){
                sample*=1.f-std::min(1.f,float(release)/fade);
                sample+=clips.valve[release++];
            }
            auto scaled=[sample](float gain){
                return static_cast<int16_t>(std::clamp(sample*gain,-32767.f,32767.f));
            };
            float left=scaled(current.left),right=scaled(current.right);
            if(blend){
                const float f=blend/float(sampleRate/200);
                left=std::lerp(left,tailLeft,f);right=std::lerp(right,tailRight,f);
                --blend;
            }else{
                tailLeft=left;tailRight=right;
            }
            stereo[i]=static_cast<int16_t>(left);stereo[i+1]=static_cast<int16_t>(right);++frames;
            if(!powered&&release==clips.valve.size()){*this={};break;}
        }
        return frames;
    }
};
} // namespace rb::hydraulics
