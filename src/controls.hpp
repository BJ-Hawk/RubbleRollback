#pragma once
#include <algorithm>
#include <cmath>

namespace rb {
// Read only game actions. The Hook action is scoped to an active prompt.
namespace action {
constexpr unsigned arm=0x231477f0u,vehicleY=0x8a81c00cu;
constexpr unsigned hook=0x5d1bfa76u,exitVehicle=0xfefab9b4u;
}
struct Controls {
    float arm{};
    bool hookDown{},hookVisible{};
    bool suspend{};
};
enum class InputSeat { None, Truck, Cargo };
// Being listed as driver during an exit is not enough. Drop vehicle
// prompts on the exit action itself, before the animation can take over.
struct SeatGate {
    float exiting{};
    template<class Game> InputSeat poll(Game& g,typename Game::H truck,typename Game::H car,float dt){
        exiting=std::max(0.f,exiting-dt);
        if(!truck.valid())return InputSeat::None;
        const auto p=g.player();
        if(!g.exists(p))return InputSeat::None;
        const auto v=g.driven(p);
        if(!v.valid()||(v!=truck&&v!=car)||!g.exists(v)||!g.driver(v,p))return InputSeat::None;
        if(g.down(action::exitVehicle)||g.leaving(p,v))exiting=.45f;
        if(exiting>0||!g.seated(p,v))return InputSeat::None;
        return v==truck?InputSeat::Truck:InputSeat::Cargo;
    }
};
struct InputFilter {
    float start{};
    int direction{};
    bool blocked{};
    template<class Pad> Controls read(Pad& p,float dt,bool menu,bool allowArm=true){
        Controls c{};
        if(menu){*this={};blocked=true;c.suspend=true;return c;}
        dt=std::isfinite(dt)?std::clamp(dt,0.f,.06f):0.f;
        float value=0;
        if(allowArm){
            value=p.axis(action::arm);
            if(!std::isfinite(value)||std::abs(value)<.26f)value=p.axis(action::vehicleY);
        }
        if(!std::isfinite(value))value=0;
        const int dir=value>.33f?1:value<-.33f?-1:0;
        if(blocked){
            if(!dir)blocked=false;
            c.suspend=true;return c;
        }
        if(dir!=direction){start=0;direction=dir;}
        if(dir){
            start+=dt;
            if(start>=.18f)c.arm=std::clamp(value,-1.f,1.f);
        }
        return c;
    }
};
// An idle sample must follow any seat, target or menu change. A tap
// commits on release, so a held action never repeats or becomes a tap.
struct Tap {
    bool armed{},tracking{};
    float elapsed{};
    bool update(bool down,float dt){
        if(!down){
            const bool fire=armed&&tracking&&elapsed>0&&elapsed<=.22f;
            *this={};armed=true;
            return fire;
        }
        if(!armed)return false;
        tracking=true;
        elapsed+=dt;
        if(elapsed>.22f)armed=false;
        return false;
    }
};
} // namespace rb
