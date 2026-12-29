#include "../src/controls.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace rb;
struct TestPad {
    float arm{};
    float axis(unsigned a){
        assert(a==0x231477f0u);
        return arm;
    }
};
struct Id{
    int key{};
    bool valid()const{return key!=0;}
    bool operator==(const Id&)const=default;
};
struct Trip {
    using H=Id;
    Id vehicle{2};
    bool exitButton{},exitTask{},sitting{true};
    bool running{true},busy{};
    int stickReads{},exitReads{};
    Id player(){return {1};}
    bool exists(Id p){return p.valid();}
    Id driven(Id){return vehicle;}
    bool driver(Id,Id){return true;} // Seat ownership can lag the actual exit.
    bool seated(Id,Id){return sitting;}
    bool leaving(Id,Id){return exitTask;}
    bool engineRunning(Id v){assert(v==Id{2});return running;}
    bool entering(Id,Id){return busy;}
    bool down(unsigned k){++exitReads;return k==action::exitVehicle&&exitButton;}
    float axis(unsigned k){assert(k==action::arm);++stickReads;return stick;}
    float stick{};
};
void coldStart(float hz){
    SeatGate gate{};Trip trip{};InputFilter filter{};
    auto read=[&](InputSeat expected){
        const auto seat=gate.poll(trip,Id{2},Id{3},1/hz);
        assert(seat==expected);
        return filter.read(trip,1/hz,seat==InputSeat::None,seat==InputSeat::Truck);
    };
    // Both driver and seating tests succeed before the ignition sequence ends.
    trip.running=false;
    for(int i=0;i<2*hz;++i){
        trip.stick=std::sin(6.2831853f*i/hz);
        assert(read(InputSeat::None).suspend);
    }
    trip.running=true;trip.busy=true;trip.stick=1;
    for(int i=0;i<hz;++i)assert(read(InputSeat::None).suspend);
    assert(!trip.stickReads&&!trip.exitReads);
    // Carrying the last hotwire gesture back into gameplay cannot lower the bed.
    trip.busy=false;
    for(int i=0;i<hz;++i)assert(read(InputSeat::Truck).suspend);
    trip.stick=std::numeric_limits<float>::quiet_NaN();
    assert(read(InputSeat::Truck).suspend);
    trip.stick=.30f;assert(read(InputSeat::Truck).suspend);
    trip.stick=0;assert(read(InputSeat::Truck).suspend);
    assert(!read(InputSeat::Truck).suspend);
    trip.stick=.72f;
    for(int i=0;i<hz;++i)read(InputSeat::Truck);
    assert(read(InputSeat::Truck).arm==.72f);
    trip.running=false;assert(read(InputSeat::None).suspend);
    const int count=trip.stickReads;
    trip.vehicle=Id{3};
    read(InputSeat::Cargo);
    assert(!read(InputSeat::Cargo).suspend&&trip.stickReads==count);
}
void exitHeld(float hz){
    SeatGate gate{};Trip trip{};InputFilter filter{};
    auto read=[&](){
        const auto seat=gate.poll(trip,Id{2},Id{3},1/hz);
        return filter.read(trip,1/hz,seat==InputSeat::None,seat==InputSeat::Truck);
    };
    read();trip.stick=1;
    for(int i=0;i<hz;++i)read();
    assert(read().arm==1);
    const int before=trip.stickReads;
    trip.exitButton=true;assert(read().suspend);
    trip.exitButton=false;assert(read().suspend);
    trip.exitTask=true;for(int i=0;i<hz;++i)assert(read().suspend);
    trip.sitting=false;trip.exitTask=false;
    for(int i=0;i<hz;++i)assert(read().suspend);
    trip.vehicle={};for(int i=0;i<hz*2;++i)assert(read().suspend);
    assert(before==trip.stickReads);
    trip.sitting=true;trip.vehicle={3};
    for(int i=0;i<hz;++i)assert(!read().arm);
    assert(before==trip.stickReads);
    trip.vehicle={};read();trip.vehicle={2};
    for(int i=0;i<hz;++i)assert(!read().arm);
    trip.stick=0;read();trip.stick=-1;
    for(int i=0;i<hz;++i)read();
    assert(read().arm==-1);
}
int main(){
    for(float hz: {20.f,30.f,60.f,144.f}){
        coldStart(hz);
        exitHeld(hz);
        InputFilter filter{};
        TestPad pad{};
        auto next=[&](bool menu=false){return filter.read(pad,1/hz,menu);};
        pad.arm=.25f;
        for(int i=0;i<2*hz;++i)assert(next().arm==0);
        pad.arm=1;
        for(int i=0;i<hz*.1f;++i)assert(next().arm==0);
        for(int i=0;i<hz*.3f;++i)next();
        assert(next().arm==1);
        pad.arm=0;
        assert(next().arm==0);
        pad.arm=-.72f;
        for(int i=0;i<hz*.3f;++i)next();
        assert(next().arm==-.72f);
        assert(next(true).suspend);
        for(int i=0;i<hz;++i)assert(next().arm==0);
        pad.arm=0;next();
        Tap tap{};
        for(int i=0;i<hz;++i)assert(!tap.update(true,1/hz));
        assert(!tap.update(false,1/hz)); // already held on prompt creation
        for(int i=0;i<hz*.03f;++i)assert(!tap.update(true,1/hz));
        assert(tap.update(false,1/hz));
        assert(!tap.update(false,1/hz));
        for(int i=0;i<hz;++i)assert(!tap.update(true,1/hz));
        assert(!tap.update(false,1/hz));
        assert(!tap.update(true,1/hz));assert(tap.update(false,1/hz));
    }
    puts("PAD passed at 20/30/60/144 Hz. Cold start, neutral rearm, arm-only input, exit, tap, holds and menus.");
}
