#pragma once
#include "carrier.hpp"

namespace rb::pickup {
// Both car trailers enter the same carrier routine with alignment off
// and fromContact on. The unmodified script wrapper sets the opposite.
using PutCar=int(Ptr,Ptr,uint32_t,int,bool);
inline PutCar* putCar{};
constexpr Ptr putRva=0x01b2bcc0;
constexpr uint8_t putStart[] {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,8,1,0,0};
struct Request {
    Ptr truck{},manualCar{};
    bool seen{};
    int result{-1};
};
inline thread_local Request request{};
inline int dispatch(Ptr truck,Ptr car,uint32_t align,int slot,bool contact){
    auto& r=request;
    if(!r.truck||truck!=r.truck||slot!=0||r.seen||r.manualCar!=car||contact||align!=1)
        return putCar(truck,car,align,slot,contact);
    r.seen=true;
    r.result=putCar(truck,car,0,0,true);
    return r.result;
}
} // namespace rb::pickup
