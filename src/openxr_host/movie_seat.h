#pragma once
#include <algorithm>

namespace blvr_xr_host {
// The game films its story scenes from outside Eddie. Rather than throw the
// player out of their own body, a film puts them back in the first room as
// themselves, with the film on the stage screen, and its end pulls them
// through that screen into Eddie again.
//
// One value runs the whole change, 0 in Eddie and 1 in the seat, so a film
// that is skipped, cut short or followed at once by another never jumps.
struct MovieSeat {
    static constexpr float SitTime=1.1f,ReturnTime=.8f;
    float level=0;
    bool sat=false,left=false; // edges, true for one update
    static float smooth(float v) {v=std::clamp(v,0.f,1.f);return v*v*(3-2*v);}
    bool active() const {return level>0;}
    // 1: the picture fills the view. 0: it hangs in its frame on the stage.
    float pull() const {return active()?1-smooth(level):0;}
    // Eddie's skin gives way late on the way in and returns early on the way out.
    float eddie() const {return active()?1-smooth((level-.25f)/.6f):1;}
    void update(bool film,float dt) {
        const bool before=active();
        if(!(dt>=0))dt=0;
        dt=(std::min)(dt,.1f); // real time even on a slow machine, yet a stall never skips it
        if(film)level=before?(std::min)(1.f,level+dt/SitTime):.0001f;
        else level=(std::max)(0.f,level-dt/ReturnTime);
        sat=active()&&!before;left=before&&!active();
    }
};
}
