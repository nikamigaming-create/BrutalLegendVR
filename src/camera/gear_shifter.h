#pragma once
#include <algorithm>
#include <cmath>

namespace BLVR {
// The car's floor shifter. Close a hand on the knob and haul it back to fire
// the nitro. Press the nitro button instead and the lever throws itself.
class GearShifter {
public:
    static constexpr float Reach=.16f;   // metres from palm to knob that still counts as a grab
    static constexpr float Travel=.26f;  // radians from rest to fully back, about a hand's width twice over
    struct Hand {
        bool closed=false;
        float distance=1e9f;             // palm to knob, metres
        float angle=0;                   // palm around the lever's pivot, radians back from rest
    };
    void update(const Hand (&hands)[2],bool nitroButton,float seconds) {
        for(int k=0;k<2;++k) {
            const bool closing=hands[k].closed&&!closed_[k];
            closed_[k]=hands[k].closed;
            if(holder_<0&&closing&&hands[k].distance<Reach) {
                holder_=k;grabbedAt_=hands[k].angle/Travel-thrown_;
            }
        }
        if(holder_>=0&&!closed_[holder_])holder_=-1;
        // A tap is shorter than the throw it asks for, so let the throw finish.
        coast_=nitroButton?ThrowSeconds:(std::max)(0.f,coast_-seconds);
        const float target=held()?std::clamp(hands[holder_].angle/Travel-grabbedAt_,0.f,1.f):coast_>0?1.f:0.f;
        const float settle=held()?.02f:target>thrown_?.05f:.14f;
        thrown_+=(target-thrown_)*(1-std::exp(-seconds/settle));
        engaged_=held()&&thrown_>(engaged_?.35f:.7f);
    }
    bool held() const {return holder_>=0;}
    int holder() const {return holder_;}
    bool engaged() const {return engaged_;}          // hauled back by hand: fire the nitro
    float angle() const {return thrown_*Travel;}
private:
    static constexpr float ThrowSeconds=.3f;
    int holder_=-1;
    bool closed_[2]{},engaged_=false;
    float thrown_=0,grabbedAt_=0,coast_=0;
};
}
