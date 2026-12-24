#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace blvr_xr_host {
// Metres in a yaw-only head-relative frame: +X right, +Y up, +Z behind.
// Pitch/roll never move the shoulder sockets. Each hand owns its own socket.
struct ShoulderGrab {
    bool ready=false,inside=false,held=false,armed=false,claimed=false;
    // cue: 1 socket entered, 2 grabbed, 3 drawn, 4 stowed.
    unsigned cue=0;
    unsigned update(float x,float y,float z,float grip,bool valid,bool enabled,
                    unsigned hand,unsigned selected) {
        cue=0;
        if(!valid||!enabled||!std::isfinite(x+y+z+grip)) {
            ready=inside=held=armed=claimed=false;return selected;
        }
        const unsigned weapon=hand==1?1u:2u;
        const float dx=x-(hand==1?.23f:-.23f),dy=y+.16f,dz=z-.08f;
        const bool inSocket=dx*dx+dy*dy+dz*dz<(inside?.29f*.29f:.23f*.23f)&&z>-.10f;
        if(!ready) {ready=grip<.25f;inside=inSocket;return selected;}
        if(inSocket&&!inside)cue=1;
        const bool down=grip>(held?.25f:.70f);
        if(down&&!held&&inSocket){armed=claimed=true;cue=2;}
        if(!down&&held) {
            if(inSocket&&selected==weapon){selected=0;cue=4;}
            armed=claimed=false;
        }
        if(armed&&down&&!inSocket&&z<-.18f){selected=weapon;armed=false;cue=3;}
        held=down;inside=inSocket;return selected;
    }
};

inline bool reachingOverShoulder(const ShoulderGrab (&grabs)[2]) {
    return std::any_of(std::begin(grabs),std::end(grabs),
        [](const ShoulderGrab& grab) {return grab.inside||grab.armed;});
}

// Closing the left hand on the guitar's neck while the right was already closed
// is taking the guitar. Closing both together there is still the chord.
struct NeckTake {
    static constexpr float Lead=.15f;
    float leftHeld=0,rightHeld=0;
    bool update(bool leftGrip,bool rightGrip,bool atNeck,float dt) {
        leftHeld=leftGrip?leftHeld+dt:0;
        rightHeld=rightGrip?rightHeld+dt:0;
        return atNeck&&leftGrip&&rightGrip&&rightHeld-leftHeld>Lead;
    }
};

// Both grips are the Earthshaker chord, yet a player gripping the axe squeezes
// the other hand to take the guitar. Reaching for it wins, and the chord stays
// quiet afterwards until one of the grips has been let go.
struct ChordGuard {
    bool blocking=false;
    bool update(bool reaching,bool bothGrips) {
        blocking=reaching||(blocking&&bothGrips);
        return blocking;
    }
};

// A weapon Eddie has not been given cannot be drawn, held, swung or felt. The
// short delay keeps one unsettled frame from knocking a weapon out of his hand.
struct OwnedWeapons {
    static constexpr float Settle=.4f;
    float absent[2]{};
    void update(bool axeMissing,bool guitarMissing,float dt) {
        absent[0]=axeMissing?absent[0]+dt:0;absent[1]=guitarMissing?absent[1]+dt:0;
    }
    bool has(unsigned weapon) const {return !weapon||weapon>2||absent[weapon-1]<Settle;}
    unsigned allow(unsigned weapon) const {return has(weapon)?weapon:0u;}
};

