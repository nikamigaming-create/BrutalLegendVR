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
    static constexpr float LayTime=3.9f,IdleTime=4.88f,OpenTime=1.3f,GatefoldTime=1.f,ZoomTime=3.95f,ArriveTime=3.6f;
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
    float held=0,answered=0; // answered: how bright the light was when the player met it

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
                answered=invitation();enter(Lifting);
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
                    // It also takes a moment, however far the hand has got.
                    hand.swell=(std::max)(hand.swell,(std::min)(smooth((lift-.012f)/.065f),hand.swell+dt*2.2f));
                    hand.follow=(std::max)(hand.follow,(std::min)(smooth((lift-.015f)/.12f),hand.follow+dt*3));
                    if(!hand.lifted&&lift>.03f){hand.lifted=true;cues[side]|=CuePeel;}
                }
                // A small lift, a sleeping controller or a rest on the table
                // must not strand anybody: in time the hand comes along.
                const float patience=hand.lifted?3.f:hands[1-side].skin>=1?6.f:15.f;
                if(time>patience) {hand.swell=(std::min)(1.f,hand.swell+dt*1.4f);hand.follow=(std::min)(1.f,hand.follow+dt*1.2f);}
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
            if(touched||time>12){answered=glow();enter(Opening);}
        } else if(phase==Opening&&time>=OpenTime)enter(Gatefold);
        else if(phase==Gatefold&&time>=GatefoldTime)enter(Zoom);
        else if(phase==Zoom&&time>=ZoomTime)enter(Arrive);
        else if(phase==Arrive) {
            for(float beat:Beats)if(time>=beat&&time-dt<beat){cues[0]|=CueBeat;cues[1]|=CueBeat;}
            if(time>=ArriveTime)enter(Done);
        }
    }
    // Light round the filmed hands asks for the player's, and fades once met.
    float invitation() const {return phase==Invite?smooth(time/1.2f):phase==Lifting?answered*(1-smooth(time/.6f)):0.f;}
    // PRESS START lights up under the player's hand and dies away once pressed.
    float glow() const {return phase==Cover?smooth(time/1.2f):phase==Opening?answered*(1-smooth(time/.4f)):0.f;}
    // The cover swings right over while the album slides across to make room.
    float swing() const {return phase==Opening?smooth(time/OpenTime):phase>Opening?1.f:0.f;}
    // The drawn sleeve gives way to the film that starts from the same picture.
    static constexpr float HandOver=.3f;
    float sleeve() const {return phase==Opening||phase==Gatefold?1.f:phase==Zoom?1-smooth(time/HandOver):0.f;}
    // The gatefold leaves the table, turns to face the player and closes round.
    float rise() const {return phase==Zoom?smooth((time-HandOver)/2.f):phase>Zoom?1.f:0.f;}
};
}
