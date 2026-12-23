#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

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

struct WeightedSwing {
    bool armed=false;
    float travel=0,rest=0,strokeTime=0;
    void reset(){armed=false;travel=rest=strokeTime=0;}
    bool update(float distance,float dt) {
        if(!std::isfinite(distance)||!std::isfinite(dt)||dt<=.003f||dt>=.10f||distance>=.25f){reset();return false;}
        const float speed=distance/dt;
        if(speed<.4f){rest+=dt;if(rest>=.045f){armed=true;travel=strokeTime=0;}}
        else rest=0;
        if(!armed)return false;
        if(speed>.7f||strokeTime>0)strokeTime+=dt;
        // Separate hesitant movements cannot accumulate into a heavy strike.
        if(strokeTime>.30f){armed=false;travel=strokeTime=0;return false;}
        if(speed>.7f)travel+=distance;
        if(speed>1.8f&&travel>=.14f){armed=false;travel=0;return true;}
        return false;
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
