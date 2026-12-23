#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace blvr_xr_host {
// The first minute: the game's own film plays on a life-size table. The player
// lays both hands on the filmed pair, lifts them out of the picture as solid
// hands, opens the album and is pulled through its artwork onto the stage.
// Pure timing and gesture logic; drawing lives in opening_stage.cpp.
struct AlbumOpening {
    enum Phase { Lay, Idle, Invite, Lifting, Cover, Opening, Gatefold, Zoom, Arrive, Done };
    enum Cue : unsigned { CueNone=0, CueBound=1, CuePeel=2, CueTouch=4, CueBeat=8, CueTransformed=16 };
    // Metres on the table: x right, z toward the player, height above it. A
    // 31.5 cm LP fixes the film's true size.
    static constexpr float Width=.672f,Height=.378f;
    static constexpr float PalmX=.272f,PalmZ=.078f;
    static constexpr float LayTime=3.9f,IdleTime=4.88f,OpenTime=1.06f,GatefoldTime=1.f,ZoomTime=3.95f,ArriveTime=3.6f;
    static constexpr float Beats[3]{.35f,1.05f,1.75f};
    struct Input { bool tracked=false; float x=0,z=0,height=1; };
    struct Hand {
        bool bound=false,lifted=false;
        float rest=0,follow=0,swell=0,skin=0; // picture -> yours, flat -> solid, film -> Eddie
    };
    Phase phase=Done;
    float time=0;
    std::array<Hand,2> hands{};
    unsigned cues[2]{};
    float held=0;

    static float smooth(float v) {v=std::clamp(v,0.f,1.f);return v*v*(3-2*v);}
    void start() {*this={};enter(Lay);}
    void finish() {*this={};}
    void enter(Phase next) {phase=next;time=0;}
    bool active() const {return phase!=Done;}
    bool onTable() const {return phase<Arrive;}
    bool handsYours() const {return phase>=Cover;}
    // Which film is on the table, and where in it.
    bool filmHeld() const {return phase==Invite||phase==Lifting;}
    float power(unsigned light) const { // stage circuits slam on one at a time
        if(phase==Done)return 1;
        if(phase!=Arrive||light>2)return phase==Arrive?1.f:0.f;
        const float t=time-Beats[light];
        return t<0?0.f:t<.05f?t/.05f*1.7f:1+.7f*std::exp(-(t-.05f)*5);
    }
    void update(float dt,const std::array<Input,2>& input,bool skip) {
        cues[0]=cues[1]=0;
        if(!active()||!(dt>=0)||dt>.25f)return;
        time+=dt;
        if(skip&&phase<Arrive) {
            for(auto& hand:hands)hand={true,true,0,1,1,1};
            enter(Arrive);return;
        }
        if(phase==Lay&&time>=LayTime)enter(Idle);
        else if(phase==Idle&&time>=IdleTime)enter(Invite);
        else if(phase==Invite) {
            // Forgiving at first, and more so with time: a short reach, a real
            // desk in the way or a low chair must never trap anybody here.
            const float ease=std::clamp((time-9)/8,0.f,1.f);
            const float reach=.12f+.5f*ease,above=.10f+.7f*ease;
            bool placed=true;
            for(int side=0;side<2;++side) {
                const auto& p=input[side];
                const float x=p.x-(side?PalmX:-PalmX),z=p.z-PalmZ;
                placed=placed&&p.tracked&&x*x+z*z<reach*reach&&p.height<above&&p.height>-.35f;
            }
            held=placed?held+dt:0;
            if(held>.45f) {
                for(int side=0;side<2;++side) {
                    hands[side]={};hands[side].bound=true;hands[side].rest=input[side].height;cues[side]|=CueBound;
                }
                enter(Lifting);
            }
        } else if(phase==Lifting) {
            bool complete=true;
            for(int side=0;side<2;++side) {
                auto& hand=hands[side];const auto& p=input[side];
                if(p.tracked) {
                    hand.rest=(std::min)(hand.rest,p.height);
                    const float lift=p.height-hand.rest;
                    // Peeling only ever goes forward, so a wobble cannot push
                    // the hand back into the photograph.
                    hand.swell=(std::max)(hand.swell,smooth((lift-.012f)/.065f));
                    hand.follow=(std::max)(hand.follow,smooth((lift-.015f)/.12f));
                    if(!hand.lifted&&lift>.03f){hand.lifted=true;cues[side]|=CuePeel;}
                }
                // One hand free and the other lost or idle: bring it along.
                const float other=hands[1-side].skin;
                if(other>=1&&time>6) {hand.swell=(std::min)(1.f,hand.swell+dt*1.4f);hand.follow=(std::min)(1.f,hand.follow+dt*1.2f);}
                if(hand.follow>=1&&hand.swell>=1) {
                    const float before=hand.skin;
                    hand.skin=(std::min)(1.f,hand.skin+dt/1.9f);
                    if(before<1&&hand.skin>=1)cues[side]|=CueTransformed;
                }
                complete=complete&&hand.skin>=1;
            }
            if(complete&&time>1)enter(Cover);
        } else if(phase==Cover) {
            bool touched=false;
            for(int side=0;side<2;++side) {
                const auto& p=input[side];
                if(time>.5f&&p.tracked&&std::fabs(p.x+.01f)<.17f&&std::fabs(p.z)<.17f&&p.height<.065f&&p.height>-.12f) {
                    touched=true;cues[side]|=CueTouch;
                }
            }
            if(touched||time>12)enter(Opening);
        } else if(phase==Opening&&time>=OpenTime)enter(Gatefold);
        else if(phase==Gatefold&&time>=GatefoldTime)enter(Zoom);
        else if(phase==Zoom&&time>=ZoomTime)enter(Arrive);
        else if(phase==Arrive) {
            for(float beat:Beats)if(time>=beat&&time-dt<beat){cues[0]|=CueBeat;cues[1]|=CueBeat;}
            if(time>=ArriveTime)enter(Done);
        }
    }
    // The gatefold leaves the table, turns to face the player and closes round.
    float rise() const {return phase==Zoom?smooth(time/2.1f):phase>Zoom?1.f:0.f;}
};
}
