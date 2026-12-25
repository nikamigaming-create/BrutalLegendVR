#pragma once
#include <algorithm>
#include <cmath>

namespace blvr_xr_host {
// Where a hand can hold the guitar's neck, in the instrument's own metres:
// +Y runs up the neck and +Z out of the strings.
struct GuitarNeck {
    // The point of it a hand at height .28 closes round.
    static constexpr float MiddleX=.0141f,MiddleY=.2841f,MiddleZ=.0243f;
    // Where the palm is when the hand is closed on it.
    static constexpr float X=.0941f,Z=.0130f;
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
