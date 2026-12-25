#include "../src/carrier.hpp"
#include <cassert>
#include <cstdio>
#include "locations.hpp"
using namespace replay;

static void tipper(){
    const auto& g=shortBed;
    const auto level=standardReach(Body::ShortCarrier,tipperMount);
    assert(level.body==Body::ShortCarrier&&level.travel>=3.1f&&level.travel<3.45f);
    assert(closeTo(level.local(level.point(g.marker)),g.marker,.0001f));
    Saved saved{};saved.captured=true;saved.id.body=Body::ShortCarrier;
    saved.initial[0].key=(287u<<16)|0x100u;
    Change step{};assert(!step.calculate(saved,standardReach()));
    int planes=0,poses=0;
    for(float side:{-.03f,0.f,.03f})for(float grade:{-.05f,-.025f,0.f,.025f,.05f})
    for(float h:{-.74f,-.64f,-.55f,-.49f,-.42f,-.35f}){
        V normal{side,grade,std::sqrt(1-grade*grade-side*side)},road{0,-7.8f,h};
        Pose p{0,0,Body::ShortCarrier,tipperMount};
        if(!fit(road,normal,p))continue;
        ++planes;
        for(int i=0;i<=600;i++){
            const auto pose=sample(p,float(i<300?i:600-i)/300.f);++poses;
            assert(pose.body==Body::ShortCarrier&&step.calculate(saved,pose));
            assert(step.inputs[0].bone()==287&&closeTo(step.inputs[0].translation,pose.shift(),.0001f));
            const V contact=pose.local(tipperPivot+g.roller);
            assert(closeTo(contact,g.roller+V{0,pose.travel,0},.0001f)&&contact.y<g.nose-1.30f);
            float gap=normal.dot(pose.point({0,g.tail,g.underside})-road)-g.halfWidth*std::abs(side);
            assert(gap>.0058f);
            if(i==300)assert(gap<.0061f);
            if(i==600)assert(!std::memcmp(&step.inputs,&saved.initial,sizeof(Batch)));
        }
    }
    assert(planes>=50);
    const auto high=edgeReach(-.32f,Body::ShortCarrier,tipperMount);
    assert(high.body==Body::ShortCarrier&&high.point({0,g.tail,g.underside}).z>-.3121f);
    std::printf("Tipper: %d surfaces, %d poses. Level %.2f deg x %.3f m, tail y %.3f.\n",
       planes,poses,level.tilt/rad,level.travel,level.point({0,g.tail,g.underside}).y);
}
int main(){
    tipper();
    // Wheel-centre readings after driving onto a lowered bed.
    // Replay in deck coordinates, ordered LF, RF, LR, RR.
    const std::array<V,4> tires{{{-.769445f,3.125994f,.994503f},{.720133f,3.076383f,.994625f},
        {-.843755f,.307195f,.994218f},{.607447f,.258860f,.994173f}}};
    for(auto wheel:tires)assert(overDeck(wheel));
    assert(overDeck({-.07154f,1.68578f,1.17592f}));
    assert(overDeck({1.13f,-1.50f,.91f})&&!overDeck({4,0,1.1f}));
    Saved s{};s.captured=true;
    s.initial[0].key=(334u<<16)|0x100u;
    static_assert(std::tuple_size_v<Batch> == 1);
    int cases=0,steps=0;
    float worstGap=0,angle=0;
    for(float side:{-.03f,0.f,.03f})for(float grade:{-.05f,-.025f,0.f,.025f,.05f})
    for(float height:{.81f,.92f,.98f,1.03f,1.15f,1.23f}){
        V normal{side,grade,std::sqrt(1-grade*grade-side*side)},road{0,-10.3f,pivot.z-height};
        Pose p{0,0,Body::LongCarrier,mount};
        if(!fit(road,normal,p))continue;
        ++cases;
        angle=std::max(angle,p.tilt/rad);
        auto clearance=[&](Pose a){return std::min(normal.dot(a.point({1.375f,rear,bottom})-road),
                                                  normal.dot(a.point({-1.375f,rear,bottom})-road));};
        const float gap=clearance(p);
        assert(gap>=.0059f&&gap<=.007f);
        worstGap=std::max(worstGap,gap);
        for(int i=0;i<=600;i++){
            Pose a=sample(p,float(i<300?i:600-i)/300.f);
            Change c{};assert(c.calculate(s,a));++steps;
            assert(clearance(a)>.0058f);
            V pivotLocal=a.local(pivot+guide);
            assert(closeTo(pivotLocal,guide+V{0,a.travel,0},.0001f)&&pivotLocal.y<front-.5f&&pivotLocal.y>rear);
            assert(c.inputs[0].bone()==334);
            assert(closeTo(c.inputs[0].translation,a.shift(),.0001f));
            auto wheels=tires;
            for(V& x:wheels)x=a.local(a.point(x));
            for(auto x:wheels)assert(overDeck(x));
            if(i==600)assert(std::memcmp(&c.inputs,&s.initial,sizeof(Batch))==0);
        }
    }
    assert(cases>=50);
    for(float height:{-2.f,-1.4f,-1.14f,-1.f,-.87f,-.5f,-.1f,.15f}){
        const Pose p=edgeReach(height,Body::LongCarrier,mount);
        assert(p.travel>4.f&&p.travel<=limit&&p.tilt>0&&p.tilt<=19.4f*rad);
        for(int i=0;i<=300;++i){
            const Pose at=sample(p,float(i)/300);
            Change c{};assert(c.calculate(s,at));
            assert(at.point({0,rear,bottom}).z>=height+.0079f);
        }
    }
    Pose example{0,0,Body::LongCarrier,mount};assert(fit({0,-10.3f,-1.13565f},{0,0,1},example));
    // The marker is on the sliding deck. Replay the approach offset
    // measured in the live test with the truck stopped on level ground.
    const V localMarker{0,1.712f,top};
    const V marker=example.point(localMarker);
    const V car=marker+V{.1f,-.2f,.3f};
    const auto parked=example.local(car);
    assert(overDeck(parked));
    assert(std::abs(marker.y+7.78f)<.15f);
    assert((car-Pose{0,0,Body::LongCarrier,mount}.point(parked)).length()>4.5f);
    for(int i=0;i<=300;++i){
        auto pose=sample(example,i/300.f);
        assert(closeTo(pose.local(pose.point(parked)),parked,.0001f));
    }
    std::printf("Geometry: %d surfaces, %d poses, rear clearance <= %.2f mm, max pitch %.2f deg. Level %.2f deg x %.3f m.\n",
            cases,steps,1000*worstGap,angle,example.tilt/rad,example.travel);
}
