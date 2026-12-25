#pragma once
#include "straps.hpp"
#include <mutex>
#include <vector>

// The game swaps a simulated carrier joint for a simple parent attachment
// when it reduces detail. That job normally uses the *rest* cargo_bed
// transform even on a rollback. Keep its child socket and both entities.
namespace rb::handoff {
struct alignas(16) Job {
    Ptr car{},truck{};
    V child{}; float childW{};
    Q childRotation{};
    V parent{}; float parentW{};
    Q parentRotation{};
};
static_assert(sizeof(Job)==0x50&&offsetof(Job,parent)==0x30&&offsetof(Job,childRotation)==0x20);

inline Basis relative(const Basis& base,const Basis& b){
    return {base.local(b.origin),base.localDir(b.right),base.localDir(b.fwd),base.localDir(b.up)};
}
inline Basis compose(const Basis& base,const Basis& b){
    return {base.point(b.origin),base.dir(b.right),base.dir(b.fwd),base.dir(b.up)};
}
// Largest component first so a car backed onto the bed works even at 180 degrees.
inline Q rotation(const Basis& b){
    const V x=b.right,y=b.fwd,z=b.up;
    Q q;
    if(x.x+y.y+z.z>0)q={y.z-z.y,z.x-x.z,x.y-y.x,1+x.x+y.y+z.z};
    else if(x.x>=y.y&&x.x>=z.z)q={1+x.x-y.y-z.z,y.x+x.y,z.x+x.z,y.z-z.y};
    else if(y.y>=z.z)q={y.x+x.y,1+y.y-x.x-z.z,z.y+y.z,z.x-x.z};
    else q={x.z+z.x,y.z+z.y,1+z.z-x.x-y.y,x.y-y.x};
    const float k=1.f/std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
    return {q.x*k,q.y*k,q.z*k,q.w*k};
}
inline Basis vehicle(Ptr raw){
    const auto p=raw+0x40;
    V origin=get<V>(p+48);
    // Packed world translation, signed X/Y cells of 32 metres each.
    origin.x+=32.f*get<int16_t>(p+60);origin.y+=32.f*get<int16_t>(p+62);
    return {origin,get<V>(p),get<V>(p+16),get<V>(p+32)};
}
struct Pair {
    Ptr truck{},car{};
    uint32_t truckId{},carId{};
    Body body{Body::None};
    bool operator==(const Pair&)const=default;
    bool valid()const{
        return carrier(body)&&heap(truck)&&heap(car)&&truck!=car&&
            (truckId&0x3e0000)==0x40000&&(carId&0x3e0000)==0x40000&&truckId!=carId;
    }
    bool owns(Ptr component)const{
        if(!valid()||!heap(component)||(ptr(component+8)&~Ptr(15))!=truck||
           !(get<uint8_t>(component+0x121)&0x10)||u32(truck+0x9c)!=truckId||
           u32(car+0x9c)!=carId)return false;
        const Ptr slot=ptr(component+0xb0);
        return heap(slot)&&u32(slot+0xd00)==1&&ptr(slot+0x88)==car&&
            matchBody(u32(slot+0xac))==body&&u32(slot+0x3b0)==0xa4f43033&&
            get<uint8_t>(slot+0xaa1)==1;
    }
};
struct Record {
    Pair pair{};
    V home{};
    Basis pin{},contact{};
    bool onDeck(const Basis& load)const{
        return load.ok()&&overDeck(load.origin+geometry(pair.body).marker,pair.body);
    }
    bool capture(const Pair& key,V anchor,const Basis& surface,const Basis& carInTruck){
        if(!key.valid()||!anchor.ok()||!surface.ok()||!carInTruck.ok())return false;
        const auto& g=geometry(key.body);
        const V reference=anchor+g.origin+g.marker;
        if(!closeTo(surface.origin,reference,g.maxSlide+1.6f)||surface.up.z<.87f||surface.fwd.y<.87f)return false;
        const auto local=relative(surface,carInTruck);
        if(pair!=key){
            if(!local.ok()||!overDeck(local.origin+g.marker,key.body))return false;
            pair=key;contact=local;home=reference;
        }
        pin=surface;
        return true;
    }
    bool adjust(Job& out,const Basis& now)const{
        if(out.truck!=pair.truck||out.car!=pair.car||!pair.valid()||
           !out.child.ok()||out.child.length()>10.f||!out.childRotation.ok()||
           !out.parentRotation.ok()||!closeTo(out.parent,home,.35f))return false;
        // Prefer the actual settled position immediately before the handoff.
        // If a frame has already gone to rest, keep the original contact.
        const Basis latest=relative(pin,now);
        const bool same=now.ok()&&onDeck(latest)&&closeTo(latest.origin,contact.origin,.3f)&&
                        latest.fwd.dot(contact.fwd)>.98f&&latest.up.dot(contact.up)>.98f;
        const Basis desired=same?now:compose(pin,contact);
        if(!desired.ok())return false;
        const V at=desired.point(out.child);
        const Q q=rotation(desired)*out.childRotation;
        if(!at.ok()||!q.ok())return false;
        out.parent=at;out.parentW=at.y;out.parentRotation=q;
        return true;
    }
};
// The VISE tick owns vehicle discovery. A deferred game job may run on
// another thread after the player switches trucks. Copy a value snapshot,
// never keep a pointer into parkedTrucks or hold a lock across a game call.
class Book {
    std::mutex lock;
    std::vector<Record> entries;
public:
    void remember(const Pair& pair,V anchor,const Basis& pin,const Basis& pose){
        std::lock_guard guard(lock);
        for(auto it=entries.begin();it!=entries.end();++it)if(it->pair.truck==pair.truck){
            if(!it->capture(pair,anchor,pin,pose)&&it->pair!=pair)entries.erase(it);
            return;
        }
        Record row{};
        if(row.capture(pair,anchor,pin,pose))entries.push_back(row);
    }
    bool lookup(Ptr truck,Ptr car,Record& out){
        std::lock_guard guard(lock);
        for(const auto& item:entries)if(item.pair.truck==truck&&item.pair.car==car){
            out=item;return true;
        }
        return false;
    }
    void drop(uint32_t serial){
        std::lock_guard guard(lock);
        std::erase_if(entries,[serial](const Record& item){return item.pair.truckId==serial;});
    }
    void clear(){
        std::lock_guard guard(lock);entries.clear();
    }
};
} // namespace rb::handoff
