#include "../src/straps.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
#include "locations.hpp"
using namespace replay;
template<class T> void writeAt(Ptr p,T v){std::memcpy(reinterpret_cast<void*>(p),&v,sizeof(v));}
int main(){
    constexpr StrapPins::Points expected{{{ -1.2453f,-.1195f,.56414f},{1.2453f,-.1195f,.56414f},
                                     {-1.2453f,-5.91f,.56414f},{1.2453f,-5.91f,.56414f}}};
    std::array<std::array<unsigned char,0x240>,4> records{};
    constexpr uint32_t truck=0x8c3658,car=0x233125;
    StrapPins::Ends ends{};
    StrapPins::Keys keys{0xf42d41,0x1320450,0x1e40452,0x2640bc3};
    for(int i=0;i<4;i++){
        auto ep=reinterpret_cast<Ptr>(records[i].data());
        ends[i]=ep;
        writeAt(ep,expected[i]);writeAt(ep+12,0xd418625eu);
        writeAt(ep+0x30,0xfffffffe00000000ull|truck);
        writeAt(ep+0x120,V{.72f,1.34f,-.08f});
        writeAt(ep+0x150,0xfffffffe00000000ull|car);
    }
    const auto initial=records;
    StrapPins pins{};
    for(int i=0;i<=660;i++){
        auto pose=sample(standardReach(Body::LongCarrier,mount),float(i<=330?i:660-i)/330);
        Basis pin=jointFrame({},Joint{Q::pitch(pose.tilt),pose.point(bedMarker)});
        assert(pins.follow(keys,ends,truck,car,pin,i==660,Body::LongCarrier,mount));
        for(int j=0;j<4;j++){
            assert(closeTo(get<V>(ends[j]),pose.point(expected[j]-pivot),.0001f));
            assert(!std::memcmp(records[j].data()+12,initial[j].data()+12,0x240-12));
        }
    }
    assert(records==initial);
    auto pose=standardReach(Body::LongCarrier,mount);
    Basis pin=jointFrame({},Joint{Q::pitch(pose.tilt),pose.point(bedMarker)});
    assert(!pins.follow(keys,ends,truck,car+1,pin,false,Body::LongCarrier,mount)&&records==initial);
    writeAt(ends[3]+0x30,0ull);
    assert(!pins.follow(keys,ends,truck,car,pin,false,Body::LongCarrier,mount));
    assert(!std::memcmp(initial.data(),records.data(),3*0x240));
    records=initial;
    auto bad=ends;bad[3]=ends[0];
    assert(!pins.follow(keys,bad,truck,car,pin,false,Body::LongCarrier,mount));
    assert(pins.follow(keys,ends,truck,car,pin,false,Body::LongCarrier,mount));
    ++keys[0];assert(!pins.follow(keys,ends,truck,car,pin,false,Body::LongCarrier,mount));
    std::vector<uint64_t> pool(128);
    Ptr p=reinterpret_cast<Ptr>(pool.data()),out{};
    writeAt(p,p+128);writeAt(p+8,0x110u);writeAt(p+12,2u);
    writeAt(p+40,p+64);writeAt(p+48,0x1ffffu);
    writeAt(p+68,0x00f5ffffu);
    assert(StrapPins::ropeIndex(p,0xf40001u,out)&&out==p+128+0x110);
    assert(!StrapPins::ropeIndex(p,0xf60001u,out));
    assert(!StrapPins::ropeIndex(p,0xf40002u,out));
    writeAt(p+68,0x00f40001u);
    assert(!StrapPins::ropeIndex(p,0xf40001u,out));
    // Both live carriage offsets. Automatic pickup is independent of bed angle.
    for(float a:{0.f,.46f,.9153f,1.f}){
        auto at=sample(standardReach(Body::LongCarrier,mount),a);
        const auto centre=at.point(bedMarker);
        assert(atPickup(at.local(centre+V{.057f,-.095f,.463f})-bedMarker,{0,-1,0}));
        assert(atPickup(at.local(centre+V{.1f,-.2f,.3f})-bedMarker,{0,1,0}));
    }
    assert(!atPickup({0,.45f,.34f},{0,1,0}));
    assert(!atPickup({0,0,.45f},{1,0,0}));
    records=initial;pins={};
    const StrapPins::Points shortRest{{{-.9967f,.20327f,.84875f},{.99671f,.20327f,.84875f},
                                       {-.99671f,-3.92627f,.84875f},{.9967f,-3.92627f,.84875f}}};
    for(int j=0;j<4;j++)writeAt(ends[j],shortRest[j]);
    const auto before=records;
    assert(!pins.follow(keys,ends,truck,car,pin,false,Body::LongCarrier,mount)&&records==before);
    for(int i=0;i<=660;i++){
        auto p2=sample(standardReach(Body::ShortCarrier,tipperMount),float(i<=330?i:660-i)/330);
        auto m=jointFrame({},Joint{Q::pitch(p2.tilt),p2.point(shortBed.marker)});
        assert(pins.follow(keys,ends,truck,car,m,i==660,Body::ShortCarrier,tipperMount));
        for(int j=0;j<4;j++){
            assert(closeTo(get<V>(ends[j]),p2.point(shortRest[j]-tipperPivot),.0001f));
            assert(!std::memcmp(records[j].data()+12,before[j].data()+12,0x240-12));
        }
    }
    assert(records==before);
    for(auto b:{Body::LongCarrier,Body::MediumCarrier,Body::ShortCarrier}){
        const V root=b==Body::LongCarrier?biffMount:b==Body::ShortCarrier?bensonMount:exampleMount(b);
        const auto& g=geometry(b);
        const auto& sockets=StrapPins::socketsFor(b);
        pins={};records=initial;
        for(int i=0;i<4;i++)writeAt(ends[i],root+sockets[i]);
        const auto stowed=records;
        for(int i=0;i<=660;i++){
            const auto pose2=sample(standardReach(b,root),float(i<=330?i:660-i)/330);
            const auto frame=jointFrame({},Joint{Q::pitch(pose2.tilt),pose2.point(g.marker)});
            assert(pins.follow(keys,ends,truck,car,frame,i==660,b,root));
            for(int j=0;j<4;j++)assert(closeTo(get<V>(ends[j]),pose2.point(sockets[j]-g.origin),.0001f));
        }
        assert(records==stowed);
    }
    puts("Straps passed on five configurations. Four pins through 661 poses, exact rest restoration, unchanged hub records, wrong owner, missing rope, generation reuse and moving pickup.");
}
