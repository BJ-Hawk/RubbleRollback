#include "replay_synthetic.hpp"
#include "../src/controller.hpp"
#include <string>
using namespace replay;
struct CarID {int id{-1};bool valid()const{return id>=0;}bool operator==(CarID const&)const=default;};
constexpr CarID person{1},rig{2},cargo{3},another{4};
struct Mock {
    using H=CarID;
    Fixture fixture{};
    H current{rig},native{};
    float velocity=0,distance=1.6f,shift=-1;
    bool streaming=true,real=true,rightBed=true,road=true,brake=false,live=true,alive=true;
    bool wrongSeat=false,otherParent=false,passenger=false,query=true,ready=true,stopped=true;
    bool accept=true,delay=false,center=false,autoSent=false,acceptMotion=true;
    int writes=0,requests=0,misses=0;
    uint32_t version=0x40540010,cargoVersion=0x40540020;
    std::string last;
    Pose pose{};V carAt{.09f,1.51f,.98f},bump{};
    H player(){return person;}
    H driven(H){return current;}
    bool driver(H h,H p){return h==current&&p==person&&!wrongSeat;}
    bool occupied(H h){return current==h||passenger;}
    bool exists(H h){return h.valid()&&(h!=rig||live)&&(h!=cargo||alive);}
    bool isCarrier(H h){return h==rig&&real&&rightBed;}
    bool still(H){return velocity<.38f;}
    bool settled(H h){assert(h==cargo);return stopped;}
    bool hasParent(H){return otherParent;}
    void park(H t,bool enabled){assert(t==rig);brake=enabled;}
    void channels(const Layout&){}
    void note(const char* x){last=x;}
    void trace(const char* label,float value){if(std::string(label).find("Cargo shift")==0)shift=value;}
    bool slot(H t,H& out){assert(t==rig);if(!query)return false;out=native;return true;}
    bool canHook(){return ready;}
    void missed(){++misses;}
    bool approach(H car,const Basis& deck,V currentPoint)const{
        assert(car==cargo&&deck.ok());
        return center&&atPickup(currentPoint,{0,1,0});
    }
    bool hook(H car,H truck,bool automatic){
        autoSent=automatic;
        assert(car==cargo&&truck==rig&&!native.valid()&&!otherParent&&ready&&query);
        ++requests;if(accept&&!delay)native=car;
        return accept;
    }
    V location(H a){
        if(a==rig)return {};
        if(a==person)return location(cargo)+V{distance,0,0};
        return pose.point(carAt)+bump;
    }
    Basis deck(H t,const Layout&,Pose){assert(t==rig);return jointFrame({},Joint{Q::pitch(pose.tilt),pose.slider()+bump});}
    bool ground(H,Pose& t,const Layout& l){
        assert(closeTo(t.anchor,l.anchor,.0001f));
        return road&&fit(t.anchor+V{0,geometry(t.body).sampleY,geometry(t.body).roadZ},{0,0,1},t);
    }
    uint32_t serial(H a){return a==cargo?cargoVersion:version;}
    const char* resolve(H,Layout& l,uint32_t v){return !streaming?"Vehicle details unavailable":v!=version?"wrong serial":l.find(fixture.frag,fixture.bodyType);}
    bool write(const Layout& l,const Saved& s,const Change& step){
        assert(l.same(s.id));++writes;return acceptMotion&&submit(fixture,l,s,step);
    }
};
constexpr Controls bed{1},stowKey{-1},tapDown{0,true,true},tapUp{0,false,true},suspended{0,false,false,true};
struct Lab{
    Controller<Mock> c{};Mock g{};
    BedMotion motion{};
    explicit Lab(Body b=Body::LongCarrier){
        if(b!=Body::LongCarrier)g.fixture.equip(b);
        g.pose={0,0,b,g.fixture.attachment};
        if(b!=Body::LongCarrier)g.carAt=geometry(b).marker+V{.09f,-.09f,.4f};
    }
    void tick(Controls k={},int count=1){
        for(int i=0;i<count;++i){g.pose=g.fixture.frame();c.step(g,1.f/60,k,&motion);}
        g.pose=g.fixture.frame();
    }
    void lower(int count=360){tick(bed,count);tick();assert(c.active()&&!g.brake);}
    void driveOn(int steps){
        if(steps>0)lower(steps);
        g.current=cargo;
        if(!steps)c.noticeHome(g,rig,cargo,person);
        tick();assert(c.active()&&c.autoCar==g.cargoVersion&&!c.cargoHint);
    }
    void missed(){
        tick({},40);
        assert(c.cargoHint&&!c.loaded()&&!g.native.valid());
        tick(tapUp);
    }
    void tap(){tick(tapDown,2);tick(tapUp);assert(c.tapDelay>0);tick(tapUp,9);}
};
void automatic(int steps,Body b){
    Lab l(b);l.driveOn(steps);
    assert(l.g.requests==0&&!l.c.loaded());
    l.g.stopped=false;l.g.center=true;l.tick();
    assert(l.c.awaiting==cargo&&!l.c.cargoHint&&l.g.requests==1&&l.g.autoSent);
    l.tick();
    assert(l.c.loaded()&&!l.c.autoCar&&!l.c.cargoHint);
    l.g.current={};l.g.distance=80;l.g.streaming=false;l.tick({},150);
    assert(l.c.loaded()&&l.g.native==cargo);
    l.g.streaming=true;l.g.distance=1;l.g.current=rig;
    l.tick(bed,370);l.tick();assert(l.c.fraction==1&&l.c.loaded()&&!l.g.brake);
    l.tick(stowKey,372);l.tick();assert(l.c.stowed()&&l.c.loaded()&&!l.g.brake);
    l.lower();l.g.current=cargo;l.g.native={};l.g.stopped=true;
    l.tick(tapDown,70);l.tick(tapUp);l.tick({},100);
    assert(!l.c.loaded()&&!l.c.autoCar&&l.g.requests==1&&l.c.cargoHint);
    l.g.carAt.y=-5;l.tick({},4);assert(!l.c.autoCar&&!l.c.cargoHint);
    l.g.carAt.y=geometry(b).marker.y-.2f;l.tick();assert(l.g.autoSent&&l.g.requests==2);
}
void backup(int steps,bool cab,Body b){
    Lab l(b);l.driveOn(steps);
    l.g.carAt.x=.48f;
    if(cab){l.g.current={};l.tick(suspended,45);l.g.current=rig;}
    l.missed();assert(bool(l.c.autoCar)==!cab);
    l.tick(tapDown,80);l.tick(tapUp);assert(l.g.requests==0);
    l.tick(tapDown);l.tick(suspended);l.tick(tapUp,45);assert(l.g.requests==0);
    const auto at=l.g.location(cargo);const auto deck=l.c.fraction;
    l.tap();assert(l.g.requests==1&&!l.g.autoSent&&!l.c.cargoHint&&l.c.loaded());
    l.tick(tapUp,50);assert(l.c.loaded()&&l.c.load==cargo&&!l.c.cargoHint);
    assert(l.c.fraction==deck&&closeTo(at,l.g.location(cargo),.001f));
    assert(l.g.shift>=0&&l.g.shift<.001f);
    l.g.current=rig;l.tick(tapDown,40);l.tick(tapUp);assert(l.g.requests==1);
    l.c.safeStop(l.g,"shutdown");assert(l.g.native==cargo&&!l.g.brake&&!l.c.active());
}
void queued(){
    Lab l;l.driveOn(360);l.missed();l.tick(tapDown);l.tick(tapUp,4);
    assert(l.c.tapDelay>0&&!l.g.requests);
    l.tick(suspended);l.tick(tapUp,55);assert(!l.g.requests);
    l.tick(tapDown);l.tick(tapUp);l.tick(tapDown,2);l.tick(tapUp,12);
    assert(l.g.requests==1&&l.c.loaded());
    Lab reject;reject.g.accept=false;reject.driveOn(100);reject.g.center=true;
    reject.tick(tapUp,100);assert(reject.g.requests==1&&reject.c.cargoHint);
}
void displacement(){
    Lab l;l.driveOn(360);
    l.tick({},45);
    l.tick({0,true,false});l.tick(tapUp);assert(l.g.requests==0);
    l.g.native=cargo;
    // A hypothetical forced alignment moves the car about five metres.
    // The diagnostic should report this without rewriting its position.
    auto home=Pose{0,0,Body::LongCarrier,mount}.point(l.g.carAt);
    l.g.carAt=l.g.pose.local(home);
    l.tick({},55);
    assert(l.g.shift>4.5f&&l.g.shift<5.5f&&l.g.requests==0);
    assert(l.c.loaded()&&closeTo(l.g.location(cargo),home));
}
void refusal(){
    Lab l;l.driveOn(140);l.missed();l.g.accept=false;l.tap();assert(l.g.requests==1);
    l.tick(tapUp,180);assert(l.g.requests==1&&l.c.cargoHint&&!l.c.loaded());
    l.g.delay=true;l.g.accept=true;l.tap();l.tick(tapDown,50);l.tick(tapUp);
    assert(!l.c.loaded()&&!l.c.cargoHint&&l.g.requests==2);
    l.tick(tapUp,130);assert(l.g.requests==2&&l.c.cargoHint);
    l.tap();l.g.native=another;l.tick();assert(l.c.load==another&&!l.c.cargoHint&&!l.c.autoCar);
    l.g.query=false;l.tick({},50);assert(l.c.load==another);
}
void failures(){
    Lab l;
    l.g.real=false;l.tick(bed);l.g.real=true;l.g.rightBed=false;l.tick(bed);l.g.rightBed=true;
    l.g.velocity=1;l.tick(bed);l.g.velocity=0;
    l.g.wrongSeat=true;l.tick(bed);l.g.wrongSeat=false;l.tick(tapDown);
    assert(!l.c.active()&&l.g.writes==0&&!l.g.brake&&!l.g.requests);
    l.driveOn(360);
    l.g.otherParent=true;l.tick({},50);assert(!l.c.autoCar&&!l.c.cargoHint);
    l.g.otherParent=false;l.g.query=false;l.tick({},50);assert(!l.c.autoCar&&!l.c.cargoHint);
    l.g.query=true;l.g.ready=false;l.tick({},50);assert(!l.c.cargoHint);
    l.g.ready=true;l.tick({},52);assert(l.c.cargoHint);
    l.tick(tapDown,2);l.g.current=rig;l.tick(tapUp);assert(!l.g.requests&&!l.c.autoCar);
    l.g.passenger=true;l.tick({},60);assert(!l.c.cargoHint);
    l.g.passenger=false;l.tick(tapUp,45);l.tick(tapDown);
    ++l.g.cargoVersion;l.tick(tapUp);assert(!l.g.requests&&!l.c.cargoHint);
    l.g.version++;auto n=l.g.writes;l.tick();assert(l.g.writes==n&&!l.c.active());
}
void cargoMoves(){
    Lab l;l.driveOn(155);l.g.native=cargo;l.tick();l.g.current={};l.g.distance=75;l.tick({},8);
    l.g.rightBed=false;l.tick({},125);assert(l.c.loaded());
    l.g.rightBed=true;l.g.streaming=false;l.tick({},125);
    auto& f=l.g.fixture;
    const auto fraction=l.c.fraction;
    Ptr rebuilt=f.m+0x31000;
    std::memcpy(reinterpret_cast<void*>(rebuilt),reinterpret_cast<void*>(f.defs),49*80);
    put(f.next+0x28,rebuilt);
    auto p=f.input(334);put(p,l.c.original.initial[0]);
    put(p+48,uint32_t(0));put(p+53,uint8_t(0));
    l.g.streaming=true;l.tick({},12);
    assert(l.c.rig.defs==rebuilt&&l.c.fraction==fraction&&l.c.loaded());
    assert(get<PartPose>(p).source()==2);
    l.g.current=rig;l.g.distance=2;l.tick(stowKey,355);
    assert(l.c.stowed()&&l.c.loaded()&&l.g.native==cargo);
}
void idleSlot(){
    Lab l;auto p=l.g.fixture.input(334);
    put(p+49,uint8_t(0));put(p+53,uint8_t(0));
    l.tick(bed,2);assert(l.c.fraction>0&&get<uint8_t>(p+50)==1);
    l.lower();l.tick(stowKey,365);
    assert(!l.c.active()&&get<uint8_t>(p+49)==1&&!get<uint8_t>(p+50)&&get<uint8_t>(p+53)==1);
    // A genuinely owned slot must still be left alone.
    put(p+50,uint8_t(1));put(p+53,uint8_t(2));
    const auto n=l.g.writes;l.tick(bed,20);assert(l.g.writes==n&&!l.c.active());
}
void damaged(){
    Lab l;
    for(int i=0;i<3;i++)put(l.g.fixture.pose+0xa000*i+48*(417+333)+16,pivot+V{0,.2271f,0});
    put(l.g.fixture.col+0x110+64+48,pivot+V{0,.49f,0});
    l.g.fixture.noCollision=true;l.g.fixture.hidden=true;
    l.driveOn(360);l.missed();l.tap();l.tick();assert(l.c.loaded());
}
void channels(){
    Lab l;Ptr frame=l.g.fixture.input(333);
    put(frame+50,uint8_t(1));put(frame+53,uint8_t(2));
    auto initial=get<PartPose>(frame);
    l.lower();l.tick(stowKey,365);
    assert(!l.c.active()&&samePose(initial,get<PartPose>(frame))&&get<uint8_t>(frame+50)==1);
    Ptr row=l.g.fixture.rec+10ull*us(l.g.fixture.map+6ull*334);
    put(row+2,uint16_t(127));l.lower();l.tick(stowKey,365);assert(us(row+2)==127);
    put(row+2,uint16_t(65535));put(row,uint16_t(65535));
    l.tick(bed);assert(l.c.active());l.tick(bed,395);l.tick(stowKey,365);assert(!l.c.active());
}
void driveWithBed(int steps,bool car){
    Lab l;l.lower(steps);
    if(car){l.g.current=cargo;l.tick();l.g.current=rig;l.tick();assert(l.c.candidate==cargo);}
    const float prior=l.c.fraction;
    l.tick(stowKey,12);l.tick();
    const float held=l.c.fraction;
    assert(held<prior&&held>0&&!l.g.brake&&!l.c.loaded());
    const int writes=l.g.writes;
    l.g.velocity=11.f;l.tick({},600);
    assert(l.c.active()&&l.c.fraction==held&&!l.g.brake&&!l.g.requests);
    assert(writes==l.g.writes);
    l.g.velocity=0;l.tick(bed,370);l.tick();
    assert(l.c.fraction==1&&!l.g.brake);
    l.g.velocity=2;l.tick({},300);assert(l.c.fraction==1&&!l.g.brake);
    l.g.velocity=0;l.tick(stowKey,365);assert(l.c.stowed()&&!l.g.brake);
}
void actualMotion(Body body){
    Lab failed(body);failed.g.acceptMotion=false;failed.tick(bed);
    assert(!failed.motion.serial&&!failed.c.active()&&failed.g.writes==1);
    Lab l(body);
    l.g.velocity=1;l.tick(bed);assert(!l.motion.serial);
    l.g.velocity=0;l.tick(bed);
    assert(l.motion.serial==l.g.version&&l.motion.speed==1&&!l.motion.loaded);
    const auto at=l.motion.source;
    l.tick(Controls{.55f},8);assert(l.motion.speed==.55f&&closeTo(at,l.motion.source));
    l.tick();assert(!l.motion.serial);
    l.tick(stowKey);assert(l.motion.speed<0);
    l.g.streaming=false;l.tick(bed);assert(!l.motion.serial);
    l.g.streaming=true;l.tick(bed);assert(l.motion.speed>0);
    l.tick(suspended);assert(!l.motion.serial);
    l.g.native=cargo;l.g.passenger=true;l.tick(stowKey);assert(!l.motion.serial);
    l.g.passenger=false;l.tick(stowKey);assert(l.motion.loaded&&l.motion.speed<0);
    l.tick(bed,370);assert(!l.motion.serial&&l.c.fraction==1);
    l.tick(stowKey,370);assert(!l.motion.serial&&l.c.stowed());
    l.g.native={};l.g.current={};l.tick(bed);assert(!l.motion.serial);
    Lab home(body);home.tick(bed,20);
    for(int i=0;i<30&&home.c.active();++i){
        home.tick(stowKey);
        assert(home.motion.serial&&home.motion.speed<0);
    }
    assert(!home.c.active());
    home.tick(stowKey);assert(!home.motion.serial);
}
int main(){
    for(auto b:{Body::LongCarrier,Body::ShortCarrier,Body::MediumCarrier})actualMotion(b);
    for(int steps:{95,360})for(bool car:{false,true})driveWithBed(steps,car);
    for(auto b:{Body::LongCarrier,Body::ShortCarrier,Body::MediumCarrier})for(int steps:{0,25,85,180,302,360}){
        automatic(steps,b);backup(steps,true,b);backup(steps,false,b);
    }
    Lab fallback(Body::ShortCarrier);fallback.g.road=false;fallback.lower();
    assert(fallback.g.pose.body==Body::ShortCarrier&&fallback.g.pose.travel>3.f&&fallback.g.pose.travel<3.46f);
    queued();displacement();refusal();failures();damaged();channels();idleSlot();cargoMoves();
    puts("All carrier controllers passed. Automatic registration, missed pickup, tap in either seat, all bed stages, Unhook, unload, travel, stream-out, channel changes and rejection.");
}
