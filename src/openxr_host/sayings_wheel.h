#pragma once
#include <cmath>
#include <cstdint>

namespace blvr_xr_host {
// Give the two opening inputs a short overlap window before forwarding a
// single input. A quick standalone tap is replayed for 60 ms, so native ticks
// still see it; a chord owns both inputs through their release.
struct SayingsChord {
    unsigned pending=0,forward=0;
    uint64_t since=0,replayUntil=0;
    bool owned=false;
    void reset(){*this={};}
    unsigned update(unsigned down,bool valid,uint64_t now) {
        if(!valid){reset();return 0;}
        if(down==3){owned=true;pending=forward=0;replayUntil=0;return 0;}
        if(owned){if(!down)owned=false;return 0;}
        if(replayUntil){if(now<replayUntil)return forward;replayUntil=0;forward=0;}
        if(forward){forward&=down;return forward;}
        if(pending) {
            if(!down){forward=pending;pending=0;replayUntil=now+60;return forward;}
            if(down!=pending){pending=down;since=now;return 0;}
            if(now>=since&&now-since>=150){forward=pending;pending=0;return forward;}
            return 0;
        }
        if(down){pending=down;since=now;}
        return 0;
    }
};
// Latched radial with a neutral center and explicit confirmation. Opening and
// closing own their input until release, so the same click cannot boost/fire.
struct SayingsWheel {
    bool open=false,consuming=false,opened=false;
    int selected=-1,play=-1;
    bool ready=false,chordHeld=false,confirmHeld=false,releaseGate=false;
    uint64_t chordAt=0;
    void reset(){*this={};}
    void update(bool chord,bool confirm,bool cancel,float x,float y,bool valid,uint64_t now,bool chordPartHeld=false) {
        play=-1;opened=false;
        if(!valid||!std::isfinite(x)||!std::isfinite(y)){reset();return;}
        const bool neutral=!chord&&!chordPartHeld&&!confirm&&!cancel&&std::hypot(x,y)<.25f;
        if(!ready){ready=neutral;consuming=!neutral;confirmHeld=confirm;return;}
        if(releaseGate){if(neutral)releaseGate=false;consuming=true;confirmHeld=confirm;return;}
        const bool edge=confirm&&!confirmHeld;confirmHeld=confirm;
        if(chord&&!chordHeld)chordAt=now;
        if(chord&&chordAt&&now>=chordAt&&now-chordAt>=150) {
            open=!open;opened=open;selected=-1;chordAt=0;
            if(!open)releaseGate=true;
        }
        if(!chord)chordAt=0;
        chordHeld=chord;
        consuming=open||chord||releaseGate;
        if(!open)return;
        if(cancel){open=false;releaseGate=true;consuming=true;return;}
        const float radius=std::hypot(x,y);
        if(radius>.50f) {
            constexpr float tau=6.28318530718f;
            float angle=std::atan2(x,y);if(angle<0)angle+=tau;
            const int candidate=static_cast<int>(std::floor(angle/(tau/8)+.5f))%8;
            // Retain a wedge through a small boundary wobble.
            float delta=angle-static_cast<float>(selected)*(tau/8);
            delta=std::atan2(std::sin(delta),std::cos(delta));
            if(selected<0||std::fabs(delta)>tau/16+.06f)selected=candidate;
        }
        if(edge&&!chord&&!opened&&selected>=0) {
            play=selected;open=false;releaseGate=true;consuming=true;
        }
    }
};
}
