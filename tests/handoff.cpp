#include "../src/plugin.cpp"
#include "locations.hpp"
#include <cassert>
#include <thread>
using namespace replay;
using namespace rb::handoff;
namespace handoffTest {
alignas(16) unsigned char storage[0x2300]{};
const Ptr truck=reinterpret_cast<Ptr>(storage),car=truck+0x200,component=truck+0x400,slot=truck+0x600;
const Pair key{truck,car,0x1284007e,0x4400ee,Body::ShortCarrier};
const V child{.000058f,-.000108f,-.44942f};
const V home=tipperPivot+shortBed.marker;
const Basis defaultPose{home-child};
template<typename T> void put(Ptr p,T value){std::memcpy(reinterpret_cast<void*>(p),&value,sizeof(value));}
void packPose(Ptr p,Basis t,int16_t x,int16_t y){
    put(p+64,t.right);put(p+80,t.fwd);put(p+96,t.up);
    put(p+112,t.origin-V{32.f*x,32.f*y,0});put(p+124,x);put(p+126,y);
}
Basis marker(Pose p){return jointFrame({},Joint{Q::pitch(p.tilt),p.point(geometry(p.body).marker)});}
Basis contact(bool backwards){
    return jointFrame({},Joint{backwards?Q{0,0,1,0}:Q{},V{-.029f,-.330f,.527f}});
}
Ptr resolve(uint32_t id){assert(id==key.truckId);return component;}
static unsigned calls=0;
Job received{};
void forward(const Job* j){++calls;received=*j;}
Job stock(){return {car,truck,child,child.y,{},home,home.y,{}};}
void checkPose(const Job& j,const Basis& expected){
    assert(closeTo(j.child,child,.00001f));
    assert(closeTo(j.parent,expected.point(child),.001f));
    assert(j.parentRotation.ok());
    for(const V axis:{V{1,0,0},V{0,1,0},V{0,0,1}})
        assert(closeTo(j.parentRotation*axis,expected.dir(j.childRotation*axis),.001f));
}
void replayHandoff(){
    using namespace sleepLink;
    put(truck+0x9c,key.truckId);put(car+0x9c,key.carId);
    put(component+8,truck|Ptr{3});put(component+0x121,uint8_t{0x10});put(component+0xb0,slot);
    put(slot+0x88,car);put(slot+0xd00,1u);put(slot+0x3b0,0xa4f43033u);
    put(slot+0xac,shortItem);put(slot+0xaa1,uint8_t{1});
    assert(key.owns(component));
    image.store(std::bit_cast<Ptr>(&resolve)-StrapPins::transportRva);
    attach=&forward;
    const auto original=stock();
    const auto task=original;
    // 17.5 degrees and 3.4496 m from the affected Tipper. Exercise a
    // negative world cell, different Y cells and a nearly southbound truck.
    const Basis frame=marker({17.5f*rad,3.4496f,key.body,tipperMount});
    assert(closeTo(frame.origin,{0,-5.306f,.408f},.002f));
    const auto t=jointFrame({},Joint{{0,0,1,0},{-1421.927f,1243.065f,2.852f}});
    packPose(truck,t,-44,38);
    for(bool reverse:{false,true}){
        const auto expected=compose(frame,contact(reverse));
        assert(closeTo(expected.origin,{-.029f,-5.780f,.811f},.002f));
        packPose(car,compose(t,expected),-44,39);
        book.remember(key,tipperMount,frame,expected);
        // Select a second truck with exactly the same equipment.
        const Pair other{truck+0x1800,truck+0x1a00,0x06840211,0x840166,key.body};
        book.remember(other,tipperMount,frame,compose(frame,contact(!reverse)));
        auto before=calls;
        std::thread worker([&](){dispatch(&task);});
        worker.join();
        assert(calls==before+1);
        assert(!std::memcmp(&task,&original,sizeof(Job)));
        checkPose(received,expected);
        // A stale chassis-aligned transform must not replace the contact.
        packPose(car,compose(t,defaultPose),-44,38);
        book.remember(key,tipperMount,frame,defaultPose);
        dispatch(&task);checkPose(received,expected);
        const auto unchanged=[&](const Job& input){
            unsigned last=calls;dispatch(&input);
            assert(calls==last+1&&!std::memcmp(&input,&received,sizeof(Job)));
        };
        Job unrelated=task;unrelated.car+=16;unchanged(unrelated);
        Job wrong=task;wrong.parent.x=2.f;unchanged(wrong);
        put(slot+0x88,Ptr{0});unchanged(task);put(slot+0x88,car);
        put(slot+0x88,other.car);unchanged(task);put(slot+0x88,car);
        put(slot+0xac,longItem);unchanged(task);put(slot+0xac,shortItem);
        put(car+0x9c,key.carId+1);unchanged(task);put(car+0x9c,key.carId);
        put(truck+0x9c,key.truckId+1);unchanged(task);put(truck+0x9c,key.truckId);
        put(slot+0xd00,2u);unchanged(task);put(slot+0xd00,1u);
        book.drop(key.truckId);unchanged(task);
        Record old{};assert(book.lookup(other.truck,other.car,old));
        book.clear();assert(!book.lookup(other.truck,other.car,old));
    }
    image.store(0);attach=nullptr;
}
void sweep(){
    unsigned count=0;
    for(Body b:{Body::LongCarrier,Body::ShortCarrier,Body::MediumCarrier}){
        Pair pair=key;pair.body=b;
        const auto a=exampleMount(b);
        const auto p=standardReach(b,a);
        for(bool reverse:{true,false}){
            Record r{};
            for(int j=0;j<=660;++j){
                const auto surface=marker(sample(p,float(j>330?660-j:j)/330));
                const auto pose=compose(surface,contact(reverse));
                Job job=stock();
                job.parent=a+geometry(b).origin+geometry(b).marker;
                job.childRotation=Q::pitch(.082f);
                assert(r.capture(pair,a,surface,pose));
                assert(r.adjust(job,defaultPose));
                checkPose(job,pose);++count;
            }
        }
    }
    for(Q q:{Q{1,0,0,0},Q{0,1,0,0},Q{0,0,1,0},Q::pitch(.31f)}){
        auto pose=jointFrame({},Joint{q,{}});
        assert(closeTo(rotation(pose)*V{.81f,2.3f,-.61f},pose.dir({.81f,2.3f,-.61f}),.001f));
    }
    std::printf("Handoff passed. Tipper replay, %u poses in both directions, other trucks, Unhook, stale and recycled IDs.\n",count);
}
}
int main(){handoffTest::replayHandoff();handoffTest::sweep();}
