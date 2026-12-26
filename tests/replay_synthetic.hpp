#pragma once
#include "../src/carrier.hpp"
#include "locations.hpp"

#include <cassert>
#include <cstdio>

namespace replay{
using namespace rb;
template<typename T> void put(Ptr p,T const& value){
    std::memcpy(reinterpret_cast<void*>(p),&value,sizeof(value));
}
struct Fixture {
    alignas(16) unsigned char memory[0x34000]{};
    Ptr m=reinterpret_cast<Ptr>(memory);
    Ptr veh=m+0x1000,model=m+0x1400,frag=m+0x2000,owner=m+0x3000,sub=m+0x4000,body=m+0x5000,
        asset=m+0x6000,col=m+0x7000,groups=m+0x8000,sk=m+0x9000,first=m+0xa000,next=m+0xb000,
        defs=m+0xc000, pose=m+0xe000, map=m+0x2c000,rec=m+0x2d000,inputs=m+0x2e000;
    int buffer{};
    bool hidden{},noCollision{};
    // Minimal mock vehicle with three rotating pose buffers. Contains
    // neither game assets nor recorded process data.
    Fixture(){
        put(sk+0x1d4,416u);put(sk+0x1d8,416u);put(sk+20,2u);
        put(asset+32,asset+0x100);put(asset+0x108,longPart);put(asset+0x6c,longPart);put(asset+0x34,uint16_t(5));put(asset+0x36,uint16_t(11));
        put(sub+0x150,5u);put(sub+0x160,11u);
        const int joints[]{0,5,6,35,12},start[]{0,1,5,9,10,11};
        for(int i=0;i<5;++i){
            put(groups+24*i+10,uint16_t(start[i]));put(groups+24*i+12,uint16_t(start[i+1]));
            put(groups+24*i+14,uint16_t(328+joints[i]));
        }
        put(owner+0x1c0,416u);put(owner+0x1c4,416u);
        put(owner+0x1d0,153u);put(owner+0x1d4,153u);
        put(owner+0x1e0,200u);put(owner+0x1e4,153u);
        put(col+16,uint8_t(6));put(col+0x98,uint16_t(11));put(col+0x9a,uint16_t(11));
        put(col+0x110+48,mount);put(col+0x110+64+48,pivot);put(col+0x690+0x58,21u);
        for(int i=0;i<3;i++){
            Ptr buf=pose+i*0xa000;
            for(int j=0;j<416;j++)put(buf+96*416+48+2*j,uint16_t(j));
            put(buf+(417+333)*48,Q{});put(buf+(417+333)*48+16,pivot);
            put(buf+334*48,Q{});
        }
        auto define=[&](int j,int parent,uint32_t name,Q rot,V tr){
            PartPose at{};at.rotation=rot;at.translation=tr;at.key=name;
            put(defs+80*j,at);put(defs+80*j+70,uint16_t(parent));
        };
        define(0,-1,longPart,{},{});define(5,0,0x2FBE4A6F,{},pivot-mount);define(6,5,0x21B09112,{},{});
        define(12,6,0xA4F43033,{},{0,1.711777f,top});
        define(25,5,0xb71c25e9,{},{0,3.356132f,.409053f});
        define(26,25,0x33ae4d16,{.45629543f,.54003841f,.45546958f,.54101801f},{});
        define(46,0,0xca22ced6,{-.70710665f,0,0,.70710689f},{.002213f,3.924946f,-.112606f});
        define(47,46,0x0a664bad,{-.05979913f,.70520711f,-.05990762f,.70393050f},{});
        for(int j:{0,5,6,25,26,46,47}){
            const int g=(j==6)?110:(j==0||j>=46)?108:109;
            put(map+6ull*(328+j),uint16_t(g));
            if(j>6)continue;
            put(rec+10*g,uint16_t(g+3));put(rec+10*g+2,uint16_t(65535));put(rec+10*g+6,uint16_t(328+j));
            auto at=get<PartPose>(defs+80*j);
            at.key=(uint32_t(328+j)<<16)|0x100u;
            put(inputs+64*(g+3),at);
            put(inputs+64*(g+3)+49,uint8_t(1));put(inputs+64*(g+3)+53,uint8_t(1));
        }
        put(frag+0x170,owner);put(owner+0x100,frag);put(frag+0x1a0,sk);put(frag+0x178,sk);put(owner+0x490,sub);
        put(sub+0x4a0,owner);put(sub+0x480,Ptr{});put(sub+0x100,body);put(body+0x170,sub);
        put(body+0x1a8,asset);put(sub+0x158,groups);put(sub+32,col);put(sub+0x108,col);
        put(sk,pose);put(sk+24,first);put(sk+32,next);put(first+0x6c,uint16_t(328));put(next+0x6c,uint16_t(49));
        put(next+0x28,defs);put(col+0x70,col+0xb0);put(col+0x78,col+0x110);put(col+0x80,col+0x3d0);
        put(col+0xa0,col+0x690);put(col+0x690+80,col+0x700);
        put(owner+0x1c8,map);put(owner+0x1d8,rec);put(owner+0x1e8,inputs);
        // The deck may be displaced, including after a minor collision.
        Layout l{};
        auto issue=l.find(frag);if(issue)puts(issue);assert(!issue);
        Saved s{};assert(!s.capture(l));
        frame();
        l={};assert(!l.find(frag));auto reason=s.capture(l);if(reason)std::fprintf(stderr,"%s\n",reason);
        assert(!reason);
    }
    Body bodyType{Body::LongCarrier};
    int actuatorBone{334};
    V attachment=mount;
    void equip(Body b){
        equip(b,b==Body::LongCarrier?328:b==Body::ShortCarrier?281:255,exampleMount(b));
    }
    void equip(Body b,int base,V atMount){
        assert(carrier(b)&&base>0&&base<345);
        bodyType=b;attachment=atMount;
        const bool shortBedFitted=b==Body::ShortCarrier,big=b==Body::LongCarrier;
        const int n=big?49:50;
        constexpr int shapes=11,groupCount=5;
        const int deckBones[]{0,shortBedFitted?1:5,6,big?35:36,12},deckStart[]{0,1,5,9,10,11};
        const uint32_t root=big?0x72386227u:shortBedFitted?0x728416f3u:0x15b7164eu;
        put(asset+0x34,uint16_t(groupCount));put(asset+0x36,uint16_t(shapes));
        put(asset+0x6c,0x40bcaa30u);
        put(asset+32,asset+0x100);put(asset+0x108,root);
        put(sub+0x150,unsigned(groupCount));put(sub+0x160,unsigned(shapes));
        for(int i=0;i<groupCount;i++){
            put(groups+24*i+10,uint16_t(deckStart[i]));put(groups+24*i+12,uint16_t(deckStart[i+1]));
            put(groups+24*i+14,uint16_t(base+deckBones[i]));
        }
        put(first+0x6c,uint16_t(base));put(next+0x6c,uint16_t(n));
        put(col+0x98,uint16_t(shapes));put(col+0x9a,uint16_t(shapes));
        const auto matrix=col+0x110,tree=matrix+shapes*128;
        put(col+0x78,matrix);put(col+0x80,matrix+64*shapes);
        put(col+0xa0,tree);put(tree+0x58,unsigned(2*shapes-1));put(tree+0x50,tree+0x70);
        auto def=[&](int j,uint32_t name,Q q={},V v={}){
            PartPose x{};x.key=name;x.rotation=q;x.translation=v;put(defs+80*j,x);
        };
        std::memset(reinterpret_cast<void*>(defs),0,50*80);
        put(matrix+48,atMount);
        def(0,root);
        def(deckBones[1],big?0x2FBE4A6F:0x853ffa95,{},geometry(b).origin);
        def(6,big?0x21b09112:0x3122409c);def(12,0xa4f43033,{},geometry(b).marker);
        put(matrix+64+48,atMount+geometry(b).origin);
        actuatorBone=base+6;
        put(map+6ull*actuatorBone,uint16_t(110));put(rec+1100+6,uint16_t(actuatorBone));
        auto at=get<PartPose>(defs+80*(actuatorBone-base));
        at.key=(uint32_t(actuatorBone)<<16)|0x100u;
        put(inputs+64*113,at);
        for(int i=0;i<3;i++)put(pose+0xa000*i+48*(417+base+deckBones[1]),Joint{Q{},atMount+geometry(b).origin});
        frame();
    }
    Ptr input(int bone){
        const auto group=us(map+6ull*bone);assert(group<153);
        const auto slot=us(rec+10ull*group);assert(slot<153);
        return inputs+64ull*slot;
    }
    // Simulate vehicle channels, including the source mask and the frame swap.
    // No calls to the game. Never use these fixture addresses in production.
    Batch last{};
    void move(Ptr f,const Batch& a){
        assert(f==frag);
        last=a;
        for(auto& c:a){
            assert(c.source()==1||c.source()==2);
            static_assert(std::tuple_size_v<Batch> == 1);
            assert(c.bone()==actuatorBone);
            Ptr row=rec+10ull*us(map+6ull*actuatorBone);
            if(us(row)==65535){put(row,uint16_t(113));std::memset(reinterpret_cast<void*>(inputs+64*113),0,64);}
            Ptr p=input(c.bone());
            put(p,c);
            auto role=p+48+c.source();
            if(!get<uint8_t>(role)){put(role,uint8_t(1));put(p+53,uint8_t(get<uint8_t>(p+53)+1));}
        }
    }
    void clear(Ptr o,uint32_t key){
        int bone=key>>16;Ptr p=input(bone);
        assert(bone==actuatorBone&&o==owner&&get<uint8_t>(p+50)==1&&key==controlKey(bone));
        put(p+50,uint8_t(0));put(p+53,uint8_t(get<uint8_t>(p+53)-1));
    }
    Pose frame(){
        buffer=(buffer+1)%3;Ptr now=pose+0xa000*buffer;put(sk,now);
        auto slide=us(rec+10ull*us(map+6ull*actuatorBone))==65535?PartPose{}:get<PartPose>(input(actuatorBone));
        assert(carrier(bodyType));
        const auto& g=geometry(bodyType);
        Pose requested{0,0,bodyType,attachment};
        if(slide.source()==2){
            requested.tilt=2*std::asin(slide.rotation.x);
            requested.travel=(Q::pitch(-requested.tilt)*(g.roller-slide.translation)).y-g.roller.y;
            assert(closeTo(requested.shift(),slide.translation,.001f));
        }
        put(now+48*actuatorBone,slide);
        Pose seen=hidden?Pose{0,0,bodyType,attachment}:requested;
        Pose contact=noCollision?Pose{0,0,bodyType,attachment}:requested;
        const Ptr center=col+0x110+640;
        put(center+48,contact.point(g.marker));
        put(center+16,contact.turn({0,1,0}));
        put(now+48*(417+actuatorBone)+16,seen.slider());put(now+48*(417+actuatorBone+6)+16,seen.point(g.marker));
        return seen;
    }
};
} // namespace replay
