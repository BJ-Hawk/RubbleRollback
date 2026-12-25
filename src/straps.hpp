#pragma once
#include "carrier.hpp"

namespace rb {
// Only the four native carrier straps in slot 0. No new links, no
// recreating ropes and no changes to the attached car's wheel points.
struct StrapPins {
    using Points=std::array<V,4>;
    using Ends=std::array<Ptr,4>;
    using Keys=std::array<uint32_t,4>;
    // Rest sockets relative to the fitted body's root. Only the short
    // carrier locates these as children of its frame. Order LF, RF, LR, RR.
    static constexpr Points longPins{{{-1.245331f,3.970872f,.354055f},{1.245331f,3.970870f,.354055f},
                                     {-1.245331f,-1.819585f,.354055f},{1.245316f,-1.819585f,.354055f}}};
    static constexpr Points shortPins{{shortBed.origin+V{-.996708f,2.845779f,.535802f},
                                       shortBed.origin+V{.996716f,2.845776f,.535802f},
                                       shortBed.origin+V{-.996708f,-1.283756f,.535802f},
                                       shortBed.origin+V{.996708f,-1.283756f,.535802f}}};
    static constexpr Points mediumPins{{{-.996712f,2.802741f,.299678f},{.996712f,2.802739f,.299678f},
                                       {-.996712f,-2.809590f,.299678f},{.996704f,-2.809590f,.299678f}}};
    static constexpr const Points& socketsFor(Body b){
        return b==Body::ShortCarrier?shortPins:b==Body::MediumCarrier?mediumPins:longPins;
    }
    V basePoint{};
    Body profile{Body::None};
    Keys ids{};
    Points home{},last{};
    uint32_t truckBody{},carBody{};
    bool active()const{return truckBody!=0;}
    static Basis surface(Ptr matrices){
        const auto p=matrices+10*64;
        return {get<V>(p+48),get<V>(p),get<V>(p+16),get<V>(p+32)};
    }
    static bool owned(Ptr ep,uint32_t truck,uint32_t car){
        return heap(ep)&&ptr(ep+0x30)==(0xfffffffe00000000ull|truck)&&
               ptr(ep+0x150)==(0xfffffffe00000000ull|car);
    }
    // Generation, object type, both body handles and all four original
    // positions must agree before the first write. Keep no endpoint
    // pointers across frames. The engine may free them on Unhook.
    bool follow(const Keys& keys,const Ends& ends,uint32_t truck,uint32_t car,
                const Basis& pin,bool stowed,Body b,V anchor){
        if(!carrier(b)||!truck||!car||truck==car||!pin.ok()||!anchor.ok()||
           pin.up.z<.87f||pin.fwd.y<.87f)return false;
        const auto& g=geometry(b);
        const Points& sockets=socketsFor(b);
        const bool same=profile==b&&ids==keys&&truckBody==truck&&carBody==car;
        // Hold the original anchor while these four ropes exist. A bump
        // to the body must not accumulate an offset at every tick.
        const V reference=same?basePoint:anchor;
        const V marker=reference+g.origin+g.marker;
        if(!closeTo(marker,pin.origin,g.maxSlide+1.6f))return false;
        Points here{},next{},original=home;
        for(int i=0;i<4;i++){
            if(!owned(ends[i],truck,car))return false;
            for(int j=0;j<i;j++)if(ends[j]==ends[i]||keys[j]==keys[i])return false;
            here[i]=get<V>(ends[i]);
            if(!same){
                if(!closeTo(here[i],reference+sockets[i],.015f))return false;
                original[i]=here[i];
            }else if(!closeTo(here[i],last[i],.002f)&&!closeTo(here[i],home[i],.002f))return false;
            next[i]=stowed?original[i]:pin.point(original[i]-marker);
            if(!next[i].ok()||!closeTo(next[i],original[i],6.1f))return false;
        }
        for(int i=0;i<4;i++){
            if(!std::memcmp(&here[i],&next[i],sizeof(V)))continue;
            // Keep the fourth lane and the entire wheel record untouched.
            static_assert(sizeof(V)==12);
            std::memcpy(reinterpret_cast<void*>(ends[i]),&next[i],sizeof(V));
        }
        basePoint=reference;profile=b;ids=keys;last=next;home=original;truckBody=truck;carBody=car;
        return true;
    }
    static bool ropeIndex(Ptr pool,uint32_t key,Ptr& entity){
        if(!heap(pool)||u32(pool+8)!=0x110||!heap(ptr(pool))||!heap(ptr(pool+40)))return false;
        const uint32_t index=key&0x1ffff;
        if(!key||index>=u32(pool+12)||index>=0x1ffff)return false;
        const auto entry=u32(ptr(pool+40)+4ull*index);
        if((~entry&u32(pool+48))||(entry&0x7fe0000)!=(key&0xfffe0000))return false;
        entity=ptr(pool)+0x110ull*index;
        return true;
    }
    static constexpr Ptr transportRva=0x04e4f2e0,ropeRva=0x053c0100;
    using Component=Ptr(*)(uint32_t);
    static bool compatible(Ptr base){
        constexpr uint8_t transport[]{0x89,0xc8,0x25,0,0,0x3e,0,0x3d,0,0,4,0,0x75,0x23,0x81,0xe1};
        constexpr uint8_t rope[]{0x89,0xc8,0x25,0,0,0x3e,0,0x3d,0,0,8,0,0x75,0x3a,0x81,0xe1};
        return !std::memcmp(reinterpret_cast<void*>(base+transportRva),transport,sizeof(transport))&&
               !std::memcmp(reinterpret_cast<void*>(base+ropeRva),rope,sizeof(rope));
    }
    bool sync(Ptr base,Ptr t,Ptr c,const Basis& pin,bool stowed,Body b,V anchor){
        if(!heap(t)||!heap(c)||c==t||!heap(ptr(t+56))||!heap(ptr(c+56)))return false;
        auto truck=u32(ptr(t+56)+16),car=u32(ptr(c+56)+16);
        const auto component=reinterpret_cast<Component>(base+transportRva)(u32(t+0x9c));
        if(!heap(component)||(ptr(component+8)&~Ptr(15))!=t||!(get<uint8_t>(component+0x121)&0x10))return false;
        const auto data=ptr(component+0xb0);
        if(!heap(data)||u32(data+0xd00)!=1||ptr(data+0x88)!=c||u32(data+0x3b0)!=0xa4f43033||
           u32(data+0xd28)!=4||u32(data+0xd2c)!=4)return false;
        const Ptr pool=ptr(base+0xabbe2e8);
        const Keys keys=get<Keys>(data+0xd18);
        Ends ends{};
        for(int i=0;i<4;i++){
            Ptr entity{};
            if(!ropeIndex(pool,keys[i],entity))return false;
            auto id=u32(entity+0x9c);
            if((id&0x3e0000)!=0x80000||(id&0x1ffff)!=(keys[i]&0x1ffff))return false;
            auto record=reinterpret_cast<Component>(base+ropeRva)(id);
            if(!heap(record)||(ptr(record+8)&~Ptr(15))!=entity)return false;
            const Ptr body=ptr(record+24);
            if(!heap(body)||ptr(body)!=base+0x638d570||u32(body+0x40)!=2||u32(body+0x44)!=2)return false;
            ends[i]=ptr(body+0x48);
        }
        if(ptr(data+0x88)!=c||get<Keys>(data+0xd18)!=keys)return false;
        return follow(keys,ends,truck,car,pin,stowed,b,anchor);
    }
};
} // namespace rb
