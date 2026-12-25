#pragma once
#include "mechanism.hpp"
#include <cstring>
#include <cstddef>

// Per-instance layout for Scarlett 1.0.2.1 / 6AF783D4. No edits to the
// fragment definitions, joint definitions, shared mesh or vehicle model.
namespace rb {
using Ptr=uintptr_t;
template<typename T> inline T get(Ptr p){
    T a{};std::memcpy(&a,reinterpret_cast<const void*>(p),sizeof(a));return a;
}
inline Ptr ptr(Ptr p){return get<Ptr>(p);}
inline uint32_t u32(Ptr p){return get<uint32_t>(p);}
inline int us(Ptr p){return get<uint16_t>(p);}
inline bool heap(Ptr p){return p>=0x10000 && p<0x7fffffffffffULL && !(p&7);}
inline bool closeTo(V a,V b,float dist=.018f){return (a-b).length()<dist;}
// Combined skeleton offsets vary with other accessories. Match the entire
// equipment group, including the collision spans, before using any offset.
constexpr int deckJoint=6;
struct PartSpec {
    uint32_t root,base,moving;
    int joints,frame,actuator,groups,shapes;
    int bone[5],start[6];
};
inline constexpr PartSpec longSpec{longPart,0x2FBE4A6F,0x21B09112,49,5,deckJoint,5,11,
                                    {0,5,6,35,12},{0,1,5,9,10,11}};
inline constexpr PartSpec shortSpec{shortPart,0x853FFA95,0x3122409C,50,1,deckJoint,5,11,
                                     {0,1,6,36,12},{0,1,5,9,10,11}};
inline constexpr PartSpec mediumSpec{mediumPart,0x853FFA95,0x3122409C,50,5,deckJoint,5,11,
                                      {0,5,6,36,12},{0,1,5,9,10,11}};
constexpr const PartSpec& spec(Body b){
    switch(b){
        case Body::ShortCarrier:return shortSpec;
        case Body::MediumCarrier:return mediumSpec;
        default:return longSpec;
    }
}
struct Layout{
    Body body{Body::LongCarrier};
    V anchor{};
    int actuator()const{return spec(body).actuator;}
    int frame()const{return spec(body).frame;}
    Ptr fragment{},owner{},part{},shape{},mat{},prev{},tree{},nodes{};
    Ptr skeleton{},buffer{},defs{};
    int count{},first{},posed{};
    std::array<int,std::max({shortSpec.joints,mediumSpec.joints,longSpec.joints})> slot{};
    Ptr local(int i)const{return buffer+48*static_cast<Ptr>(slot[i]);}
    Ptr model(int i)const{return local(i)+48*static_cast<Ptr>(posed+1);}
    Ptr def(int i)const{return defs+80*static_cast<Ptr>(i);}
    bool same(const Layout& b)const{
        return body==b.body&&fragment==b.fragment&&skeleton==b.skeleton&&owner==b.owner&&part==b.part&&shape==b.shape&&
            mat==b.mat&&prev==b.prev&&tree==b.tree&&nodes==b.nodes&&first==b.first&&defs==b.defs;
    }
    const char* find(Ptr root,Body fitted=Body::LongCarrier){
        if(!carrier(fitted))return "Unknown truck body";
        *this=Layout{};body=fitted;
        const auto& a=spec(body);
        if(!heap(root))return "No vehicle fragment";
        fragment=root;owner=ptr(root+0x170);skeleton=ptr(root+0x1a0);
        if(!heap(owner)||ptr(owner+0x100)!=root||!heap(skeleton))return "No live vehicle skeleton";
        if(u32(owner+0x498)>48)return "Invalid equipment count";
        Ptr cursor=ptr(owner+0x490);
        for(unsigned i=0;cursor && i<48;++i){
            if(!heap(cursor)||ptr(cursor+0x4a0)!=owner)return "Equipment changed";
            Ptr inst=ptr(cursor+0x100);
            if(!heap(inst)||ptr(inst+0x170)!=cursor)return "Invalid carrier instance";
            Ptr asset=ptr(inst+0x1a8);
            if(heap(asset)&&us(asset+0x34)==a.groups&&us(asset+0x36)==a.shapes){
                // The streaming tag at +6c can differ during preload. The
                // physical group's name and joint definition are stable.
                const Ptr definitions=ptr(asset+0x20);
                if(heap(definitions)&&u32(definitions+8)==a.root){
                    part=cursor;break;
                }
            }
            cursor=ptr(cursor+0x480);
        }
        if(!part)return "Fitted body is not streamed";
        if(u32(part+0x150)!=unsigned(a.groups)||u32(part+0x160)!=unsigned(a.shapes))return "Carrier has damaged or missing parts";
        Ptr groups=ptr(part+0x158);
        if(!heap(groups))return "No physical groups";
        first=us(groups+14);
        for(int i=0;i<a.groups;++i){
            Ptr rec=groups+24*i;
            if(us(rec+10)!=a.start[i]||us(rec+12)!=a.start[i+1]||us(rec+14)!=first+a.bone[i])
                return "Carrier joints changed";
        }
        count=static_cast<int>(u32(skeleton+0x1d4));posed=static_cast<int>(u32(skeleton+0x1d8));
        buffer=ptr(skeleton);
        if(count<first+a.joints||count>4096||first<=0||posed<=0||posed>count||!heap(buffer))
            return "Pose buffer unavailable";
        const uint32_t groupCount=u32(skeleton+20);
        if(groupCount<2||groupCount>48)return "Unknown bone layout";
        int start=0;
        for(uint32_t g=0;g<groupCount;++g){
            Ptr defn=ptr(skeleton+24+g*8);
            if(!heap(defn))return "Missing bone group";
            int size=us(defn+0x6c);
            if(size<=0||start+size>count)return "Invalid equipment group size";
            if(g>0&&start==first&&size==a.joints){defs=ptr(defn+0x28);break;}
            start+=size;
        }
        if(!heap(defs)||u32(def(0)+28)!=a.root||u32(def(a.frame)+28)!=a.base||
           u32(def(a.actuator)+28)!=a.moving||u32(def(12)+28)!=0xA4F43033)
            return "Equipment bone names do not match";
        const Ptr indices=buffer+posed*96+48;
        int last=-1;
        for(int i=0;i<a.joints;++i){
            slot[i]=get<int16_t>(indices+2*(first+i));
            if(slot[i]<-1||slot[i]>=posed||(slot[i]>=0&&slot[i]<=last))return "Pose slot changed";
            if(slot[i]>=0)last=slot[i];
        }
        if(slot[a.frame]<0||slot[a.actuator]<0)return "Frame pivot unavailable";
        shape=ptr(part+32);
        if(!heap(shape)||shape!=ptr(part+0x108)||shape==ptr(owner+32)||
            get<uint8_t>(shape+16)!=6||us(shape+0x98)!=a.shapes||us(shape+0x9a)!=a.shapes)
            return "Missing carrier collision";
        mat=ptr(shape+0x78);prev=ptr(shape+0x80);tree=ptr(shape+0xa0);
        // Only accept the compact privately allocated instance. Both matrix
        // arrays and the spatial tree must lie inside the same block.
        const auto bytes=64ull*a.shapes;
        if(ptr(shape+0x70)!=shape+0xb0||mat!=shape+0xb0+((8ull*a.shapes+15)&~15ull)||prev!=mat+bytes||
            tree!=prev+bytes||u32(tree+0x58)!=unsigned(2*a.shapes-1))return "Unsupported carrier collision layout";
        nodes=ptr(tree+0x50);
        if(nodes!=tree+0x70)return "Unexpected carrier collision tree";
        // Matrix zero is the fixed equipment root in this vehicle's own
        // space. The chassis can change without changing the fitted part.
        anchor=get<V>(mat+48);
        if(!anchor.ok()||anchor.length()>25.f)return "Invalid equipment mount";
        return nullptr;
    }
};
// The vehicle's own part controller consumes a batch of 48-byte local
// transforms. The fourth translation lane is (bone << 16) | mode. Source
// 1 is the stock rest entry, 2 is the vehicle motion channel. Neither the
// rotating FK buffers nor the collision hierarchy are plugin-owned.
struct alignas(16) PartPose {
    Q rotation{};
    V translation{};
    uint32_t key{};
    V scale{1,1,1};
    uint32_t tail{};
    int bone()const{return int(key>>16);}
    int source()const{return int((key>>8)&255);}
    bool sane()const{
        return rotation.ok()&&translation.ok()&&translation.length()<10.f&&closeTo(scale,{1,1,1},.02f);
    }
};
static_assert(sizeof(PartPose)==48&&offsetof(PartPose,key)==0x1c&&offsetof(PartPose,scale)==32);
inline uint32_t controlKey(int bone){return (static_cast<uint32_t>(bone)<<16)|0x200u;}
// Only the deck is sent to a motion channel.
using Batch=std::array<PartPose,1>;
struct Input{
    PartPose pose{};
    bool controlled{},empty{};
    int group{-1},slot{-1},secondary{-1};
    uint32_t mask{};
    int sources{};
    const char* issue{"Deck map not ready"};
};
inline bool getInput(const Layout& l,int number,Input& out){
    const Ptr owner=l.owner;
    const auto count=u32(owner+0x1c4),n=u32(owner+0x1d4),used=u32(owner+0x1e4);
    if(count<uint32_t(l.first+spec(l.body).joints)||count>4096||n<2||n>count||used<2||used>2*n||
       used>u32(owner+0x1e0)||n>u32(owner+0x1d0)||count>u32(owner+0x1c0))return false;
    const Ptr map=ptr(owner+0x1c8),index=ptr(owner+0x1d8),inputs=ptr(owner+0x1e8);
    if(!heap(map)||!heap(index)||!heap(inputs))return false;
    const int bone=l.first+number;
    if(bone<0||uint32_t(bone)>=count)return false;
    const int group=out.group=us(map+6ull*bone);
    if(uint32_t(group)>=n)return false;
    const Ptr entry=index+10ull*group;
    out.issue="Deck actuator not mapped";
    if(us(entry+6)!=bone)return false;
    out.slot=us(entry);out.secondary=us(entry+2);
    // Primary and secondary use distinct addresses. Never write slot 1.
    if(out.secondary!=65535&&(out.secondary==out.slot||uint32_t(out.secondary)>=used))return false;
    if(out.slot==65535){
        // A newly fitted part can have a valid group but no local pose yet.
        // Leave allocation to the game's actuator, with room in its own array.
        out.issue="Waiting for deck pose";
        if(number!=l.actuator()||out.secondary!=65535||used>=u32(owner+0x1e0)||used>=2*n||
           l.slot[number]<0)return false;
        out.pose=get<PartPose>(l.def(number));
        out.pose.key=uint32_t(bone<<16)|0x100u;
        out.empty=true;
        return out.pose.sane();
    }
    out.issue="Invalid deck pose slot";
    if(uint32_t(out.slot)>=used)return false;
    const Ptr p=inputs+64ull*out.slot;
    if(p&15)return false;
    const auto pose=out.pose=get<PartPose>(p);
    out.mask=u32(p+0x30);out.sources=get<uint8_t>(p+0x35);
    if(!pose.sane()||pose.bone()!=bone||(pose.key&255)!=0)return false;
    // A compacted controller can retain the rest transform after both
    // references have gone away. The local pose is valid and unowned.
    if(number==l.actuator()&&!out.mask&&!get<uint8_t>(p+0x34)&&!out.sources&&pose.source()==1){
        out.empty=true;return true;
    }
    out.issue="Deck is controlled by another animation";
    const bool rest=get<uint8_t>(p+0x31)==1;
    const bool controlled=get<uint8_t>(p+0x32)==1;
    if(out.mask!=((controlled?0x10000u:0)|(rest?0x100u:0))||get<uint8_t>(p+0x34)||
       out.sources!=int(rest)+int(controlled)||(!rest&&!controlled)||
       (pose.source()!=1&&pose.source()!=2)||(pose.source()==1&&!rest)||(pose.source()==2&&!controlled))return false;
    out.controlled=controlled;
    return true;
}
inline bool intact(const Layout& l){
    return ptr(l.fragment+0x170)==l.owner&&ptr(l.owner+0x100)==l.fragment&&
           ptr(l.part+0x4a0)==l.owner&&ptr(l.fragment+0x1a0)==l.skeleton&&
           ptr(l.fragment+0x178)==l.skeleton&&ptr(l.part+32)==l.shape&&
           ptr(l.shape+0x78)==l.mat&&ptr(l.skeleton)==l.buffer&&
           u32(l.skeleton+0x1d8)==uint32_t(l.posed)&&ptr(l.owner+0x198)==0;
}
struct Saved {
    Layout id{};
    Batch initial{};
    bool captured{};
    const char* capture(const Layout& l){
        captured=false;id=l;
        if(!intact(l))return "Vehicle animation busy. Stop and try again";
        Input input{};
        if(!getInput(l,l.actuator(),input))return input.issue;
        if(input.controlled)return "Deck actuator already in use";
        // Body damage can shift the frame without changing the actuator.
        // Capture the current pose, with no nominal mount/level requirement.
        initial[0]=input.pose;
        captured=true;return nullptr;
    }
};
struct Change {
    bool home{};
    Batch inputs{};
    bool calculate(const Saved& s,Pose p){
        home=(p.tilt==0&&p.travel==0);
        if(!s.captured||!carrier(s.id.body)||(!home&&p.body!=s.id.body)||
           !(p.tilt>=0&&p.tilt<=maxAngle(p.body)&&p.travel>=0&&p.travel<=geometry(p.body).maxSlide))return false;
        inputs=s.initial;
        if(home)return true;
        for(auto& input:inputs)input.key=controlKey(input.bone());
        auto& deck=inputs[0];
        deck.rotation=Q::pitch(p.tilt)*deck.rotation;
        deck.translation=deck.translation+s.initial[0].rotation*p.shift();
        return deck.sane();
    }
};
inline bool samePose(const PartPose& a,const PartPose& b,float tol=.002f){
    const auto& x=a.rotation;const auto& y=b.rotation;
    return closeTo(a.translation,b.translation,tol)&&closeTo(a.scale,b.scale,tol)&&
        std::abs(x.x*y.x+x.y*y.y+x.z*y.z+x.w*y.w)>1.f-tol*tol;
}
// Only send the selected actuator. All other joints keep their stock transforms.
template<class Engine> bool submit(Engine& engine,const Layout& l,const Saved& s,const Change& step){
    if(!s.captured||!l.same(s.id)||!intact(l))return false;
    Input before{};
    const auto& deck=step.inputs[0];
    if(!getInput(l,l.actuator(),before)||deck.bone()!=l.first+l.actuator()||
       deck.source()!=(step.home?1:2)||!deck.sane())return false;
    if(step.home&&!before.controlled&&samePose(before.pose,deck))return true;
    engine.move(l.fragment,step.inputs);
    Input current{};
    if(!getInput(l,l.actuator(),current))return false;
    if(step.home&&current.controlled){
        engine.clear(l.owner,controlKey(l.first+l.actuator()));
        if(!getInput(l,l.actuator(),current))return false;
    }
    return current.controlled!=step.home&&current.pose.key==deck.key&&samePose(current.pose,deck);
}
} // namespace rb
