// SPDX-License-Identifier: GPL-3.0-only
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <limits>
#include <vector>
#include <vise_game.hpp>
#include "controller.hpp"
#include "prompts.hpp"
#include "pickup.hpp"
#include "straps.hpp"
#include "handoff.hpp"
#include "audio_win.hpp"

namespace {
using namespace rb;
namespace E=vise::natives::ENTITY;
namespace C=vise::natives::VEHICLE;
namespace P=vise::natives::PED;
namespace T=vise::natives::AITRANSPORT;
namespace M=vise::natives::MISC;
namespace A=vise::natives::PLAYER;
using Tag=vise::NativeHandle;
using Vec=vise::Vec3;
constexpr Vec pack(V a){return {a.x,a.y,a.z};}
constexpr V xyz(Vec a){return {a.x,a.y,a.z};}
constexpr Ptr moveParts=0x04e2a370,forgetPart=0x04e2c4e0;
constexpr Ptr vehicleResolver=0x00d35050,fragmentOf=0x04e258f0;
using ResolveVehicle=Ptr (*)(const Tag*);
using VehicleFragment=Ptr (*)(Ptr);
int guard(DWORD code);
vise_handle_t putId{};
// Keep the native wrapper's normal game lock, argument resolution and
// validation. Only our synchronous call is routed to trailer contact mode.
bool requestHook(const Invoker& n,Tag car,Tag truck,Ptr c,Ptr t,int& code){
    if(!pickup::putCar||!t||!c||c==t||pickup::request.truck)return false;
    pickup::request={t,c};
    bool sent=false;
    __try{
        sent=n.invoke_void(C::ATTACH_VEHICLE_ON_TO_TRAILER,car,truck,0);
        code=pickup::request.result;
        sent=sent&&pickup::request.seen&&code==0;
    }__finally{
        pickup::request={};
    }
    return sent;
}
// The factory stop/turn pair and the separate indicator pair are adjacent
// in the Scarlett catalogue. Only an instance's two references may change.
// The four definitions and their light lists stay owned by the game.
struct LampRouting {
    Ptr owner{},manager{},rows{},slots[2]{},before[2]{},after[2]{};
    uint32_t serial{},count{};
    static bool readable(Ptr p,size_t bytes){
        MEMORY_BASIC_INFORMATION info{};
        if(!heap(p)||!VirtualQuery(reinterpret_cast<void*>(p),&info,sizeof(info))||
           info.State!=MEM_COMMIT||(info.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
        return p+bytes<=reinterpret_cast<Ptr>(info.BaseAddress)+info.RegionSize;
    }
    static bool bulb(Ptr def,uint32_t expected,uint32_t frontKey,uint32_t rearKey,uint32_t banned){
        const Ptr list=ptr(def+152);
        if(u32(def+144)!=expected||u32(def+148)!=expected||!readable(list,expected*24ull))return false;
        bool a=false,b=false;
        for(uint32_t i=0;i<expected;++i){
            const auto key=u32(list+24ull*i);
            if(key==banned)return false;
            if(key==frontKey)a=true;
            if(key==rearKey)b=true;
        }
        return a&&b;
    }
    static bool pair(int i,Ptr from,Ptr to){
        constexpr uint32_t original[]{0x5dcd9030,0x11b560e2},split[]{0x5923cf00,0xe2a609c8};
        constexpr uint32_t turn[]{0xe91d4563,0xf9c8d7fc},frontKey[]{0xcad607ea,0x7a48b711};
        constexpr uint32_t stop[]{0xdf57adc1,0x0785fe1d},amber[]{0xed2acc8f,0x06b84fd2};
        return ptr(from)==ptr(to)&&u32(from+8)==original[i]&&u32(to+8)==split[i]&&
            u32(from+16)==turn[i]&&!std::memcmp(reinterpret_cast<void*>(from+16),reinterpret_cast<void*>(to+16),128)&&
            bulb(from,6,frontKey[i],stop[i],amber[i])&&bulb(to,10,frontKey[i],amber[i],stop[i]);
    }
    bool current(Ptr v,uint32_t id,Ptr m)const{
        return owner==v&&serial==id&&manager==m&&heap(m)&&heap(v)&&u32(v+0x9c)==id&&
            (ptr(m+8)&~Ptr(15))==v&&ptr(m+0x70)==rows&&u32(m+0x6c)==count&&
            count>=3&&count<=u32(m+0x68)&&u32(m+0x68)<=128&&heap(rows);
    }
    bool validSlot(int i)const{
        const Ptr p=slots[i];
        return p>=rows+8&&p<rows+40ull*count&&(p-rows)%40==8&&
            ptr(p-8)==(Ptr(1)<<(15-i))&&get<uint8_t>(p+28)==15-i;
    }
    static bool change(Ptr p,Ptr old,Ptr next){
        return InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(p),
            reinterpret_cast<void*>(next),reinterpret_cast<void*>(old))==reinterpret_cast<void*>(old);
    }
    void restore(Ptr v,uint32_t id,Ptr m){
        if(current(v,id,m))for(int i=0;i<2;++i)
            if(validSlot(i))change(slots[i],after[i],before[i]);
        *this={};
    }
    bool routed(Ptr v,uint32_t id,Ptr m)const{
        return current(v,id,m)&&validSlot(0)&&validSlot(1)&&ptr(slots[0])==after[0]&&ptr(slots[1])==after[1];
    }
    bool install(Ptr v,uint32_t id,Ptr m){
        if(manager||!heap(m)||!heap(v)||!id)return false;
        LampRouting next{};
        next.owner=v;next.serial=id;next.manager=m;next.rows=ptr(m+0x70);next.count=u32(m+0x6c);
        if(!next.current(v,id,m)||!readable(next.rows,next.count*40ull))return false;
        bool braking=false;
        for(uint32_t j=0;j<next.count;++j){
            const Ptr row=next.rows+40ull*j;
            const int bit=get<uint8_t>(row+36);
            if(bit==8&&ptr(row)==256&&heap(ptr(row+8)))braking=true;
            if(bit!=15&&bit!=14)continue;
            const int i=15-bit;
            if(next.slots[i])return false;
            next.slots[i]=row+8;
            next.before[i]=ptr(row+8);next.after[i]=next.before[i]-320;
        }
        if(!braking||next.before[1]!=next.before[0]+160)return false;
        // A live reload can inherit the correctly split pair on this truck.
        if(readable(next.before[0],640)&&u32(next.before[0]+8)==0x5923cf00&&
           u32(next.before[1]+8)==0xe2a609c8){
            for(int i=0;i<2;++i){
                next.after[i]=next.before[i];
                if(!next.validSlot(i)||!pair(i,next.after[i]+320,next.after[i]))return false;
            }
            *this=next;return true;
        }
        if(!readable(next.after[0],640))return false;
        for(int i=0;i<2;++i)if(!next.validSlot(i)||!pair(i,next.before[i],next.after[i]))return false;
        if(!next.current(v,id,m)||!change(next.slots[0],next.before[0],next.after[0]))return false;
        if(!change(next.slots[1],next.before[1],next.after[1])){
            change(next.slots[0],next.after[0],next.before[0]);return false;
        }
        *this=next;return true;
    }
};
constexpr Ptr lampOf=0x04e9dbe0;
using Component=Ptr (*)(uint32_t);
struct Game {
    using H=Tag;
    vise::Host api{nullptr};
    vise::game::NativeInvoker n{};
    Ptr base{};
    bool faulted{};
    void log(const char* text)const{
        char line[256];std::snprintf(line,sizeof(line),"RubbleRollback | %s",text);
        api.log(VISE_LOG_INFO,line);
    }
    void note(const char* text)const{log(text);}
    void trace(const char* key,float value)const{
        char line[128];std::snprintf(line,sizeof(line),"%s %.4f",key,static_cast<double>(value));log(line);
    }
    bool exists(H h)const{return h.valid()&&n.call<bool>(E::DOES_ENTITY_EXIST,h);}
    H player()const{return n.call<H>(A::PLAYER_PED_ID);}
    H driven(H p)const{return n.call<H>(P::GET_VEHICLE_PED_IS_USING,p,false);}
    H occupant(H v,int seat)const{return n.call<H>(C::GET_PED_IN_VEHICLE_SEAT,v,seat);}
    bool driver(H v,H p)const{return p.valid()&&occupant(v,-1)==p;}
    bool engineRunning(H v)const{return n.call<bool>(C::GET_IS_VEHICLE_ENGINE_RUNNING,v);}
    bool entering(H p,H v)const{
        return n.try_call<bool>(P::IS_PED_GETTING_INTO_A_VEHICLE,p).value_or(true)||
               n.try_call<bool>(P::_IS_PED_STEALING_VEHICLE,p,v).value_or(true);
    }
    bool leaving(H p,H v)const{return n.call<bool>(T::IS_PED_EXITING_TRANSPORT,p,v);}
    bool seated(H p,H v)const{
        // Already checked driver ownership and the exit task. Some
        // vehicle seats never report "sitting" even after entry.
        return n.call<bool>(P::IS_PED_SITTING_IN_VEHICLE,p,v)||
               n.call<bool>(P::IS_PED_IN_VEHICLE,p,v,false,false,false);
    }
    bool occupied(H v)const{
        for(int i=-1;i<4;i++)if(exists(occupant(v,i)))return true;
        return false;
    }
    bool still(H v)const{
        auto speed=n.try_call<float>(E::GET_ENTITY_SPEED,v);
        return speed.has_value()&&std::abs(*speed)<.38f;
    }
    Body body(H v)const{
        if(!exists(v))return Body::None;
        return matchBody(n.call<uint32_t>(C::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE,v,slotId));
    }
    bool isCarrier(H v)const{return carrier(body(v));}
    bool hasParent(H car)const{return n.call<bool>(E::IS_ENTITY_ATTACHED,car);}
    void park(H t,bool enabled)const{n.invoke_void(C::SET_VEHICLE_HANDBRAKE,t,enabled);}
    // 1.0.2.1: despite the map's label this is a carrier slot query.
    // 4A823D0 -> 4AB3F20 -> 1C0190 returns the entity at slot 0x88 + 0x90*i.
    bool slot(H truck,H& cargo)const{
        auto result=n.try_call<H>(C::GET_BREAKABLE_VEHICLE_LOCK_OBJECT,truck,0);
        if(!result)return false;
        cargo=*result;
        return true;
    }
    bool canHook()const{return pickup::putCar&&vise_handle_valid(putId);}
    bool settled(H car)const{
        auto speed=n.try_call<float>(E::GET_ENTITY_SPEED,car);
        return speed.has_value()&&std::abs(*speed)<.55f;
    }
    bool approach(H car,const Basis& deck,V fromPin)const{
        auto speed=n.try_call<float>(E::GET_ENTITY_SPEED,car);
        if(!speed||*speed>4.5f)return false;
        const Basis now=basis(car);
        return now.ok()&&now.up.dot(deck.up)>.95f&&atPickup(fromPin,deck.localDir(now.fwd));
    }
    void missed()const{log("Tap Hook available outside automatic pickup");}
    bool hook(H car,H truck,bool automatic)const{
        if(!canHook()||!exists(car)||!isCarrier(truck)||hasParent(car))return false;
        int code=-1;
        bool sent=requestHook(n,car,truck,rawVehicle(car),rawVehicle(truck),code);
        char line[150];
        std::snprintf(line,sizeof(line),"%s Hook in contact mode, game result %d, sent=%d",automatic?"Automatic":"Tap",code,int(sent));
        log(line);
        return sent;
    }
    V location(H a)const{return xyz(n.call<Vec>(E::GET_ENTITY_COORDS,a,true));}
    V offset(H a,V b)const{return xyz(n.call<Vec>(E::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,a,pack(b)));}
    Basis basis(H a)const{
        V p=offset(a,{});
        return {p,offset(a,{1,0,0})-p,offset(a,{0,1,0})-p,offset(a,{0,0,1})-p};
    }
    V bonePoint(H v,int i)const{return xyz(n.call<Vec>(E::GET_WORLD_POSITION_OF_ENTITY_BONE,v,i));}
    Basis deck(H truck,const Layout& l,Pose fallback)const{
        auto t=basis(truck);
        fallback.body=l.body;fallback.anchor=l.anchor;
        // The animated model buffer can momentarily contain the home
        // transform. The actuator remains the source of the deployed pose.
        if(fallback.travel>0||fallback.tilt>0){
            Joint frame=get<Joint>(l.model(l.frame()));
            if(!frame.q.ok()||!frame.pos.ok())frame={Q{},l.anchor+geometry(l.body).origin};
            Input input{};
            Joint relative{Q::pitch(fallback.tilt),fallback.shift()};
            if(getInput(l,deckJoint,input)&&input.controlled&&input.pose.source()==2)
                relative={input.pose.rotation,input.pose.translation};
            return jointFrame(t,frame.child(relative));
        }
        const auto joint=get<Joint>(l.model(deckJoint));
        if(joint.q.ok()&&joint.pos.ok())return jointFrame(t,joint);
        return jointFrame(t,{Q::pitch(fallback.tilt),fallback.slider()});
    }
    bool wheels(H v,std::array<V,4>& points)const{
        constexpr uint32_t names[]{0xC5632281,0x07F7A965,0x6512E1D6,0x638BE088};
        for(int i=0;i<4;++i){
            auto index=n.try_call<int>(E::GET_ENTITY_BONE_INDEX_BY_NAME,v,names[i]);
            if(!index||*index<=0||*index>=4096)return false;
            V p=bonePoint(v,*index);
            if(!p.ok()||p.length()<.001f)return false;
            points[i]=p;
        }
        return true;
    }
    // A ground query can miss a bridge. Match both rear wheel centres to
    // the truck's own round collision bounds rather than guessing a radius.
    bool wheelRoad(H v,const Layout& l,const Basis& b,float& height)const{
        std::array<V,4> tires{};
        if(!wheels(v,tires))return false;
        const Ptr compound=ptr(l.owner+32);
        if(!heap(compound)||get<uint8_t>(compound+16)!=6)return false;
        const int count=us(compound+0x98);
        const Ptr shapes=ptr(compound+0x70),transforms=ptr(compound+0x78);
        if(count<4||count>256||!heap(shapes)||!heap(transforms))return false;
        const V points[]{b.local(tires[2]),b.local(tires[3])};
        float road[2]{};bool found[2]{};
        for(int j=0;j<count;++j){
            const auto part=ptr(shapes+8ull*j);
            if(!heap(part)||get<uint8_t>(part+16)!=8)continue;
            const auto at=get<V>(transforms+64ull*j+48);
            const auto r=get<V>(part+32),lo=get<V>(part+48);
            if(!(r.z>.23f&&r.z<.96f&&std::abs(r.z-r.y)<.01f&&std::abs(lo.z+r.z)<.01f))continue;
            for(int side=0;side<2;++side)if(closeTo(at,points[side],.16f)){
                found[side]=true;road[side]=points[side].z-r.z;
            }
        }
        if(!found[0]||!found[1]||std::abs(road[0]-road[1])>.09f)return false;
        height=std::max(road[0],road[1]);return true;
    }
    bool ground(H v,Pose& t,const Layout& l)const{
        Basis b=basis(v);
        if(!b.ok())return false;
        const auto& g=geometry(t.body);
        // Samples are behind the stowed tail. Estimate the road plane at the
        // contact line. On a bank the high edge determines the tilt.
        V points[3]{},normals[3]{};
        int hits=0;float highest=-10.f;bool level=b.up.z>=.993f;
        for(float x:{-g.sampleX,g.sampleX,0.f}){
            const auto p=b.point(t.anchor+V{x,g.sampleY,.60f});
            alignas(16) float normal[4]{};
            alignas(16) float height[4]{};
            if(!n.call<bool>(M::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD,pack(p),height,normal))continue;
            V normalWorld{normal[0],normal[1],normal[2]};
            if(!std::isfinite(height[0])||!normalWorld.ok()||normalWorld.z<.55f||std::fabs(normalWorld.length()-1)>.02f)continue;
            if(normalWorld.z<.95f)level=false;
            points[hits]=b.local({p.x,p.y,height[0]});normals[hits]=b.localDir(normalWorld);
            if(!points[hits].ok()||points[hits].z<t.anchor.z-2.50f||points[hits].z>t.anchor.z+.15f)continue;
            highest=std::max(highest,points[hits].z);
            ++hits;
        }
        if(!hits){
            // Ground queries sometimes miss elevated road surfaces. Use rear
            // wheel centres only when the chassis itself is nearly level.
            float roadZ{};
            if(b.up.z<.9994f||!wheelRoad(v,l,b,roadZ))return false;
            log("No terrain hit, using both rear wheel bounds");
            if(!fit({t.anchor.x,t.anchor.y+g.sampleY,roadZ},{0,0,1},t))t=edgeReach(roadZ,t.body,t.anchor);
            return true;
        }
        if(hits<2)level=false;
        V sum{},pt{};
        for(int i=0;i<hits;++i){sum=sum+normals[i];pt=pt+points[i];}
        V road=sum*(1.f/sum.length());pt=pt*(1.f/static_cast<float>(hits));
        for(int i=0;i<hits;++i)if(std::abs(road.dot(points[i]-pt))>.05f)level=false;
        if(level&&fit(pt,road,t))return true;
        t=edgeReach(highest,t.body,t.anchor);
        log("Using high edge of uneven road for bed tilt");return true;
    }
    Ptr rawVehicle(H v)const{
        alignas(16) const H in=v;
        Ptr p=reinterpret_cast<ResolveVehicle>(base+vehicleResolver)(&in);
        if(!heap(p)||get<uint8_t>(p+0x30)!=2)return 0;
        return p;
    }
    uint32_t serial(H v)const{
        Ptr p=rawVehicle(v);
        if(!p)return 0;
        auto id=u32(p+0x9c);
        return (id&0x3e0000)==0x40000?id:0;
    }
    const char* resolve(H v,Layout& l,uint32_t id)const{
        Ptr p=rawVehicle(v);
        if(!p||!id||id!=u32(p+0x9c))return "Vehicle identity changed";
        const Body b=body(v);
        if(!carrier(b))return "Fitted body changed";
        Ptr f=reinterpret_cast<VehicleFragment>(base+fragmentOf)(p);
        if(const auto problem=l.find(f,b))return problem;
        if(!intact(l))return "Vehicle animation busy";
        return nullptr;
    }
    LampRouting routes{};
    H routedTruck{};
    bool lampWarning{};
    Ptr component(Ptr fn,uint32_t id)const{
        if((id&0x3e0000)!=0x40000)return 0;
        return reinterpret_cast<Component>(base+fn)(id);
    }
    void restoreLights(){
        const Ptr v=exists(routedTruck)?rawVehicle(routedTruck):0;
        const auto id=v?u32(v+0x9c):0u;
        if(routes.manager)routes.restore(v,id,component(lampOf,id));
        routedTruck={};lampWarning=false;
    }
    void indicators(H t,uint32_t id){
        if(routedTruck.valid()&&(routedTruck!=t||routes.serial!=id))restoreLights();
        if(!t.valid())return;
        const Ptr v=rawVehicle(t);
        if(!v||u32(v+0x9c)!=id)return;
        const Ptr m=component(lampOf,id);
        if(!m||routes.routed(v,id,m))return;
        if(routes.manager)routes.restore(v,id,m);
        if(routes.install(v,id,m)){
            routedTruck=t;lampWarning=false;
            log("Carrier signals now use indicator_lr and indicator_rr. Brake channel unchanged");
        }else if(!lampWarning){
            lampWarning=true;log("No matching combined signals. Keeping factory routing");
        }
    }
    // Supplemental light on the ground is independent of the actual
    // vehicle lamp. Never draw a constant light over a flashing indicator.
    void lamps(H t,int first,Body bdy,V anchor)const{
        if(!carrier(bdy))return;
        auto state=[&](uint32_t flag){return n.call<bool>(C::_GET_LIGHTS_STATE,t,flag);};
        const bool running=state(0xc6a2c4f2u);
        const bool stop=state(0x6d5bc0dcu);
        const bool backing=state(0x6ad8e078u)||xyz(n.call<Vec>(E::GET_ENTITY_SPEED_VECTOR,t,true)).y<-.22f;
        if(!running&&!stop&&!backing)return;
        Basis truck=basis(t);
        if(!truck.ok())return;
        auto emit=[&](int lens,V fallback,int r,int g,int b,float range,float power){
            V at=truck.point(anchor+geometry(bdy).origin+fallback);
            if(first>0){
                const V actual=bonePoint(t,first+lens);
                if(closeTo(at,actual,.17f))at=actual;
            }
            n.invoke_void(vise::natives::GRAPHICS::DRAW_LIGHT_WITH_RANGE,
                         pack(at-truck.fwd*.075f),r,g,b,range,power);
        };
        const bool compact=bdy!=Body::LongCarrier;
        const int stopLens=bdy==Body::ShortCarrier?44:bdy==Body::MediumCarrier?43:42;
        for(int i=0;i<2;++i){
            if(running||stop){
                const V lens=compact?V{i?.86342f:-.89644f,-1.23987f,.16369f}
                                   :V{i?1.079f:-1.1206f,-1.1676f,.2046f};
                emit(stopLens+2*i,lens,255,12,4,stop?.33f:.2f,stop?.42f:.12f);
            }
            if(backing){
                const V lens=compact?V{i?.74409f:-.77711f,-1.23987f,.16369f}
                                   :V{i?.93f:-.9714f,-1.1676f,.2046f};
                emit((compact?39:38)+2*i,lens,255,237,210,.43f,.52f);
            }
        }
    }
    void channels(const Layout& l)const{
        Input data{};const bool ok=getInput(l,deckJoint,data);
        char msg[248];
        std::snprintf(msg,sizeof(msg),
            "deck bone=%d group=%d primary=%d secondary=%d source=%d mask=%08x refs=%d map=%u poses=%d ready=%d controlled=%d",
            l.first+deckJoint,data.group,data.slot,data.secondary,data.pose.source(),data.mask,
            data.sources,u32(l.owner+0x1c4),l.posed,int(ok),int(data.controlled));
        log(msg);
        trace("frame offset from stock (m)",(get<V>(l.model(l.frame())+16)-geometry(l.body).origin).length());
    }
    void move(Ptr f,const Batch& poses)const{
        using Actuate=void (*)(Ptr,uint32_t,const PartPose*,uint32_t,bool);
        reinterpret_cast<Actuate>(base+moveParts)(f,1,poses.data(),static_cast<uint32_t>(poses.size()),true);
    }
    void clear(Ptr owner,uint32_t key)const{
        using Clear=bool (*)(Ptr,uint32_t);
        reinterpret_cast<Clear>(base+forgetPart)(owner,key);
    }
    bool write(const Layout& l,const Saved& s,const Change& step)const{
        if(submit(*this,l,s,step))return true;
        log("Part input validation or readback failed");
        channels(l);
        return false;
    }
    float axis(uint32_t name)const{
        return n.try_call<float>(vise::natives::PAD::GET_CONTROL_NORMAL,0,name)
            .value_or(std::numeric_limits<float>::quiet_NaN());
    }
    bool hookDown(const NativePrompt& prompt){
        return prompt.pressed(n)||down(action::hook)||
            n.call<float>(vise::natives::PAD::GET_CONTROL_UNBOUND_NORMAL,0,action::hook)>.5f;
    }
    bool down(uint32_t name)const{
        return n.call<bool>(vise::natives::PAD::IS_CONTROL_PRESSED,0,name);
    }
};
Game game{};
Controller<Game> control{};
namespace sleepLink {
using Job=handoff::Job;
using Attach=void(const Job*);
Attach* attach{};
vise_handle_t id{};
handoff::Book book;
std::atomic<Ptr> image{};
std::atomic<uint64_t> preserved{},missed{};
constexpr Ptr rva=0x0388a040;
constexpr uint8_t start[]{0x48,0x81,0xec,0xb8,0,0,0,0x48,0x8b,0x41,8,0x48,0x8d,0x54,0x24,0x20};
bool compatible(Ptr base){
    // Producer packs car, truck and two sockets. Consumer builds a
    // native parent link. Both layouts must agree with the job above.
    constexpr uint8_t sockets[]{0xe8,0xa3,0x20,0x2a,0xfe,0x84,0xc0,0x0f,0x84,0x4d,5,0,0};
    constexpr uint8_t queue[]{0x4c,0x89,0xbc,0x24,0x30,1,0,0,0x48,0x89,0xb4,0x24,0x38,1,0,0,
        0xc5,0xf8,0x29,0x84,0x24,0x40,1,0,0,0x48,0x89,0x44,0x24,0x30,0x48,0x8d,5,0x47,1,0,0};
    constexpr uint8_t packet[]{0xc5,0xf8,0x28,0x41,0x30,0xc5,0xf8,0x29,0x42,0x20,0xc5,0xf8,0x28,0x41,0x40,
        0xc5,0xf8,0x29,0x42,0x30,0xc5,0xf8,0x28,0x41,0x10,0xc5,0xf8,0x29,0x42,0x40,0xc5,0xf8,0x28,0x41,0x20,
        0xc5,0xf8,0x29,0x42,0x50,0xc5,0xf8,0x29,0x4a,0x70,0xc7,0x42,0x60,2,0,0,0,0x48,0x8b,9,0xe8,0x63,0x50,0x25,0xfd};
    return !std::memcmp(reinterpret_cast<void*>(base+0x3889a58),sockets,sizeof(sockets))&&
           !std::memcmp(reinterpret_cast<void*>(base+0x3889ed4),queue,sizeof(queue))&&
           !std::memcmp(reinterpret_cast<void*>(base+0x388a091),packet,sizeof(packet));
}
bool prepare(const Job* source,Job& copy){
    const Ptr base=image.load();
    if(!base||!source)return false;
    handoff::Record record{};
    if(!book.lookup(source->truck,source->car,record))return false;
    const auto& key=record.pair;
    const uint64_t ids=(uint64_t(key.truckId)<<32)|key.carId;
    __try{
        const auto component=reinterpret_cast<StrapPins::Component>(base+StrapPins::transportRva)(key.truckId);
        if(!key.owns(component))return false;
        const auto current=handoff::relative(handoff::vehicle(key.truck),handoff::vehicle(key.car));
        copy=*source;
        if(!record.adjust(copy,current)){missed.store(ids);return false;}
        preserved.store(ids);
        return true;
    }__except(guard(GetExceptionCode())){missed.store(ids);return false;}
}
void dispatch(const Job* job){
    alignas(16) Job copy{};
    // Forward exactly once. Never modify a shared task, the car, or its
    // physics state. No native invocations or UI work on the worker.
    attach(prepare(job,copy)?&copy:job);
}
void report(){
    for(auto* event:{&preserved,&missed}){
        const auto ids=event->exchange(0);
        if(!ids)continue;
        char line[150];
        std::snprintf(line,sizeof(line),"Carrier handoff %s, truck=%08x car=%08x",
            event==&preserved?"using deck contact":"left unchanged after validation",uint32_t(ids>>32),uint32_t(ids));
        game.log(line);
    }
}
} // namespace sleepLink
StrapPins straps{};
bool strapsReady{},strapFault{};
int strapWait{};
void updateStraps(bool home=false){
    if(!control.loaded()||!control.active()){
        straps={};strapWait=0;return;
    }
    if(!strapsReady||strapFault||control.lostTime>0||!game.exists(control.load)||
       !game.exists(control.truck)||!game.isCarrier(control.truck))return;
    Layout l{};
    if(game.resolve(control.truck,l,control.identity)||!l.same(control.rig))return;
    const auto t=game.rawVehicle(control.truck),c=game.rawVehicle(control.load);
    const auto frame=StrapPins::surface(l.mat);
    if(!home&&vise_handle_valid(sleepLink::id)&&heap(t)&&heap(c)&&u32(t+0x9c)==control.identity){
        const handoff::Pair key{t,c,control.identity,u32(c+0x9c),l.body};
        const auto pose=handoff::relative(handoff::vehicle(t),handoff::vehicle(c));
        sleepLink::book.remember(key,l.anchor,frame,pose);
    }
    const bool before=straps.active();
    if(straps.sync(game.base,t,c,frame,home||control.stowed(),l.body,l.anchor)){
        if(!before||strapWait>=90)game.log("Four native strap pins verified on the live deck");
        strapWait=0;
    }else if(strapWait<90&&++strapWait==90)game.log("Waiting for four matching native strap endpoints");
}
void strapTick(bool home=false){
    __try{updateStraps(home);}
    __except(guard(GetExceptionCode())){strapFault=true;game.log("Strap adjustment disabled after record change");}
}
InputFilter pad{};
SeatGate seatGate{};
vise_handle_t tickId{};
Prompts prompts{};
float retry{},hintTimer{};
bool hinted{};
Tag litTruck{};
int lightFirst{-1};
V lightAnchor{};
Body lightBody{Body::None};
uint32_t litId{};
float signalCheck{};
hydraulics::Output pump{};
void pumpTick(const BedMotion& motion){
    if(pump.failed||(!motion.serial&&!pump.owner))return;
    if(pump.gain<0)pump.gain=hydraulics::volume();
    if(pump.gain==0)return;
    if(!hydraulics::foreground()||!game.n.ready()||game.api.is_menu_open()||
       !litTruck.valid()||!litId||(pump.owner&&pump.owner!=litId)||
       (game.n.call<int>(M::_GET_PAUSE_STATE_FLAGS)&3)){
        pump.quiet();return;
    }
    hydraulics::Mix mix{};
    if(motion.serial){
        if(motion.serial!=litId){pump.quiet();return;}
        const auto camera=game.n.try_call<Vec>(vise::natives::CAMERA::GET_GAMEPLAY_CAM_COORD);
        const auto angles=game.n.try_call<Vec>(vise::natives::CAMERA::GET_GAMEPLAY_CAM_ROT,2);
        const V at=game.offset(litTruck,motion.source);
        const V delta=camera?at-xyz(*camera):V{};
        mix=hydraulics::perspective(motion,delta,angles?angles->z:0.f,pump.gain);
        if(!mix.pitch){pump.quiet();return;}
    }
    const bool starting=!pump.engine;
    if(!pump.update(motion.serial,mix)){
        pump.close();pump.failed=true;
        game.log("Hydraulic sound unavailable. Bed controls remain active");
    }else if(starting)game.log("Hydraulic pump audio ready");
}
void lightTick(float seconds){
    if(!litTruck.valid()){if(game.routes.manager)game.restoreLights();return;}
    const Body activeBody=game.body(litTruck);
    if(!carrier(activeBody)||game.serial(litTruck)!=litId){
        game.restoreLights();litTruck={};lightFirst=-1;return;
    }
    signalCheck-=seconds;
    if(lightFirst<0||lightBody!=activeBody||signalCheck<=0||(game.routedTruck.valid()&&game.routedTruck!=litTruck)){
        Layout l{};
        if(game.resolve(litTruck,l,litId)||l.body!=activeBody){game.restoreLights();lightFirst=-1;return;}
        lightFirst=l.first;lightAnchor=l.anchor;lightBody=l.body;
        signalCheck=.45f;game.indicators(litTruck,litId);
    }
    game.lamps(litTruck,lightFirst,activeBody,lightAnchor);
}
// Driving two trucks with the very same equipment must not transfer a
// load, a pending tap or a controller channel between them.
struct FittedTruck{
    Tag truck{};
    uint32_t serial{};
    Body body{};
    bool operator==(const FittedTruck&)const=default;
};
struct Parked{
    FittedTruck key{};
    Controller<Game> bed{};
    StrapPins pins{};
};
FittedTruck selected{};
std::vector<Parked> parkedTrucks;
void selectTruck(FittedTruck next){
    if(!next.truck.valid()||!next.serial||!carrier(next.body)||selected==next)return;
    control.cancelInput();control.brakeFor(game,false);
    // Keep an operated truck available for pickup after switching cabs.
    if(selected.truck.valid()&&selected.truck!=next.truck&&game.exists(selected.truck))
        parkedTrucks.push_back({selected,control,straps});
    else if(selected.serial)sleepLink::book.drop(selected.serial);
    control={};straps={};strapWait=0;
    for(size_t i=parkedTrucks.size();i>0;--i){
        auto& old=parkedTrucks[i-1];
        if(old.key==next){
            control=old.bed;straps=old.pins;
        }else if(old.key.truck!=next.truck&&game.exists(old.key.truck))continue;
        else sleepLink::book.drop(old.key.serial);
        if(i!=parkedTrucks.size())old=parkedTrucks.back();
        parkedTrucks.pop_back();
    }
    selected=next;control.cancelInput();hinted=false;retry=0;
    litTruck={};lightFirst=-1;lightBody=Body::None;signalCheck=0;
    prompts.clear(game.n);pad={};pad.blocked=true;
}
// Compare the occupied car with the real deck markers. Use each truck's
// own frame, even when two identical beds are parked beside each other.
template<class G>
FittedTruck loadingTarget(G& g,Tag car,const FittedTruck& current,const std::vector<Parked>& parked){
    const V at=g.location(car);
    if(!at.ok())return {};
    FittedTruck found{};
    float best=1.e6f;
    auto consider=[&](const FittedTruck& key){
        if(!carrier(key.body)||!key.serial||key.truck==car||!g.exists(key.truck)||
           !closeTo(at,g.location(key.truck),18.f)||g.serial(key.truck)!=key.serial)return;
        Layout l{};
        if(g.resolve(key.truck,l,key.serial)||l.body!=key.body)return;
        const auto frame=g.basis(key.truck);
        const auto surface=StrapPins::surface(l.mat);
        if(!frame.ok()||!surface.ok())return;
        const V p=surface.local(frame.local(at));
        if(!overDeck(p+geometry(key.body).marker,key.body))return;
        Tag occupant{};
        if(!g.slot(key.truck,occupant)||(occupant.valid()&&occupant!=car))return;
        const float score=occupant==car?-1.f:p.dot(p);
        if(score<best){best=score;found=key;}
    };
    consider(current);
    for(const auto& old:parked)consider(old.key);
    return found;
}
void hint(float dt,bool open){
    hintTimer-=dt;
    if(!open&&!hinted&&hintTimer>0)return;
    hintTimer=.65f;
    bool visible=false;
    if(!open){
        const auto ped=game.player();
        if(game.exists(ped)){
            const auto v=game.driven(ped);
            const auto b=game.body(v);
            const auto id=carrier(b)&&game.driver(v,ped)?game.serial(v):0u;
            if(id){
                selectTruck({v,id,b});
                if(litTruck!=v||litId!=id)lightFirst=-1;
                litTruck=v;litId=id;visible=!control.active()&&game.still(v);
            }else{
                if(litTruck.valid()&&(!game.exists(litTruck)||(game.location(ped)-game.location(litTruck)).length()>40.f))
                    litTruck={};
                if(b==Body::None&&v.valid()&&!parkedTrucks.empty()&&game.driver(v,ped)){
                    hintTimer=.09f;
                    const auto on=loadingTarget(game,v,selected,parkedTrucks);
                    if(on.truck.valid()&&on!=selected){
                        selectTruck(on);
                        litTruck=on.truck;litId=on.serial;
                        char line[116];
                        std::snprintf(line,sizeof(line),"Hook follows player car onto parked carrier %08x",on.serial);
                        game.log(line);
                    }
                }
            }
            if(!control.active()&&b==Body::None&&litTruck.valid()&&v.valid()&&v!=litTruck&&
               game.exists(litTruck)&&game.serial(litTruck)==litId)
                control.noticeHome(game,litTruck,v,ped);
        }
    }
    if(visible!=hinted){
        if(visible){
            char msg[100];
            std::snprintf(msg,sizeof(msg),"Fitted carrier part=%08x, vehicle=%08x",
                spec(selected.body).root,selected.serial);
            game.log(msg);
        }
        hinted=visible;
    }
}
// The base game shares Quick Select between the vehicle/radio menu and
// the weapon wheel. Read only the visibility flags on this verified build.
// Never inject, time, remap or suppress the player's D-pad or bumper.
bool quickSelectVisible(Ptr manager,Ptr expectedState){
    if(!heap(manager))return false;
    const auto entries=ptr(manager+32);
    int low=0,high=us(manager+40);
    if(!heap(entries)||high<1||high>4096)return false;
    while(low<high){
        const int mid=(low+high)/2;
        const Ptr at=entries+16ull*mid;
        const auto key=u32(at);
        if(key<0x2c790e9cu){low=mid+1;continue;}
        if(key>0x2c790e9cu){high=mid;continue;}
        const Ptr pane=ptr(at+8);
        if(!heap(pane))return false;
        const Ptr table=ptr(pane);
        if(!heap(table)||ptr(table+40)!=expectedState)return false;
        const auto flags=u32(pane+52);
        return get<uint8_t>(pane+58)==2&&us(pane+56)==0&&((flags&2)||!(flags&1));
    }
    return false;
}
bool wheelVisible(Ptr image){
    __try{return quickSelectVisible(ptr(image+0x999abd8),image+0x4df8430);}
    __except(guard(GetExceptionCode())){return false;}
}
void run(double dt,BedMotion& motion){
    sleepLink::report();
    if(!game.n.ready()){control.cancelInput();return;}
    const auto seconds=std::clamp(static_cast<float>(dt),0.f,.06f);
    const bool menu=game.api.is_menu_open();
    hint(seconds,menu);
    if(control.active()){
        litTruck=control.truck;litId=control.identity;lightFirst=control.pin-deckJoint;
        lightBody=control.rig.body;lightAnchor=control.rig.anchor;
    }
    // The carrier can be present while the minigame still owns the stick.
    // Keep tracking the truck independently of input and prompt permissions.
    const auto seat=menu||(!control.active()&&!hinted)||wheelVisible(game.base)?InputSeat::None:
        seatGate.poll(game,litTruck,control.candidate,seconds);
    const bool driving=seat==InputSeat::Truck;
    const bool idle=seat==InputSeat::None;
    if(pump.owner&&!driving&&control.active())pump.quiet();
    if(idle){
        // Drop both actions immediately, even if the driver seat still matches.
        prompts.clear(game.n);retry=0;
    }
    auto c=pad.read(game,seconds,idle,driving);
    if(!c.suspend&&control.cargoHint&&prompts.car.command==Command::Hook&&prompts.car.valid(game.n)){
        c.hookVisible=true;c.hookDown=game.hookDown(prompts.car);
        if(c.hookDown)c.arm=0;
    }
    lightTick(seconds);
    if(!control.active()){
        if(!driving||c.arm<=0||retry>0){
            if(c.arm<=0){retry=0;control.channelWarning=false;}
            else retry-=seconds;
            prompts.update(game,driving&&!c.suspend&&hinted?ArmHint::Lower:ArmHint::None,false,seconds);
            return;
        }
        retry=.55f;
    }
    const uint32_t previous=control.loaded()?control.identity:0;
    control.step(game,seconds,c,&motion);
    if(previous&&(!control.loaded()||control.identity!=previous))sleepLink::book.drop(previous);
    strapTick();
    if(control.active())hinted=false;
    const auto arm=(!control.active()&&hinted)?ArmHint::Lower:control.armHint;
    prompts.update(game,driving&&!c.suspend?arm:ArmHint::None,!c.suspend&&control.cargoHint,seconds);
}
int guard(DWORD code){
    return (code==EXCEPTION_ACCESS_VIOLATION||code==EXCEPTION_IN_PAGE_ERROR)?
        EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH;
}
void VISE_CALL onTick(void*,double dt){
    if(game.faulted)return;
    BedMotion motion{};
    __try{run(dt,motion);}
    __except(guard(GetExceptionCode())){
        game.faulted=true;
        pump.quiet();
        __try{game.restoreLights();}__except(guard(GetExceptionCode())){}
        __try {
            prompts.clear(game.n);
            if(control.brake&&game.exists(control.truck))game.park(control.truck,false);
        } __except(guard(GetExceptionCode())){}
        game.note("Carrier disabled after a layout fault. See vise.log");
        return;
    }
    __try{pumpTick(motion);}
    __except(guard(GetExceptionCode())){
        pump.failed=true;
        game.log("Hydraulic audio disabled after an audio fault");
    }
}
bool matches(Ptr image){
    constexpr uint8_t a[]={0x56,0x48,0x83,0xec,0x20,0xe8,0x76,0x22,0x70,0xff,0x48,0x85,0xc0,0x74,0x1e,0x48};
    constexpr uint8_t b[]={0x56,0x48,0x83,0xec,0x20,0x0f,0xb6,0x41,0x30,0x48,0x89,0xce,0x24,0xfe,0x3c,0x02};
    constexpr uint8_t c[]={0x48,0x83,0xec,0x58,0x8a,0x84,0x24,0x80,0,0,0,0x4c,0x8d,0x54,0x24,0x40};
    constexpr uint8_t d[]={0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x4c,0x8b,0x81,0xd8,1,0,0,0x31,0xc0};
    constexpr uint8_t lampSig[]={0x89,0xc8,0x25,0,0,0x3e,0,0x3d,0,0,4,0,0x75,0x3a,0x81,0xe1};
    __try{
        return !std::memcmp(reinterpret_cast<void*>(image+lampOf),lampSig,sizeof(lampSig))&&
               !std::memcmp(reinterpret_cast<void*>(image+moveParts),c,sizeof(c))&&
               !std::memcmp(reinterpret_cast<void*>(image+forgetPart),d,sizeof(d))&&
               !std::memcmp(reinterpret_cast<void*>(image+vehicleResolver),a,sizeof(a))&&
               !std::memcmp(reinterpret_cast<void*>(image+fragmentOf),b,sizeof(b));
    } __except(guard(GetExceptionCode())) {return false;}
}
bool carrierCode(Ptr image){
    // Check both callers and the downstream alignment decisions in addition
    // to the entry signatures that VISE checks before installing callbacks.
    constexpr uint8_t sensor[]{0x42,0x80,0x7c,0x2d,0x38,1,0x0f,0x85,0xda,0xfe,0xff,0xff};
    constexpr uint8_t contact[]{0x44,0x0f,0xb6,0x40,0x39,0x48,0x8b,0x54,0x24,0x70,0x48,0x89,0xd9,0x45,0x89,0xf9,0xc6,0x44,0x24,0x20,1,0xe8,0xcc,0x90,0x77,0};
    constexpr uint8_t wrapper[]{0x48,0x89,0xf9,0x48,0x89,0xc2,0x41,0xb8,1,0,0,0,0x41,0x89,0xf1,0xc6,0x44,0x24,0x20,0,0xe8,0x83,0xeb,6,0xfd};
    constexpr uint8_t forced[]{0x42,0x80,0xbc,0x2e,0x90,0,0,0,0,0x75,0x4f,0x41,0xf6,0x84,0x24,0x29,2,0,0,2,0x75,0x44};
    constexpr uint8_t origin[]{0x41,0x80,0xbe,0xb5,0,0,0,0,0x75,0x6e};
    __try{
        return !std::memcmp(reinterpret_cast<void*>(image+0x13b2917),sensor,sizeof(sensor))&&
               !std::memcmp(reinterpret_cast<void*>(image+0x13b2bda),contact,sizeof(contact))&&
               !std::memcmp(reinterpret_cast<void*>(image+0x4abd124),wrapper,sizeof(wrapper))&&
               !std::memcmp(reinterpret_cast<void*>(image+0x38876a2),forced,sizeof(forced))&&
               !std::memcmp(reinterpret_cast<void*>(image+0x57c30a7),origin,sizeof(origin));
    }__except(guard(GetExceptionCode())){return false;}
}
void releaseEquipment(){
    if(control.active()){
        strapTick(true);
        __try{control.safeStop(game,"Carrier unloaded");}__except(guard(GetExceptionCode())){}
    }
}
void shutdown(){
    __try{game.restoreLights();}__except(guard(GetExceptionCode())){}
    if(game.faulted)return;
    releaseEquipment();
    for(auto& saved:parkedTrucks){
        control=saved.bed;straps=saved.pins;
        releaseEquipment();
    }
}
} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host,vise_plugin_info_v1* info){
    const vise::Host api(host);
    if(auto status=api.check();status!=VISE_OK)return status;
    if(game.api)return VISE_ERR_ALREADY_REGISTERED;
    if(!api.has_capability("script_tick")||!api.has_natives())return VISE_ERR_NOT_SUPPORTED;
    vise_target_image_info_v1 image{};
    // Vodka Native adds 24 KiB to SizeOfImage. Both layouts use the same checked RVAs.
    constexpr uint64_t legacySize=184995840, nativeSize=185020416;
    if(api.target_image(&image)!=VISE_OK || image.coff_timestamp!=0x6AF783D4||
        (image.image_size!=legacySize&&image.image_size!=nativeSize)||
        !image.base_address||!matches(image.base_address)){
        api.log(VISE_LOG_ERROR,"RubbleRollback | unsupported game image, refusing to start");
        return VISE_ERR_NOT_SUPPORTED;
    }
    if(auto status=vise::fill_info(info,"RubbleRollback","0.9.5","BJ-Hawk");status!=VISE_OK)return status;
    game.api=api;game.n.bind(api);game.base=image.base_address;
    if(auto status=api.register_tick(&onTick,nullptr,&tickId);status!=VISE_OK){
        game=Game{};return status;
    }
    if(!carrierCode(game.base)||
       api.register_hook(pickup::putRva,&pickup::dispatch,&pickup::putCar,&putId,pickup::putStart)!=VISE_OK||
       !game.canHook()){
        game.log("0.9.5 | Hook unavailable. Carrier code or callback mismatch. Manual bed remains available");
    }else game.log("0.9.5 ready on 1.0.2.1 | rollback carriers | auto Hook, tap fallback, native Unhook");
    strapsReady=StrapPins::compatible(game.base);
    if(!strapsReady)game.log("Strap code signature mismatch. Leaving native pins untouched");
    if(strapsReady&&sleepLink::compatible(game.base)&&
       api.register_hook(sleepLink::rva,&sleepLink::dispatch,&sleepLink::attach,&sleepLink::id,sleepLink::start)==VISE_OK&&
       sleepLink::attach&&vise_handle_valid(sleepLink::id)){
        sleepLink::image.store(game.base);
        game.log("Carrier handoff ready | retaining deck position and orientation");
    }else game.log("Carrier handoff unavailable. Native parked placement unchanged");
    return VISE_OK;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host){
    if(!game.api||game.api.get()!=host)return;
    if(vise_handle_valid(tickId))game.api.unregister_tick(tickId);
    pump.close();
    sleepLink::image.store(0);
    if(vise_handle_valid(sleepLink::id))game.api.unregister_hook(sleepLink::id);
    sleepLink::id={};sleepLink::book.clear();
    sleepLink::preserved.store(0);sleepLink::missed.store(0);
    if(vise_handle_valid(putId))game.api.unregister_hook(putId);
    // VISE keeps the originals callable. A worker already in a callback
    // may still need one after unregister_hook returns.
    putId={};pickup::request={};
    // The host may shut down on a worker. Active prompts are normally
    // deleted on the last in-context tick as the player leaves or pauses.
    __try{prompts.clear(game.n);}__except(guard(GetExceptionCode())){}
    shutdown();
    straps={};strapsReady=strapFault=false;strapWait=0;
    parkedTrucks.clear();selected={};lightBody=Body::None;lightAnchor={};
    signalCheck=0;litTruck={};lightFirst=-1;litId=0;
    game=Game{};control={};tickId={};prompts={};pad={};seatGate={};retry=hintTimer=0;hinted=false;
}
