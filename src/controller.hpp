#pragma once
#include "carrier.hpp"
#include "controls.hpp"
#include <algorithm>
namespace rb {
enum class State { Off, Down, Loading, Up, Hauling, Hold };
enum class ArmHint { None, Lower, Move, Raise };

template<class Game> struct Controller {
    using H=typename Game::H;
    H truck{},load{},candidate{},tapSeat{},awaiting{},unhooked{};
    Tap tap{};
    State state{State::Off};
    ArmHint armHint{};
    Pose target{};
    Saved original{};
    Layout rig{};
    uint32_t identity{},candidateId{},autoCar{};
    int pin{-1};
    float fraction{},lostTime{},cooldown{},pending{},parkTime{};
    bool brake{},channelWarning{},warned{},cargoHint{},missLogged{};
    V beforeHook{};
    bool measured{};
    float checkAfter{},tapDelay{};
    bool automaticPending{},triedAuto{};
    bool active()const{return state!=State::Off;}
    bool stowed()const{return fraction<=0;}
    bool loaded()const{return load.valid();}
    bool moving()const{return state==State::Up||state==State::Down;}
    void brakeFor(Game& g,bool b){
        if(brake!=b&&g.exists(truck)){g.park(truck,b);brake=b;}
    }
    void cancelInput(){
        cargoHint=false;autoCar=0;tap={};tapSeat={};parkTime=tapDelay=0;
    }
    void reset(Game& g){
        brakeFor(g,false);*this=Controller{};
    }
    void safeStop(Game& g,const char* why){
        if(!active())return;
        if(original.captured&&!stowed()&&g.exists(truck)&&g.serial(truck)==identity){
            Layout l{};
            if(!g.resolve(truck,l,identity)&&l.same(original.id)){
                Change step{};
                if(!step.calculate(original,{})||!g.write(l,original,step))g.note("Could not restore carrier input channel");
            }
        }
        reset(g);g.note(why);
    }
    bool acquire(Game& g,H vehicle){
        if(!g.isCarrier(vehicle)||!g.still(vehicle))return false;
        uint32_t id=g.serial(vehicle);
        Layout l{};
        if(!id)return false;
        if(auto issue=g.resolve(vehicle,l,id)){
            if(!channelWarning){g.note(issue);channelWarning=true;}
            return false;
        }
        channelWarning=false;
        rig=l;target={0,0,l.body,l.anchor};truck=vehicle;identity=id;pin=l.first+deckJoint;state=State::Hold;
        return true;
    }
    bool prepareMotion(Game& g,const Layout& l){
        if(auto reason=original.capture(l)){
            if(!channelWarning){g.channels(l);g.note(reason);channelWarning=true;}
            return false;
        }
        channelWarning=false;
        target={0,0,l.body,l.anchor};
        if(!g.ground(truck,target,l)){
            target=standardReach(l.body,l.anchor);g.note("Using standard bed travel on uneven ground");
        }
        g.trace("deployment angle (degrees)",target.tilt/rad);
        g.trace("rail travel (metres)",target.travel);
        return true;
    }
    // A detail-level change can rebuild the skeleton without changing
    // either vehicle. Revalidate the replacement on its own merits.
    bool resumeLayout(Game& g,const Layout& l){
        if(!original.captured||l.body!=original.id.body||l.first+deckJoint!=pin)return false;
        Input input{};Change last{};
        if(!getInput(l,deckJoint,input)||!last.calculate(original,sample(target,fraction)))return false;
        if(input.controlled){
            if(input.pose.key!=last.inputs[0].key||!samePose(input.pose,last.inputs[0]))return false;
            original.id=l;
        }else{
            Saved next{};
            if(next.capture(l)||!last.calculate(next,sample(target,fraction)))return false;
            original=next;
        }
        if(!g.write(l,original,last))return false;
        g.note("Restored carrier after vehicle detail change");return true;
    }
    bool present(Game& g,H car,const Basis& deck)const{
        return car.valid()&&car!=truck&&g.exists(car)&&overDeck(deck.local(g.location(car)),rig.body);
    }
    // The carrier may still be at home when the driver changes seats.
    void noticeHome(Game& g,H parked,H car,H player){
        if(active()||!car.valid()||car==parked||!g.driver(car,player)||!acquire(g,parked))return;
        const Basis deck=g.deck(truck,rig,target);
        if(!deck.ok()||!present(g,car,deck)){*this={};return;}
        candidate=car;candidateId=g.serial(car);
    }
    // A native slot, including a factory load, is authoritative. Never
    // attach, detach, hold brakes, move wheels or warp a cargo entity here.
    bool observe(Game& g,const Basis& deck,float dt){
        H current{};
        if(!g.slot(truck,current))return false;
        if(current.valid()){
            if(load!=current){
                g.note(current==awaiting?(automaticPending?"Automatic Hook confirmed in slot 0":"Tap Hook confirmed in slot 0"):
                       "Game has a vehicle in slot 0");
                g.trace("Loaded at bed fraction",fraction);
                checkAfter=(measured&&current==candidate) ? .7f : 0.f;
            }
            // One read-only measurement catches a jump to the home slot.
            // Never send a compensating transform to the game.
            if(checkAfter>0&&g.exists(current)){
                checkAfter-=dt;
                if(checkAfter<=0){
                    const auto delta=deck.local(g.location(current))-beforeHook;
                    if(delta.ok())g.trace("Cargo shift relative to deck after Hook (m)",delta.length());
                }
            }
            awaiting={};pending=0;
        }else if(loaded()){
            unhooked=load;measured=false;checkAfter=0;
            g.note("Slot 0 cleared. Automatic pickup waits for the car to leave the bed");
        }else if(awaiting.valid()){
            pending-=dt;
            if(pending<=0){awaiting={};g.note("Hook not confirmed by slot 0. No repeated tap request");}
        }
        load=current;
        return true;
    }
    void requestLoad(Game& g,bool automatic){
        H other{};
        if(g.slot(truck,other)&&!other.valid()&&g.hook(candidate,truck,automatic)){
            awaiting=candidate;pending=2.f;automaticPending=automatic;
        }else g.note("Hook request declined. No fallback attachment");
        cancelInput();
    }
    bool pickup(Game& g,const Basis& deck,H player,H vehicle,bool inCab,bool stopped,
                bool known,float dt,Controls keys){
        const bool atCar=vehicle.valid()&&vehicle!=truck&&g.driver(vehicle,player)&&present(g,vehicle,deck);
        if(atCar&&!loaded()){
            auto id=g.serial(vehicle);
            if(candidate!=vehicle||candidateId!=id){
                cancelInput();candidate=vehicle;candidateId=id;triedAuto=missLogged=measured=false;
                g.trace("Player vehicle on deck at fraction",fraction);
            }
        }
        if(unhooked.valid()&&(!g.exists(unhooked)||!present(g,unhooked,deck)))unhooked={};
        const bool here=candidateId&&present(g,candidate,deck)&&g.serial(candidate)==candidateId;
        if(!here){candidate={};candidateId=0;triedAuto=missLogged=measured=false;}
        if(!known||loaded()||awaiting.valid()||keys.suspend||!stopped||!here||
           (!atCar&&(!inCab||g.occupied(candidate)))||g.hasParent(candidate)){
            cancelInput();
            return here;
        }
        if(tapSeat!=vehicle){cancelInput();tapSeat=vehicle;}
        // The game tests proximity and direction while driving. No button
        // or bed end stop is required. Native Unhook inhibits recapture.
        autoCar=atCar&&unhooked!=candidate?candidateId:0;
        beforeHook=deck.local(g.location(candidate));measured=beforeHook.ok();
        if(!g.canHook()){cancelInput();return here;}
        if(autoCar&&!triedAuto&&!tap.tracking&&!keys.hookDown&&tapDelay<=0&&
           g.approach(candidate,deck,beforeHook-geometry(rig.body).marker)){
            triedAuto=true;requestLoad(g,true);return here;
        }
        if(!g.settled(candidate)){
            tap={};tapDelay=parkTime=0;return here;
        }
        parkTime+=dt;
        if(parkTime<.55f){tap={};return here;}
        cargoHint=true;
        if(!missLogged&&autoCar){g.missed();missLogged=true;}
        if(!keys.hookVisible){tap={};tapDelay=0;return here;}
        // Wait for the shared Unhook button event to drain before creating
        // a load. Drop the pending tap on any change of seat or target.
        if(tapDelay>0){
            if(keys.hookDown)tapDelay=.13f;
            else if((tapDelay-=dt)<=0)requestLoad(g,false);
        }else if(tap.update(keys.hookDown,dt)){
            tapDelay=.13f;triedAuto=true;
        }
        return here;
    }
    void step(Game& g,float dt,Controls keys,BedMotion* motionOut=nullptr){
        if(motionOut)*motionOut={};
        dt=std::isfinite(dt)?std::clamp(dt,0.f,.06f):0.f;
        armHint=ArmHint::None;cargoHint=false;autoCar=0;
        if(!active()&&keys.arm<=0)return;
        H player=g.player();
        if(!g.exists(player)){safeStop(g,"Carrier stopped on player change");return;}
        H vehicle=g.driven(player);
        if(!active()){
            if(!vehicle.valid()||!g.driver(vehicle,player)||!acquire(g,vehicle))return;
        }
        if(!g.exists(truck)||g.serial(truck)!=identity){
            truck={};reset(g);g.note("Carrier vehicle changed");return;
        }
        const float dist=(g.location(player)-g.location(truck)).length();
        const bool fitted=g.isCarrier(truck);
        if(!fitted&&dist<15.f){
            reset(g);g.note("Fitted carrier changed");return;
        }
        const bool inCab=vehicle==truck&&g.driver(truck,player);
        const bool stopped=g.still(truck);
        // Equipment queries can temporarily return no item on distant
        // vehicles. Do not query or drive the unstreamed arm.
        if(!fitted){cancelInput();brakeFor(g,false);return;}
        Layout l{};
        const auto trouble=g.resolve(truck,l,identity);
        if(!trouble&&l.body!=rig.body){
            reset(g);g.note("Carrier equipment replaced");return;
        }
        if(!trouble&&stowed()&&l.first+deckJoint!=pin){
            pin=l.first+deckJoint;original={};
        }
        if(trouble||l.first+deckJoint!=pin||(!stowed()&&!l.same(rig)&&!resumeLayout(g,l))){
            cancelInput();lostTime+=dt;
            // A stream-out is not a request to retract the arm.
            brakeFor(g,false);
            if(lostTime>1.5f&&lostTime<=1.5f+dt)g.note(trouble?trouble:"Waiting for carrier layout");
            if(stowed()&&inCab&&stopped&&!keys.suspend)armHint=ArmHint::Lower;
            return;
        }
        lostTime=0;rig=l;
        const Basis deck=g.deck(truck,l,sample(target,fraction));
        if(!deck.ok()){cancelInput();brakeFor(g,false);return;}
        const bool known=observe(g,deck,dt);
        const bool carHere=pickup(g,deck,player,vehicle,inCab,stopped,known,dt,keys);
        const bool occupied=loaded()&&g.exists(load)&&g.occupied(load);
        float arm=(inCab&&!keys.suspend&&!keys.hookDown&&tapDelay<=0&&!awaiting.valid()&&stopped)?keys.arm:0.f;
        if(!arm)warned=channelWarning=false;
        if(occupied){
            if(arm&&!warned)g.note("Exit car before moving the arm");
            warned=arm!=0;
            arm=0;
        }
        if(inCab&&stopped&&!keys.suspend&&!occupied)
            armHint=stowed()?ArmHint::Lower:fraction>=1?ArmHint::Raise:ArmHint::Move;
        bool motion=(arm>0&&fraction<1)||(arm<0&&fraction>0);
        if(stowed()&&motion&&!moving()){
            if(cooldown>0){cooldown-=dt;motion=false;}
            else if(!prepareMotion(g,l)){cooldown=.6f;motion=false;}
        }else cooldown=0;
        if(motion){
            cancelInput();
            const float last=fraction;
            fraction=std::clamp(last+dt*arm/5.5f,0.f,1.f);
            if(arm>0&&fraction>=.995f)fraction=1;
            if(arm<0&&fraction<=.005f)fraction=0;
            Change cmd{};
            if(!cmd.calculate(original,sample(target,fraction))||!g.write(l,original,cmd)){
                fraction=last;safeStop(g,"Vehicle rejected bed motion");return;
            }
            if(motionOut&&fraction!=last){
                // The power pack is fixed to the frame, even at full extension.
                *motionOut={identity,l.anchor+geometry(l.body).origin+V{0,1.3f,0},arm,loaded()};
            }
            state=arm>0?State::Down:State::Up;
            if(stowed()){
                state=loaded()?State::Hauling:State::Hold;
                g.note(loaded()?"Bed stowed with native cargo":"Bed stowed");
            }else if(fraction>=1.f){
                state=State::Loading;g.note("Bed lowered");
            }
        }else if(moving())state=State::Hold;
        if(stowed()&&!loaded()&&!carHere&&!awaiting.valid()&&!unhooked.valid()){
            reset(g);return;
        }
        // A paused or extended deck does not command the truck brakes.
        brakeFor(g,motion&&stopped);
        if(brake)g.park(truck,true);
        if(stowed()&&loaded())state=State::Hauling;
        if(stowed()&&!loaded()&&carHere)state=State::Hold;
    }
};
} // namespace rb
