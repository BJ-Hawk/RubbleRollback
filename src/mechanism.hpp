#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

// Vehicle space is right, forward, up. The truckbed slot selects the
// equipment. Layout::find checks its physical groups and bone names.
namespace rb {
constexpr uint32_t slotId=0x1C9DD6FEu;
constexpr uint32_t longItem=0x09C65B81u, longPart=0x72386227u;
constexpr uint32_t shortItem=0xE5AD64B7u,shortPart=0x728416F3u;
constexpr uint32_t mediumItem=0xEFCB1CB7u,mediumPart=0x15B7164Eu;
enum class Body {None,LongCarrier,ShortCarrier,MediumCarrier};
constexpr bool carrier(Body b){return b==Body::LongCarrier||b==Body::ShortCarrier||b==Body::MediumCarrier;}
constexpr Body matchBody(uint32_t item){
    switch(item){
        case longItem:return Body::LongCarrier;
        case shortItem:return Body::ShortCarrier;
        case mediumItem:return Body::MediumCarrier;
        default:return Body::None;
    }
}
constexpr float rad=0.017453292519943295f;
struct V {
    float x{},y{},z{};
    constexpr V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    constexpr V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    constexpr V operator*(float v)const{return {x*v,y*v,z*v};}
    constexpr float dot(V b)const{return x*b.x+y*b.y+z*b.z;}
    constexpr V cross(V b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    float length()const{return std::sqrt(dot(*this));}
    bool ok()const{return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z);}
};
constexpr float top=.669756f, bottom=.556615f, rear=-1.949878f, front=5.465971f;
struct Q{
    float x{},y{},z{},w{1};
    static Q pitch(float a){return {std::sin(a/2),0,0,std::cos(a/2)};}
    Q operator*(Q b)const{
        return {w*b.x+x*b.w+y*b.z-z*b.y,w*b.y+y*b.w+z*b.x-x*b.z,
                w*b.z+z*b.w+x*b.y-y*b.x,w*b.w-x*b.x-y*b.y-z*b.z};
    }
    V operator*(V b)const{
        V axis{x,y,z},twice=axis.cross(b)*2;
        return b+twice*w+axis.cross(twice);
    }
    bool ok()const{return std::fabs(x*x+y*y+z*z+w*w-1)<.01f;}
};
struct Basis{
    V origin{},right{1,0,0},fwd{0,1,0},up{0,0,1};
    V dir(V b)const{return right*b.x+fwd*b.y+up*b.z;}
    V point(V b)const{return origin+dir(b);}
    V localDir(V b)const{return {right.dot(b),fwd.dot(b),up.dot(b)};}
    V local(V p)const{return localDir(p-origin);}
    bool ok()const{
        return origin.ok()&&std::fabs(right.length()-1)<.012f&&std::fabs(fwd.length()-1)<.012f&&
            std::fabs(up.length()-1)<.012f&&(right.cross(fwd)-up).length()<.02f;
    }
};
// All geometry is in the physical equipment's coordinate system.
// The frame, road probe and nominal road height are relative to its mount.
// The guide, floor and pickup marker are relative to the frame.
constexpr V guide{0,-1.425f,.409053f};
constexpr float limit=4.88f;
constexpr V bedMarker{0,1.71175f,top};
struct Geometry{
    V origin,roller,marker;
    float underside,tail,nose,maxSlide,overlap,halfWidth,sampleX,sampleY,roadZ;
};
// Emitted only after the carrier accepts a new position. No motion is
// reported for a held limit, a restored channel or a failed write.
struct BedMotion {
    uint32_t serial{};
    V source{};
    float speed{}; // signed arm effort, positive on extension
    bool loaded{};
};
inline constexpr Geometry largeBed{{0,-.634681f,-.315698f},guide,bedMarker,bottom,rear,front,limit,1.97f,1.40f,
                                  1.28f,-6.209627f,-1.345734f};
inline constexpr Geometry shortBed{{-.000004f,-.043037f,-.236124f},{0,-1.233f,.328f},{.000011f,.782101f,.535852f},
                                  .44529f,-1.91293f,3.53416f,3.45f,1.30f,1.11f,1.02f,-5.200527f,-1.097967f};
inline constexpr Geometry mediumBed{{-.000004f,-1.525832f,-.236124f},{0,-1.4787f,.328f},{0,1.551926f,.535802f},
                                  .445291f,-1.912919f,5.01703f,4.76f,1.70f,1.11f,1.02f,-7.95f,-1.234f};
constexpr const Geometry& geometry(Body b){
    return b==Body::ShortCarrier?shortBed:b==Body::MediumCarrier?mediumBed:largeBed;
}
constexpr float maxAngle(Body b){return (b==Body::ShortCarrier?22.f:19.4f)*rad;}
struct Pose{
    float tilt{},travel{};
    Body body{Body::LongCarrier};
    V anchor{};
    V turn(V v)const{return Q::pitch(tilt)*v;}
    V shift()const{const V g=geometry(body).roller;return g-turn(g+V{0,travel,0});}
    V slider()const{return anchor+geometry(body).origin+shift();}
    V point(V p)const{return slider()+turn(p);}
    V local(V p)const{return Q::pitch(-tilt)*(p-slider());}
};
inline float ease(float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);}
inline Pose sample(Pose deployed,float fraction){
    return {deployed.tilt*ease((fraction-.2f)/.8f),deployed.travel*ease(fraction/.85f),deployed.body,deployed.anchor};
}
// Plane is in vehicle space. A small margin under the lower corner avoids
// driving the collision slab into the road. Reject a short or unstable reach.
inline bool fit(V point,V normal,Pose& out){
    if (!point.ok() || !(normal.z>.985f) || !(std::abs(normal.x)<.035f) ||
        !(std::abs(normal.y)<.06f) || !(std::abs(normal.length()-1)<.01f))return false;
    const auto& g=geometry(out.body);
    const float h=normal.dot(out.anchor+g.origin-point);
    if(!carrier(out.body)||!(h>(out.body==Body::ShortCarrier?.60f:.72f)&&h<1.38f))return false;
    for(int half=32;half<=44;++half){
        const float angle=std::min(.5f*half*rad,maxAngle(out.body));
        Pose p{angle,0,out.body,out.anchor};
        const float k=normal.dot(p.turn({0,1,0}));
        if(!(k>.16f))continue;
        // Stop on the nearer road edge. Keep the rear guide under the deck.
        const float gap=normal.dot(p.point({0,g.tail,g.underside})-point);
        p.travel=(gap-.006f-g.halfWidth*std::abs(normal.x))/k;
        if(p.travel>=2.15f&&p.travel<=g.maxSlide&&g.nose-p.travel-g.roller.y>g.overlap){out=p;return true;}
        if(angle>=maxAngle(out.body))break;
    }
    return false;
}
// Keep the normal extension when a bank, kerb or missing road query
// prevents a single plane fit. Limit the tilt to the higher sampled edge.
inline Pose standardReach(Body b=Body::LongCarrier,V anchor={}){
    const auto& g=geometry(b);
    Pose p{0,0,b,anchor};
    fit(anchor+V{0,g.sampleY,g.roadZ},{0,0,1},p);
    return p;
}
inline Pose edgeReach(float highest,Body b=Body::LongCarrier,V anchor={}){
    const auto& g=geometry(b);
    Pose p=standardReach(b,anchor);
    if(!std::isfinite(highest)||highest-anchor.z< -2.5f||highest-anchor.z>.15f)return p;
    float low=0,high=maxAngle(b);
    for(int i=0;i<16;++i){
        p.tilt=.5f*(low+high);
        if(p.point({0,g.tail,g.underside}).z>=highest+.008f)low=p.tilt;else high=p.tilt;
    }
    p.tilt=low;return p;
}
struct Joint{
    Q q{}; V pos{};
    Joint child(Joint b)const{return {q*b.q,pos+q*b.pos};}
};
// Use the actual carrier joint as the reference frame for parked cargo.
// Its orientation and location can change with damage or equipment.
inline Basis jointFrame(Basis t,Joint j){
    return {t.point(j.pos),t.dir(j.q*V{1,0,0}),t.dir(j.q*V{0,1,0}),t.dir(j.q*V{0,0,1})};
}
// A single broad occupancy volume selects the player's own car. No
// centring, axle, suspension, heading or deployment test is needed.
inline bool overDeck(V p,Body b=Body::LongCarrier){
    const auto& g=geometry(b);
    return carrier(b)&&p.ok()&&std::abs(p.x)<g.halfWidth+.5f&&p.y>g.tail-1.10f&&p.y<g.nose+1.f&&
           p.z>g.marker.z-.45f&&p.z<g.marker.z+2.7f;
}
// The game's proximity scan resolves the stock (home) frame on a rollback.
// Test the actual moving cargo_bed centre instead. Mirror the trailers'
// two-way heading allowance. This window gates automatic pickup only.
inline bool atPickup(V fromPin,V forward){
    return fromPin.ok()&&forward.ok()&&std::abs(fromPin.x)<=.34f&&
           std::abs(fromPin.y)<=.36f&&fromPin.z>=.025f&&fromPin.z<1.6f&&
           std::abs(forward.y)>=.98480775f;
}
} // namespace rb
