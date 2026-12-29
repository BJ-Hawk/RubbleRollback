// Standalone test of the actual plugin callbacks against a mock VISE host.
#include "../src/plugin.cpp"
#include "replay_synthetic.hpp"
#include <cassert>
#include <vector>
#include <thread>
using namespace replay;
static std::vector<uint32_t> activeLights;
struct Light{V pos;uint32_t r,g,b;float range,power;};
static std::vector<Light> lights;
static float speed{},roadHeight{},probeY{};
static int samples{};
static bool button{},seatReported{true},inside{};
static bool ignition{},gettingIn{},stealing{};
static uint64_t unavailable{};
static int padQueries{};
static int nativeAttempts{},stockResult{};
static Ptr manualCar=0x440000,manualTruck=0x220000;
static bool actionButton{},analog{},seenStandardHook{};
static uint32_t truckBody{};
static bool allowInvoke=true;
static Tag slotVehicle{};
struct Outcome {
    Ptr t{},c{};
    uint32_t force{};
    int idx{};
    bool contact{};
    bool operator==(const Outcome&)const=default;
};
static Outcome outcome{};
static int original(Ptr t,Ptr c,uint32_t align,int slot,bool contact){
    ++nativeAttempts;outcome={t,c,align,slot,contact};return stockResult;
}
static void checkContact(){
    pickup::putCar=&original;
    Tag car{2,22},truck{1,11},loaded{};
    assert(game.slot(truck,loaded)&&!loaded.valid());
    slotVehicle=car;assert(game.slot(truck,loaded)&&loaded==car);
    const auto t=manualTruck,c=manualCar;
    assert(!pickup::request.truck);
    pickup::dispatch(t,c,1,0,false);
    assert((outcome==Outcome{t,c,1,0,false}));
    pickup::request={t,c};
    std::thread concurrent([=]{
        assert(!pickup::request.truck);
        pickup::dispatch(t,c,1,0,false);
        assert((outcome==Outcome{t,c,1,0,false}));
    });
    concurrent.join();
    assert(pickup::request.truck==t&&!pickup::request.seen);
    for(auto value:{Outcome{t+8,c,1,0,false},Outcome{t,c+8,1,0,false},
                    Outcome{t,c,1,1,false},Outcome{t,c,0,0,true}}){
        pickup::dispatch(value.t,value.c,value.force,value.idx,value.contact);
        assert(outcome==value&&!pickup::request.seen);
    }
    pickup::request={};
    int code=-1;
    assert(requestHook(game.n,car,truck,c,t,code)&&code==0);
    assert((outcome==Outcome{t,c,0,0,true})&&!pickup::request.truck);
    stockResult=8;assert(!requestHook(game.n,car,truck,c,t,code)&&code==8);
    allowInvoke=false;assert(!requestHook(game.n,car,truck,c,t,code)&&!pickup::request.truck);
    pickup::putCar=nullptr;
    assert(!requestHook(game.n,car,truck,c,t,code));
}
static void testPose(Body b,int first,V anchor){
    Fixture f;
    f.equip(b,first,anchor);
    Layout l{};assert(!l.find(f.frag,b));
    Saved saved{};assert(!saved.capture(l));
    assert(l.first==first&&closeTo(l.anchor,anchor,.0001f));
    const auto target=standardReach(b,l.anchor);
    samples=0;roadHeight=5+anchor.z+geometry(b).roadZ;probeY=10+anchor.y+geometry(b).sampleY;
    Pose measured{0,0,b,l.anchor};
    assert(game.ground(Tag{1},measured,l)&&samples==3);
    assert(closeTo(measured.slider(),target.slider(),.0001f)&&measured.travel>2);
    const std::array<int,11> fixed=b==Body::ShortCarrier?std::array<int,11>{1,22,24,26,27,39,41,44,46,48,49}:
        b==Body::MediumCarrier?std::array<int,11>{5,22,24,26,27,39,41,43,45,48,49}:
        std::array<int,11>{5,21,23,25,26,38,40,42,44,46,47};
    for(int frame=0;frame<3;++frame){
        f.frame();l={};assert(!l.find(f.frag,b));
        for(auto j:fixed)put(l.local(j),get<PartPose>(l.def(j)));
    }
    for(int i=0;i<=660;++i){
        f.frame();l={};assert(!l.find(f.frag,b));
        const auto p=sample(target,float(i<=330?i:660-i)/330);
        Change change{};assert(change.calculate(saved,p)&&change.inputs.size()==1);
        assert(submit(f,l,saved,change));
        for(auto j:fixed)assert(!std::memcmp(reinterpret_cast<void*>(l.local(j)),reinterpret_cast<void*>(l.def(j)),48));
        if(i==330){
            // Simulate a stale render buffer returning the home transform.
            put(l.model(6),Joint{Q{},anchor+geometry(b).origin});
            const Basis deck=game.deck(Tag{1},l,p);
            assert(closeTo(deck.origin,V{20,10,5}+p.slider(),.001f));
            assert(closeTo(deck.fwd,p.turn({0,1,0}),.001f));
        }
    }
}
static void testRouting(){
    alignas(16) unsigned char storage[0x1800]{};
    const Ptr v=reinterpret_cast<Ptr>(storage),m=v+256,rows=m+256,defs=rows+256,lists=defs+640;
    const uint32_t id=0x40015;
    put(v+0x9c,id);put(m+8,v);put(m+0x68,28u);put(m+0x6c,3u);put(m+0x70,rows);
    const uint32_t ids[]{0x5923cf00,0xe2a609c8,0x5dcd9030,0x11b560e2};
    const uint32_t names[]{0xed2acc8f,0x06b84fd2,0xdf57adc1,0x0785fe1d};
    for(int i=0;i<4;i++){
        Ptr def=defs+160ull*i,list=lists+240ull*i;
        put(def,v+32);put(def+8,ids[i]);put(def+16,i%2?0xf9c8d7fcu:0xe91d4563u);
        put(def+144,i<2?10u:6u);put(def+148,i<2?10u:6u);put(def+152,list);
        put(list,i%2?0x7a48b711u:0xcad607eau);put(list+48,names[i]);
    }
    for(int i=0;i<3;i++){
        const int bit=i==2?8:15-i;
        Ptr r=rows+40ull*i;
        put(r,Ptr(1)<<bit);put(r+8,defs+320+160ull*i);put(r+36,uint8_t(bit));
    }
    unsigned char untouched[120];std::memcpy(untouched,reinterpret_cast<void*>(rows),120);
    LampRouting a{};
    assert(a.install(v,id,m)&&a.routed(v,id,m));
    assert(ptr(rows+8)==defs&&ptr(rows+48)==defs+160);
    assert(!std::memcmp(untouched+80,reinterpret_cast<void*>(rows+80),40));
    assert(ptr(rows)==0x8000&&ptr(rows+40)==0x4000);
    a.restore(v,id,m);assert(!std::memcmp(untouched,reinterpret_cast<void*>(rows),120));
    put(lists+240+48,names[3]);assert(!a.install(v,id,m));
    assert(!std::memcmp(untouched,reinterpret_cast<void*>(rows),120));
    put(lists+240+48,names[1]);put(rows+40,Ptr(0x8000));
    assert(!a.install(v,id,m));put(rows+40,Ptr(0x4000));
    assert(!a.install(v,id+1,m));assert(a.install(v,id,m));
    put(rows+8,defs+640);a.restore(v,id,m);
    assert(ptr(rows+8)==defs+640&&ptr(rows+48)==defs+480);
    put(rows+8,defs+320);assert(a.install(v,id,m));put(v+0x9c,id+1);
    a.restore(v,id,m);assert(ptr(rows+8)==defs&&ptr(rows+48)==defs+160);
}
static unsigned made{},removed{},keysLive{},timed{},standard{},labels{},lastAction{};
static bool liveIds[32]{};
static vise_status_t VISE_CALL addText(void* ctx,const char* s,uint32_t* label){
    assert(ctx&&s&&*s);
    assert(!std::strcmp(s,"Lower bed")||!std::strcmp(s,"Move bed")||
           !std::strcmp(s,"Raise bed")||!std::strcmp(s,"Hook"));
    if(!std::strcmp(s,"Hook"))seenStandardHook=true;
    ++keysLive;*label=71+keysLive;return VISE_OK;
}
static vise_status_t VISE_CALL dropText(void* ctx,uint32_t label){
    assert(ctx&&label>=72&&keysLive);--keysLive;return VISE_OK;
}
static void checkQuickSelect(){
    alignas(16) unsigned char fixture[512]{};
    const Ptr mgr=reinterpret_cast<Ptr>(fixture);
    const Ptr rows=mgr+64,pane=mgr+160,table=mgr+256,state=mgr+400;
    put(mgr+32,rows);put(mgr+40,uint16_t(4));
    put(rows,0x01c46ad2u);put(rows+16,0x2c790e9cu);put(rows+32,0x4ce02008u);put(rows+48,0xbaab6434u);
    put(rows+24,pane);put(pane,table);put(table+40,state);
    put(pane+58,uint8_t(2));put(pane+52,1u);
    assert(!quickSelectVisible(mgr,state));
    put(pane+52,3u);assert(quickSelectVisible(mgr,state));
    put(pane+56,uint16_t(1));assert(!quickSelectVisible(mgr,state));
    put(pane+56,uint16_t(0));put(pane+58,uint8_t(1));assert(!quickSelectVisible(mgr,state));
    put(pane+58,uint8_t(2));put(pane+52,0u);assert(quickSelectVisible(mgr,state));
    assert(!quickSelectVisible(mgr,state+1));
    put(mgr+40,uint16_t(4097));assert(!quickSelectVisible(mgr,state));
    put(mgr+40,uint16_t(1));assert(!quickSelectVisible(mgr,state));
    assert(!quickSelectVisible(0,state));
}
static void checkPrompts(){
    Prompts panel{};
    panel.ui.ctx=&panel;panel.ui.text_key=&addText;panel.ui.text_key_release=&dropText;
    auto sync=[&](ArmHint a,bool t){panel.update(game,a,t,.015f);};
    sync(ArmHint::Lower,false);
    assert(lastAction==action::arm&&standard==1&&made==1&&keysLive==1);
    for(int i=0;i<200;++i)sync(ArmHint::Lower,false);
    assert(made==1);
    sync(ArmHint::Move,false);sync(ArmHint::Raise,false);
    sync(ArmHint::None,true);
    assert(keysLive==1&&lastAction==0x5d1bfa76u&&timed==0&&standard==4&&seenStandardHook);
    button=true;assert(game.hookDown(panel.car));button=false;
    actionButton=true;assert(game.hookDown(panel.car));actionButton=false;
    analog=true;assert(game.hookDown(panel.car));analog=false;assert(!game.hookDown(panel.car));
    sync(ArmHint::None,false);assert(!keysLive);
    sync(ArmHint::Move,true);assert(!timed&&keysLive==2);
    sync(ArmHint::Raise,false);assert(lastAction==action::arm&&keysLive==1&&!timed);
    panel.clear(game.n);assert(!keysLive&&removed==made&&labels==made);
}
static vise_status_t VISE_CALL native(void*,uint64_t id,vise_native_ctx_v1* ctx){
    auto arg=[&](unsigned slot){assert(ctx->arg_count>slot);return uint32_t(ctx->args[slot]);};
    auto vec=[&](unsigned slot){V v{};std::memcpy(&v,&ctx->args[slot],12);return v;};
    auto send=[&](V v){std::memcpy(&ctx->returns[0],&v,12);ctx->return_count=2;};
    assert(id!=E::GET_ENTITY_MODEL);
    if(id==unavailable)return VISE_ERR_UNAVAILABLE;
    if(id==A::PLAYER_PED_ID||id==C::GET_PED_IN_VEHICLE_SEAT||id==P::GET_VEHICLE_PED_IS_USING){
        ctx->returns[0]=id==P::GET_VEHICLE_PED_IS_USING?1:3;
        ctx->returns[1]=0;ctx->return_count=2;
    }else if(id==C::GET_IS_VEHICLE_ENGINE_RUNNING){
        assert(ctx->arg_count==2&&arg(0)==1);
        ctx->returns[0]=ignition;ctx->return_count=1;
    }else if(id==P::IS_PED_GETTING_INTO_A_VEHICLE){
        assert(ctx->arg_count==2&&arg(0)==3);
        ctx->returns[0]=gettingIn;ctx->return_count=1;
    }else if(id==P::_IS_PED_STEALING_VEHICLE){
        assert(ctx->arg_count==4&&arg(0)==3&&arg(2)==1);
        ctx->returns[0]=stealing;ctx->return_count=1;
    }else if(id==E::DOES_ENTITY_EXIST||id==C::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE){
        assert(arg(0)>0);
        if(id==C::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE)assert(arg(2)==slotId);
        ctx->returns[0]=id==E::DOES_ENTITY_EXIST?1:truckBody;
        ctx->return_count=1;
    }else if(id==M::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD){
        assert(ctx->arg_count==4&&std::abs(vec(0).y-probeY)<.0001f);
        *reinterpret_cast<float*>(ctx->args[2])=roadHeight;
        reinterpret_cast<float*>(ctx->args[3])[2]=1.f;
        ++samples;ctx->returns[0]=1;ctx->return_count=1;
    }else if(id==C::_GET_LIGHTS_STATE){
        ctx->returns[0]=std::find(activeLights.begin(),activeLights.end(),arg(2))!=activeLights.end();ctx->return_count=1;
    }else if(id==E::GET_ENTITY_SPEED_VECTOR){send({0,speed,0});}
    else if(id==E::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS){send(vec(2)+V{20,10,5});}
    else if(id==vise::natives::GRAPHICS::DRAW_LIGHT_WITH_RANGE){
        assert(ctx->arg_count==7);
        lights.push_back({vec(0),arg(2),arg(3),arg(4),std::bit_cast<float>(arg(5)),std::bit_cast<float>(arg(6))});
    }else if(id==vise::natives::PAD::GET_CONTROL_NORMAL){
        ++padQueries;assert(arg(0)==0&&arg(1)==0x231477f0u);
        ctx->return_count=1;ctx->returns[0]=std::bit_cast<uint32_t>(.75f);
    }else if(id==vise::natives::PAD::IS_CONTROL_PRESSED){
        ++padQueries;assert(arg(0)==0&&(arg(1)==action::hook||arg(1)==action::exitVehicle));
        ctx->return_count=1;ctx->returns[0]=arg(1)==action::hook&&actionButton;
    }else if(id==vise::natives::PAD::GET_CONTROL_UNBOUND_NORMAL){
        assert(arg(0)==0&&arg(1)==action::hook);ctx->return_count=1;
        ctx->returns[0]=std::bit_cast<uint32_t>(analog?1.f:0.f);
    }else if(id==C::GET_BREAKABLE_VEHICLE_LOCK_OBJECT){
        assert(ctx->arg_count==3&&arg(0)==1&&arg(1)==11&&arg(2)==0);
        ctx->return_count=2;ctx->returns[0]=slotVehicle.lo;ctx->returns[1]=slotVehicle.hi;
    }else if(id==C::ATTACH_VEHICLE_ON_TO_TRAILER){
        assert(ctx->arg_count==5&&arg(0)==2&&arg(1)==22&&arg(2)==1&&arg(3)==11&&arg(4)==0);
        if(!allowInvoke)return VISE_ERR_UNAVAILABLE;
        pickup::dispatch(manualTruck,manualCar,1,0,false);
    }else if(id==U::_UI_PROMPT_REGISTER_BEGIN){
        assert(!ctx->arg_count&&made<31);liveIds[++made]=true;ctx->returns[0]=made;ctx->return_count=1;
    }else if(id==U::_UI_PROMPT_IS_VALID||id==U::_UI_PROMPT_IS_PRESSED){
        assert(arg(0)<32);ctx->returns[0]=id==U::_UI_PROMPT_IS_VALID?liveIds[arg(0)]:button;ctx->return_count=1;
    }else if(id==U::_UI_PROMPT_DELETE){
        assert(liveIds[arg(0)]);liveIds[arg(0)]=false;++removed;
    }else if(id==U::_UI_PROMPT_SET_TYPE){assert(arg(1)==7||arg(1)==17);}
    else if(id==U::UI_PROMPT_SET_TEXT){assert(arg(1)>=72);++labels;}
    else if(id==U::_UI_PROMPT_SET_CONTROL_ACTION){
        lastAction=arg(1);ctx->returns[0]=0;ctx->return_count=1;
    }else if(id==U::_UI_PROMPT_SET_STANDARD_MODE){assert(!arg(1));++standard;}
    else if(id==U::UI_PROMPT_SET_HOLD_MODE){timed=arg(1);}
    else if(id==U::_UI_PROMPT_SET_ENABLED||id==U::_UI_PROMPT_SET_VISIBLE){assert(liveIds[arg(0)]&&arg(1)<2);}
    else if(id==U::_UI_PROMPT_END_REGISTRATION){assert(liveIds[arg(0)]);}
    else if(id==T::IS_PED_EXITING_TRANSPORT||id==P::IS_PED_SITTING_IN_VEHICLE){
        assert(ctx->arg_count==4&&arg(0)==3&&arg(2)==1);
        ctx->returns[0]=id==P::IS_PED_SITTING_IN_VEHICLE&&seatReported;ctx->return_count=1;
    }else if(id==P::IS_PED_IN_VEHICLE){
        assert(ctx->arg_count==7&&arg(0)==3&&arg(2)==1&&!arg(4)&&!arg(5)&&!arg(6));
        ctx->returns[0]=inside;ctx->return_count=1;
    }
    else assert(false);
    return VISE_OK;
}
static void checkIgnition(){
    SeatGate gate{};
    const int before=padQueries;
    auto poll=[&](){return gate.poll(game,Tag{1},Tag{},1.f/60);};
    assert(poll()==InputSeat::None); // Cold truck with an occupied driver seat.
    ignition=gettingIn=true;assert(poll()==InputSeat::None);
    gettingIn=false;stealing=true;assert(poll()==InputSeat::None);
    stealing=false;
    for(auto missing:{C::GET_IS_VEHICLE_ENGINE_RUNNING,P::IS_PED_GETTING_INTO_A_VEHICLE,P::_IS_PED_STEALING_VEHICLE}){
        unavailable=missing;assert(poll()==InputSeat::None);
    }
    assert(padQueries==before);
    unavailable=0;assert(poll()==InputSeat::Truck);
    assert(game.axis(action::arm)==.75f);
    unavailable=vise::natives::PAD::GET_CONTROL_NORMAL;
    assert(!std::isfinite(game.axis(action::arm)));
    unavailable=0;
}
static void loadingTests(){
    constexpr Body body=Body::ShortCarrier;
    struct Lot {
        std::array<unsigned char,704> matrices{};
        V where{};
        Tag taken{};
        bool stale{};
        bool exists(Tag v){return v.lo>0&&v.lo<=3;}
        uint32_t serial(Tag v){return uint32_t(v.lo)+(stale&&v.lo==1?100:10);}
        V location(Tag v){return v.lo==3?where:V{float(v.lo-1)*3.9f,0,0};}
        Basis basis(Tag v){return {location(v)};}
        bool slot(Tag v,Tag& out){out=v.lo==1?taken:Tag{};return true;}
        const char* resolve(Tag,Layout& l,uint32_t){
            l.body=Body::ShortCarrier;l.mat=reinterpret_cast<Ptr>(matrices.data());return nullptr;
        }
    } lot;
    const FittedTruck t1{Tag{1},11,body},t2{Tag{2},12,body};
    const Tag car{3};
    const auto at=reinterpret_cast<Ptr>(lot.matrices.data())+640;
    for(float a:{0.f,.44f,1.f}){
        const auto p=sample(standardReach(body,tipperMount),a);
        const auto pin=p.point(shortBed.marker);
        put(at,V{1,0,0});put(at+16,p.turn({0,1,0}));put(at+32,p.turn({0,0,1}));put(at+48,pin);
        lot.where=pin+p.turn({0,-.2f,.53f});
        assert(loadingTarget(lot,car,t2,{{t1}})==t1);
        assert(loadingTarget(lot,car,{},{{t1},{t2}})==t1);
        lot.taken=Tag{7};assert(!loadingTarget(lot,car,t2,{{t1}}).truck.valid());
        lot.taken=car;assert(loadingTarget(lot,car,t2,{{t1}})==t1);
        lot.taken={};lot.stale=true;assert(!loadingTarget(lot,car,t2,{{t1}}).truck.valid());
        lot.stale=false;lot.where.x+=3.9f;assert(loadingTarget(lot,car,t1,{{t2}})==t2);
        lot.where.x+=15;assert(!loadingTarget(lot,car,t1,{{t2}}).truck.valid());
    }
}
static void bodyTests(){
    const Tag truck{1,1};
    for(auto item:{shortItem,mediumItem,longItem}){
        truckBody=item;assert(game.isCarrier(truck));
    }
    const FittedTruck a{Tag{9},52,Body::ShortCarrier},b{Tag{1},53,Body::ShortCarrier};
    selectTruck(a);
    control.truck=Tag{9};control.load=Tag{10};control.fraction=.65f;control.state=State::Hold;straps.truckBody=12;
    selectTruck(b);assert(!control.active()&&!straps.active());
    control.truck=Tag{1};control.state=State::Loading;control.fraction=1;straps.truckBody=15;
    // A non-carrier must never replace a selected truck or claim its controls.
    for(auto item:{0xA79AC7F1u,0xCD7864FAu,0xD546A57Au,0x39EF9A40u,0u}){
        truckBody=item;
        assert(game.body(truck)==Body::None&&!game.isCarrier(truck));
        selectTruck({Tag{3},54,game.body(truck)});
        assert(selected==b&&control.truck==b.truck&&control.fraction==1&&straps.truckBody==15);
        assert(parkedTrucks.size()==1&&parkedTrucks.front().key==a);
    }
    selectTruck(a);
    assert(control.truck==Tag{9}&&control.load==Tag{10}&&control.fraction==.65f&&straps.truckBody==12);
    selectTruck(b);
    assert(control.truck==Tag{1}&&!control.loaded()&&control.fraction==1&&straps.truckBody==15);
    selectTruck({b.truck,555,b.body});assert(!control.active()&&!straps.active());
    selectTruck({a.truck,a.serial,Body::LongCarrier});assert(!control.active()&&!straps.active());
}
int main(){
    testRouting();
    vise_host_api_v1 api{};
    api.size=sizeof(api);api.abi_major=VISE_ABI_MAJOR;api.abi_minor=VISE_ABI_MINOR;
    api.invoke_native=&native;
    api.query_capability=[](void*,vise_str_view_t,int32_t* b){*b=1;return VISE_OK;};
    game.n.bind(&api);
    testPose(Body::LongCarrier,328,mount);testPose(Body::LongCarrier,308,biffMount);
    testPose(Body::ShortCarrier,281,tipperMount);testPose(Body::ShortCarrier,293,bensonMount);
    testPose(Body::MediumCarrier,213,{0,-3.3f,.25f});
    testPose(Body::LongCarrier,151,{0,-3.8f,.14f});
    checkQuickSelect();checkPrompts();checkIgnition();bodyTests();loadingTests();
    assert(game.seated(Tag{3},Tag{1})&&!game.leaving(Tag{3},Tag{1}));
    seatReported=false;assert(!game.seated(Tag{3},Tag{1}));
    inside=true;assert(game.seated(Tag{3},Tag{1}));
    checkContact();
    auto render=[&](){lights.clear();game.lamps(Tag{1},-1,Body::LongCarrier,mount);};
    render();assert(lights.empty());
    activeLights={0xc6a2c4f2u};render();assert(lights.size()==2);
    float dim=lights[0].power;
    assert(lights[0].pos.x<19&&lights[1].pos.x>21&&lights[0].r==255&&lights[0].pos.y<4.1f);
    activeLights.push_back(0x6d5bc0dcu);render();assert(lights.size()==2&&lights[0].power>dim);
    activeLights={0xe91d4563u};render();assert(lights.empty());
    activeLights={0xf9c8d7fcu};render();assert(lights.empty());
    activeLights={0x3edd8f5cu,0xe91d4563u,0xf9c8d7fcu};render();assert(lights.empty());
    activeLights={};speed=-1;render();assert(lights.size()==2&&lights[0].b>200);
    activeLights={0x6d5bc0dcu};speed=0;lights.clear();
    game.lamps(Tag{1},-1,Body::ShortCarrier,tipperMount);
    assert(lights.size()==2&&closeTo(lights[0].pos,{19.10356f,6.04262f,5.47663f},.001f));
    lights.clear();game.lamps(Tag{1},-1,Body::None,{});assert(lights.empty());
    puts("Integration passed. Contact isolation and cross-thread forwarding, contact flags, native handles, stale deck frame, lamps, Quick Select, seats and standard Hook prompt.");
}
