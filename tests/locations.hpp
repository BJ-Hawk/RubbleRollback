#pragma once
#include "../src/mechanism.hpp"
namespace replay {
using namespace rb;
// Chassis-specific example locations are fixtures, never dispatch keys.
constexpr V mount{0,-4.090373f,.210084f},pivot{0,-4.725054f,-.105614f};
constexpr V tipperMount{0,-2.599473f,.549067f},tipperPivot{-.000004f,-2.642510f,.312943f};
constexpr V biffMount{-.000002f,-4.446673f,.454293f},bensonMount{-.000002f,-3.420732f,.142302f};
constexpr V exampleMount(Body b){
    return b==Body::ShortCarrier?tipperMount:b==Body::LongCarrier?mount:V{0,-3.21f,.31f};
}
} // namespace replay
