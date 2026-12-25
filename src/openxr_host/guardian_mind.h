#pragma once
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace blvr_xr_host {
// How the Guardian of Metal behaves in the first room. He strolls in, keeps an
// eye on you, and has only so much patience for being poked. Pure decisions in
// room metres; the body that acts them out lives in stage_guardian.cpp.
struct GuardianMind {
    enum Act : unsigned { Breathe, Walk, Wave, Shrug, Sulk, Horns, Acts };
    enum Cue : unsigned { CueNone=0, CuePoked=1, CueShadesTaken=2, CueHorns=4 };
    enum class Shades { Worn, Held, Returning };
    struct Senses {
        DirectX::XMFLOAT3 head{0,1.7f,0};
        DirectX::XMFLOAT3 hand[2]{};bool tracked[2]{},grip[2]{};
        DirectX::XMFLOAT3 shades{}; // where his sunglasses were last drawn
        bool film=false;            // a story film is on the screen
    };
    static constexpr float WingsX=-4.6f,WingsZ=-2.4f,MarkX=-.90f,MarkZ=-.86f;
    static constexpr float Pace=.95f,Fade=.35f,Body=.27f,Tall=2.05f,Reach=.17f;
    static constexpr float Patience=7,Borrow=10,ShadesFly=.4f,HornsBlast=1.1f;

    std::array<float,Acts> length{};   // seconds, from his own clips
    Act act=Breathe,before=Breathe;float time=0,beforeTime=0;
    float x=WingsX,z=WingsZ,heading=.6f;
    float leanX=0,leanZ=0,leanSpeedX=0,leanSpeedZ=0; // a sprung upper body, radians
    float gazeYaw=0,gazePitch=0;
    float fury=0;                      // how hard the stage answers, 1 fading to 0
    Shades shades=Shades::Worn;unsigned holder=0;float shadesTime=0;
    unsigned cues[2]{};
    unsigned pokes=0;

    void enter() {const auto known=length;*this={};length=known;}
    // Back in the room for a story film: he is already standing there.
    void attend() {enter();x=MarkX;z=MarkZ;arrived_=true;}
    float blend() const {return (std::min)(1.f,time/Fade);}

    void update(float dt,const Senses& s) {
        cues[0]=cues[1]=0;
        if(!(dt>0)||dt>.25f)return;
        time+=dt;beforeTime+=dt;calm_+=dt;
        if(calm_>Patience)pokes=0;
        fury=(std::max)(0.f,fury-dt*.45f);
        if(act==Horns&&!blasted_&&time>=HornsBlast){blasted_=true;fury=1;cues[0]|=CueHorns;cues[1]|=CueHorns;}
        move(dt,s);borrowed(dt,s);touched(dt,s);look(dt,s);
        if(act!=Walk&&act!=Breathe&&time>=length[act]-Fade)play(Breathe);
        // A stiff spring that overshoots once or twice, like a man shoved.
        leanSpeedX+=(-90*leanX-7*leanSpeedX)*dt;leanSpeedZ+=(-90*leanZ-7*leanSpeedZ)*dt;
        leanX+=leanSpeedX*dt;leanZ+=leanSpeedZ*dt;
    }
private:
    bool arrived_=false,blasted_=false;
    bool inside_[2]{},gripped_[2]{true,true};
    DirectX::XMFLOAT3 lastHand_[2]{};bool lastTracked_[2]{};
    float calm_=0,wait_=0;

    void play(Act next){before=act;beforeTime=time;act=next;time=0;blasted_=false;}
    static float turned(float from,float to,float most) {
        const float gap=std::remainder(to-from,DirectX::XM_2PI);return from+std::clamp(gap,-most,most);
    }
    void move(float dt,const Senses& s) {
        if(arrived_) {
            const float facing=s.film?std::atan2(-x,-3.1f-z):std::atan2(s.head.x-x,s.head.z-z);
            heading=turned(heading,facing,1.8f*dt);
            // He gives ground rather than let the player stand inside him.
            const float dx=x-s.head.x,dz=z-s.head.z,gap=std::sqrt(dx*dx+dz*dz);
            if(gap<.62f&&gap>.01f){const float step=(std::min)(.62f-gap,1.2f*dt);x+=dx/gap*step;z+=dz/gap*step;}
            return;
        }
        if((wait_+=dt)<1.4f)return;
        if(act!=Walk)play(Walk);
        const float dx=MarkX-x,dz=MarkZ-z,gap=std::sqrt(dx*dx+dz*dz);
        heading=turned(heading,std::atan2(dx,dz),2.6f*dt);
        const float step=(std::min)(gap,Pace*dt);
        if(gap>.001f){x+=dx/gap*step;z+=dz/gap*step;}
        if(gap<=.03f){arrived_=true;play(Wave);}
    }
    void borrowed(float dt,const Senses& s) {
        shadesTime+=dt;
        for(unsigned hand=0;hand<2;++hand) {
            const auto& at=s.hand[hand];const float dx=at.x-s.shades.x,dy=at.y-s.shades.y,dz=at.z-s.shades.z;
            const bool closes=s.grip[hand]&&!gripped_[hand];gripped_[hand]=s.grip[hand];
            if(shades==Shades::Worn&&arrived_&&s.tracked[hand]&&closes&&dx*dx+dy*dy+dz*dz<Reach*Reach) {
                shades=Shades::Held;holder=hand;shadesTime=0;cues[hand]|=CueShadesTaken;play(Shrug);
            }
        }
        if(shades==Shades::Held&&(!s.tracked[holder]||!s.grip[holder]||shadesTime>Borrow)) {
            if(shadesTime>Borrow)play(Horns); // long enough: he calls them home
            shades=Shades::Returning;shadesTime=0;
        }
        if(shades==Shades::Returning&&shadesTime>=ShadesFly)shades=Shades::Worn;
    }
    void touched(float dt,const Senses& s) {
        for(unsigned hand=0;hand<2;++hand) {
            const auto& at=s.hand[hand];const auto was=lastHand_[hand];const bool known=lastTracked_[hand]&&s.tracked[hand];
            lastHand_[hand]=at;lastTracked_[hand]=s.tracked[hand];
            const float dx=at.x-x,dz=at.z-z;
            const bool inside=s.tracked[hand]&&dx*dx+dz*dz<Body*Body&&at.y>.2f&&at.y<Tall;
            const bool lands=inside&&!inside_[hand];inside_[hand]=inside;
            if(!known||!lands||(shades==Shades::Held&&holder==hand))continue;
            const float vx=(at.x-was.x)/dt,vz=(at.z-was.z)/dt,speed=std::sqrt(vx*vx+vz*vz);
            if(speed<.15f||speed>12)continue; // resting a hand on him is not a poke
            const float shove=(std::min)(speed,3.f)*(.55f+.45f*at.y/Tall)/speed;
            leanSpeedX+=vx*shove;leanSpeedZ+=vz*shove;
            cues[hand]|=CuePoked;calm_=0;
            if(act==Horns||act==Walk)continue;
            ++pokes;play(pokes>=3?Horns:pokes==2?Sulk:Shrug);
            if(pokes>=3)pokes=0;
        }
    }
    void look(float dt,const Senses& s) {
        const DirectX::XMFLOAT3 at=s.film?DirectX::XMFLOAT3{0,2.1f,-3.1f}:shades==Shades::Held?s.hand[holder]:s.head;
        const float dx=at.x-x,dz=at.z-z,flat=(std::max)(.2f,std::sqrt(dx*dx+dz*dz));
        const float yaw=std::clamp(std::remainder(std::atan2(dx,dz)-heading,DirectX::XM_2PI),-1.1f,1.1f);
        const float pitch=std::clamp(std::atan2(1.95f-at.y,flat),-.5f,.6f),ease=1-std::exp(-6*dt);
        gazeYaw+=(yaw-gazeYaw)*ease;gazePitch+=(pitch-gazePitch)*ease;
    }
};
}
