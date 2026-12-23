#include "../src/openxr_host/physical_feedback.h"
#include "../src/openxr_host/axe_weight.h"
#include "../src/openxr_host/sayings_wheel.h"
#include <iostream>
#include <stdexcept>
using namespace blvr_xr_host;
static unsigned checks=0;
static void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
int main() {
    try {
        SayingsChord chord;
        check(chord.update(1,true,100)==0,"first sayings click leaks to boost");
        check(chord.update(3,true,170)==0,"staggered chord leaks");
        check(chord.update(2,true,400)==0,"partial chord release leaks to solo");
        check(chord.update(0,true,410)==0,"released chord replays native action");
        check(chord.update(2,true,500)==0&&chord.update(0,true,530)==2,"standalone tap is lost");
        check(chord.update(0,true,580)==2&&chord.update(0,true,591)==0,"tap replay is unbounded");
        check(chord.update(1,true,600)==0&&chord.update(1,true,750)==1,"single held click never forwards");
        check(chord.update(1,false,760)==0,"tracking loss retains deferred input");
        SayingsWheel sayings;
        auto quote=[&](bool chord,bool confirm,bool cancel,float x,float y,uint64_t tick,bool valid=true){sayings.update(chord,confirm,cancel,x,y,valid,tick);};
        quote(true,true,false,0,1,1);
        check(!sayings.open&&sayings.consuming,"startup held inputs opened sayings");
        quote(false,false,false,0,0,2);
        quote(true,false,false,0,0,10);
        check(!sayings.open&&sayings.consuming,"opening chord leaks into native gameplay");
        quote(true,false,false,0,0,160);
        check(sayings.open&&sayings.opened&&sayings.selected==-1,"hold does not open neutral sayings wheel");
        quote(true,false,false,0,0,500);
        check(sayings.open&&!sayings.opened,"held opening chord retriggers");
        quote(false,false,false,0,0,501);
        quote(false,true,false,0,0,502);
        check(sayings.open&&sayings.play==-1,"neutral confirm plays arbitrary saying");
        for(int wedge=0;wedge<8;++wedge) {
            const float angle=static_cast<float>(wedge)*.785398163f;
            quote(false,false,false,std::sin(angle),std::cos(angle),510+wedge);
            check(sayings.selected==wedge,"sayings wedge and label disagree");
        }
        quote(false,true,false,0,0,600);
        check(!sayings.open&&sayings.play==7&&sayings.consuming,"confirm does not select one saying");
        quote(false,true,false,0,0,601);
        check(sayings.play==-1&&sayings.consuming,"held confirm repeats or leaks to gameplay");
        sayings.update(false,false,false,0,0,true,601,true);
        check(sayings.releaseGate&&sayings.consuming,"one held opening click releases into boost or solo");
        quote(false,false,false,0,0,602);quote(false,false,false,0,0,603);
        check(!sayings.consuming,"release fails to return gameplay control");
        quote(true,false,false,0,0,610);quote(true,false,false,0,0,760);
        quote(false,false,true,0,1,761);
        check(!sayings.open&&sayings.play==-1&&sayings.consuming,"cancel plays a saying or leaks");
        quote(false,false,false,0,0,762);quote(true,true,false,0,1,800,false);
        quote(true,true,false,0,1,1000);
        check(!sayings.open,"tracking recovery opens wheel from held chord");
        quote(false,false,false,NAN,0,1001);
        check(!sayings.open&&!sayings.ready,"invalid axis survives sayings reset");
        for(unsigned hand=0;hand<2;++hand) {
            ShoulderGrab grab;
            const float x=hand==1?.23f:-.23f;
            const unsigned weapon=hand==1?1:2;
            auto step=[&](float z,float grip,bool valid=true,bool enabled=true,unsigned selected=0) {
                return grab.update(x,-.16f,z,grip,valid,enabled,hand,selected);
            };
            check(step(-.4f,0)==0,"idle equips");
            check(step(.08f,0)==0&&grab.cue==1,"socket entry cue");
            check(step(.08f,1)==0&&grab.cue==2,"fresh grip must arm without equipping");
            check(step(-.4f,1)==weapon&&grab.cue==3,"forward draw selects correct shoulder weapon");
            check(step(-.4f,1,true,true,weapon)==weapon&&grab.cue==0,"held draw repeats");
            check(step(.08f,1,true,true,weapon)==weapon,"return to socket stows prematurely");
            check(step(.08f,0,true,true,weapon)==0&&grab.cue==4,"release at matching socket must stow");
            step(.08f,1);step(.08f,1,false);
            check(step(-.4f,1)==0,"tracking recovery with held grip draws");
            step(-.4f,0);step(.08f,1);step(.08f,1,true,false);
            check(step(-.4f,1)==0,"menu exit retains armed draw");
            step(-.4f,0);step(.08f,1);step(.08f,0);
            check(step(-.4f,0)==0,"released grab draws later");
            check(grab.update(-x,-.16f,.08f,1,true,true,hand,0)==0,"opposite shoulder equips");
            check(step(NAN,1)==0&&!grab.ready,"invalid shoulder coordinate survives");
        }
        for(float rate:{45.f,72.f,90.f,120.f}) {
            // Handle and blade tip as points on one lever, eased like an arm.
            const float dt=1/rate;
            struct Lever {
                AxeSwing swing;float dt,hand,tip;bool overhead;int strikes=0;
                void place(float degrees,float radius,float (&p)[3]) const {
                    const float a=degrees*3.14159265f/180;
                    p[0]=overhead?0:radius*std::sin(a);p[1]=overhead?radius*std::sin(a):0;p[2]=-radius*std::cos(a);
                }
                void move(float from,float to,float seconds) {
                    const int steps=(std::max)(1,static_cast<int>(seconds/dt+.5f));
                    float lastHand[3],lastTip[3];place(from,hand,lastHand);place(from,tip,lastTip);
                    for(int i=1;i<=steps;++i) {
                        const float u=static_cast<float>(i)/static_cast<float>(steps),angle=from+(to-from)*u*u*(3-2*u);
                        float h[3],t[3],dh[3],d[3];place(angle,hand,h);place(angle,tip,t);
                        for(int k=0;k<3;++k){dh[k]=h[k]-lastHand[k];d[k]=t[k]-lastTip[k];lastHand[k]=h[k];lastTip[k]=t[k];}
                        if(swing.update(d,dh,dt))++strikes;
                    }
                }
                void rest(float seconds){const float zero[3]{};for(int i=0;i<static_cast<int>(seconds/dt+.5f);++i)if(swing.update(zero,zero,dt))++strikes;}
            };
            for(bool overhead:{false,true})for(float flick:{8.f,15.f,30.f,45.f}) {
                Lever wrist{{},dt,.07f,1.35f,overhead};wrist.rest(.2f);wrist.move(20,20-flick,.12f);wrist.rest(.2f);
                check(!wrist.strikes,"wrist flick attacks");
            }
            for(float seconds:{.20f,.25f,.35f,.45f,.60f}) {
                Lever forehand{{},dt,.5f,1.78f,false};forehand.rest(.1f);forehand.move(70,-60,seconds);forehand.rest(.2f);
                check(forehand.strikes==1,"committed forehand must strike exactly once");
                Lever sweep{{},dt,.5f,1.78f,false};sweep.move(85,-95,seconds);sweep.rest(.2f);
                check(sweep.strikes==1,"a full sweep must strike exactly once");
                Lever compact{{},dt,.35f,1.63f,false};compact.move(35,-35,seconds*.6f);
                check(compact.strikes==1,"compact seated swing does not strike");
                Lever uppercut{{},dt,.5f,1.78f,true};uppercut.move(-75,40,seconds);
                check(uppercut.strikes==1,"uppercut does not strike");
            }
            for(float pause:{0.f,.02f,.05f,.15f})for(float seconds:{.30f,.40f}) {
                Lever chain{{},dt,.5f,1.78f,false};
                for(int i=0;i<4;++i){chain.move(i%2?-60.f:70.f,i%2?70.f:-60.f,seconds);chain.rest(pause);}
                check(chain.strikes==4,"chained blows are dropped or doubled");
            }
            Lever chop{{},dt,.5f,1.78f,true};chop.move(-15,100,.35f);
            check(!chop.strikes,"overhead wind-up attacks");
            chop.move(100,-20,.30f);check(chop.strikes==1,"overhead chop after a wind-up does not strike once");
            chop.rest(.1f);chop.move(-20,45,.5f);check(chop.strikes==1,"returning to guard attacks");
            Lever idle{{},dt,.5f,1.78f,false};
            for(int i=0;i<6;++i){idle.move(-35,35,1.f);idle.move(35,-35,1.f);}
            check(!idle.strikes,"slowly waving the axe attacks");
            AxeSwing bad;const float jump[3]{0,0,-45*dt},step[3]{0,0,-10*dt};
            check(!bad.update(step,step,dt)&&bad.active&&!bad.update(jump,jump,dt)&&!bad.active,"tracking jump attacks");
            check(!bad.update(step,step,.2f)&&!bad.active,"long frame attacks");
            const float invalid[3]{NAN,0,0};check(!bad.update(invalid,step,dt)&&!bad.active,"invalid motion survives");
            Lever soft{{},dt,.5f,1.78f,false},hard{{},dt,.5f,1.78f,false};
            soft.move(70,-60,.60f);hard.move(70,-60,.20f);
            check(hard.swing.power>soft.swing.power&&hard.swing.power<=1&&soft.swing.power>=0,"harder swing is not stronger");

            // Heft: bounded, never overshooting, exact at rest, and optional.
            using namespace DirectX;
            const auto poseAt=[](float degrees,float x) {
                blvr_xr_bridge::Pose p{};XMFLOAT4 q;XMStoreFloat4(&q,XMQuaternionRotationAxis(XMVectorSet(0,1,0,0),degrees*XM_PI/180));
                p.orientation[0]=q.x;p.orientation[1]=q.y;p.orientation[2]=q.z;p.orientation[3]=q.w;p.position[0]=x;return p;
            };
            const auto yaw=[](const blvr_xr_bridge::Pose& p){return 2*std::atan2(p.orientation[1],p.orientation[3])*180/XM_PI;};
            const auto worstLag=[&](bool both,bool struck) {
                AxeWeight weight;float worst=0;auto p=poseAt(0,0);weight.apply(p,dt,1,both);
                for(float t=0;t<.30f;t+=dt) {
                    if(struck&&t>.14f&&t<.14f+dt)weight.impact(1);
                    const float target=t*400;p=poseAt(target,t);weight.apply(p,dt,1,both);
                    const float lag=target-yaw(p);check(lag>-.05f&&t-p.position[0]>-.0005f,"axe overshoots the hand");
                    worst=(std::max)(worst,lag);
                }
                float previous=1000;
                for(float t=0;t<.6f;t+=dt) {
                    p=poseAt(120,.3f);weight.apply(p,dt,1,both);const float left=std::fabs(120-yaw(p));
                    check(left<=previous+.05f,"axe wobbles while settling");previous=left;
                }
                check(previous<.1f&&std::fabs(p.position[0]-.3f)<.0005f,"axe never settles on the hand");
                return worst;
            };
            const float one=worstLag(false,false),two=worstLag(true,false),hit=worstLag(false,true);
            check(one>5&&one<=AxeWeight::MaxAngle*180/XM_PI+.1f,"one-handed heft is absent or unbounded");
            check(two<one*.7f,"second hand does not steady the axe");
            check(hit>one+3&&hit<=AxeWeight::StopAngle*180/XM_PI+.1f,"impact does not hold the axe or is unbounded");
            AxeWeight off;auto exact=poseAt(0,0);off.apply(exact,dt,0,false);exact=poseAt(50,.1f);off.impact(1);off.apply(exact,dt,0,false);
            check(std::fabs(yaw(exact)-50)<.01f&&exact.position[0]==.1f,"zero weight still lags");
            AxeWeight moved;auto far=poseAt(0,0);moved.apply(far,dt,1,false);far=poseAt(90,2);moved.apply(far,dt,1,false);
            check(std::fabs(yaw(far)-90)<.01f&&far.position[0]==2,"recentre drags the axe across the room");
        }
        ImpactListener contact;
        check(contact.update(.8f,1000)==0,"unrelated rumble is an impact");
        contact.update(0,1010);contact.attacked(1020);
        check(contact.update(.6f,1200)>.5f&&contact.update(.6f,1210)==0,"landed blow is missed or repeats");
        contact.update(0,1220);check(contact.update(.6f,1230)==0,"one attack lands twice");
        contact.update(0,1240);contact.attacked(1250);check(contact.update(.6f,1950)==0,"late rumble is an impact");
        FeedbackPulse pulse;pulse.trigger(.8f,100,100);
        check(pulse.sample(99)==0&&pulse.sample(100)==.8f,"haptic start");
        check(pulse.sample(150)>.2f&&pulse.sample(150)<.8f,"haptic decay");
        check(pulse.sample(200)==0&&pulse.sample(1000)==0,"haptic lease expires");
        std::cout<<"PASS "<<checks<<" shoulder, swing, haptic and sayings checks\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
