#pragma once
#include <algorithm>
#include <cmath>

namespace blvr_xr_host {
// Where a hand can hold the guitar's neck, in the instrument's own metres:
// +Y runs up the neck and +Z out of the strings.
struct GuitarNeck {
    static constexpr float X=.103506f,Z=.014298f;
    static constexpr float Lowest=.12f;
    static constexpr float Frets=12;
    // A hand takes the neck within Reach, and keeps it until SlipReach.
    static constexpr float Reach=.22f,SlipReach=.30f;
    float highest;

    static GuitarNeck below(float headstock) {
        return {std::clamp(headstock-.16f,.35f,.88f)};
    }
    float handHeight(float y) const {return std::clamp(y,Lowest,highest);}
    float distance(float x,float y,float z) const {return std::hypot(x-X,y-handHeight(y),z-Z);}
    unsigned fret(float y) const {
        return static_cast<unsigned>(std::lround((handHeight(y)-Lowest)/(highest-Lowest)*Frets));
    }
};
}