// Decides when a tracked axe stroke is a committed blow. Inputs are per-frame
// deltas in metres, in a yaw-only head frame: +X right, +Y up, +Z behind.
// Travel leaks away over a quarter second, so waving the axe about or creeping
// along never adds up to an attack. A stroke strikes at most once; reversing or
// slowing starts the next one, so blows chain without having to stand still.
// Speeds are at the blade, about 1.8 m from the shoulder: a lazy one-second
// sweep already moves it near 5 m/s and a hard blow passes 14 m/s.
struct AxeSwing {
    static constexpr float StartSpeed=1.2f,StrikeSpeed=5.f,FullSpeed=14.f;
    static constexpr float TipTravel=.55f,HandTravel=.09f,Memory=.25f,MinInterval=.25f;
    bool active=false,spent=false;
    float tipTravel=0,handTravel=0,peak=0,sinceStrike=10,power=0;
    float net[3]{},heading[3]{};
    void endStroke() {
        active=spent=false;tipTravel=handTravel=peak=0;
        for(int k=0;k<3;++k)net[k]=heading[k]=0;
    }
    void reset(){endStroke();power=0;}
    bool update(const float (&tip)[3],const float (&hand)[3],float dt) {
        const float step=std::sqrt(tip[0]*tip[0]+tip[1]*tip[1]+tip[2]*tip[2]);
        const float handStep=std::sqrt(hand[0]*hand[0]+hand[1]*hand[1]+hand[2]*hand[2]);
        if(!std::isfinite(dt)||dt<=.003f||dt>=.10f||!std::isfinite(step+handStep)||step>40.f*dt) {reset();return false;}
        sinceStrike=(std::min)(sinceStrike+dt,10.f);
        const float speed=step/dt;
        float along=0;
        if(step>0)for(int k=0;k<3;++k)along+=tip[k]/step*heading[k];
        if(active&&(speed<StartSpeed||speed<peak*.35f||along<-.2f))endStroke();
        if(speed<StartSpeed)return false;
        if(!active) {active=true;for(int k=0;k<3;++k)heading[k]=tip[k]/step;}
        const float keep=std::exp(-dt/Memory),turn=1-std::exp(-dt/.06f);
        tipTravel=tipTravel*keep+step;handTravel=handTravel*keep+handStep;peak=(std::max)(peak,speed);
        float headingLength=0,netLength=0;
        for(int k=0;k<3;++k) {
            net[k]=net[k]*keep+tip[k];netLength+=net[k]*net[k];
            heading[k]+=(tip[k]/step-heading[k])*turn;headingLength+=heading[k]*heading[k];
        }
        headingLength=std::sqrt(headingLength);netLength=std::sqrt(netLength);
        if(headingLength>.001f)for(int k=0;k<3;++k)heading[k]/=headingLength;
        if(spent||tipTravel<TipTravel||handTravel<HandTravel||speed<StrikeSpeed||
           sinceStrike<MinInterval||netLength<.001f)return false;
        // Hauling the axe back over a shoulder is the wind-up, not the blow.
        if(net[2]>.5f*netLength)return false;
        // Neither is lifting it to guard. A real uppercut starts low and drives
        // forward before it rises, so it still counts.
        if(net[1]>.7f*netLength)return false;
        spent=true;sinceStrike=0;
        power=std::clamp((peak-StrikeSpeed)/(FullSpeed-StrikeSpeed),0.f,1.f);
        return true;
    }
};

// The game reports a landed blow only through its own rumble. A fresh rise soon
// after an axe attack is treated as contact; any other rumble is left alone.
struct ImpactListener {
    float previous=0;
    uint64_t attackUntil=0;
    void attacked(uint64_t now){attackUntil=now+700;}
    float update(float amplitude,uint64_t now) {
        const bool rose=amplitude>=.15f&&amplitude>previous+.10f;
        previous=amplitude;
        if(!rose||now>=attackUntil)return 0;
        attackUntil=0;return amplitude;
    }
};

// Local cues supplement native impact rumble. Max mixing never weakens it.
struct FeedbackPulse {
    float strength=0;
    uint64_t start=0,end=0;
    void trigger(float amplitude,uint64_t now,uint64_t duration) {
        strength=std::clamp(amplitude,0.f,1.f);start=now;end=now+duration;
    }
    float sample(uint64_t now) const {
        if(now<start||now>=end||end<=start)return 0;
        const float remaining=static_cast<float>(end-now)/static_cast<float>(end-start);
        return strength*(.35f+.65f*remaining);
    }
};
}
