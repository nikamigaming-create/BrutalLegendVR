#include "../src/openxr_host/physical_feedback.h"
#include "../src/openxr_host/guitar_neck.h"
#include "../src/openxr_host/movie_seat.h"
#include "../src/openxr_host/axe_weight.h"
#include "../src/openxr_host/sayings_wheel.h"
#include "../src/openxr_host/album_opening.h"
#include "../src/openxr_host/guardian_mind.h"
#include <limits>
#include <iostream>
#include <random>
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
            MovieSeat seat;const float dt=1/rate;int sat=0,left=0;float last=1;bool smooth=true;
            const auto run=[&](bool film,float seconds) {
                for(int i=0;i<static_cast<int>(seconds/dt+.5f);++i) {
                    const float before=seat.active()?seat.pull():1;seat.update(film,dt);sat+=seat.sat;left+=seat.left;
                    const float now=seat.active()?seat.pull():1;smooth=smooth&&std::fabs(now-before)<.09f;last=now;
                }
            };
            run(false,1);check(!sat&&!seat.active()&&seat.eddie()==1,"seat opens without a film");
            run(true,2);check(sat==1&&last==0&&seat.eddie()==0,"film does not reach its seat");
            run(false,.3f);run(true,.3f);run(false,.2f);run(true,2);
            check(sat==1&&!left&&last==0,"a gap between two films throws the player out");
            run(false,2);check(left==1&&!seat.active()&&seat.eddie()==1,"film end does not return to Eddie");
            run(true,.2f);run(false,1);check(sat==2&&left==2,"skipped film strands the player");
            check(smooth,"film transition jumps");
            seat.update(true,NAN);seat.update(true,9);check(seat.level<.1f,"stall skips the film transition");
        }
        {
            // A new game: Eddie has neither weapon until he picks them up.
            OwnedWeapons owned;
            for(int i=0;i<90;++i)owned.update(true,true,1.f/90);
            check(owned.allow(1)==0&&owned.allow(2)==0,"a weapon Eddie never picked up can be drawn");
            check(owned.allow(0)==0&&owned.has(0),"empty hands count as a missing weapon");
            owned.update(false,true,1.f/90);
            check(owned.allow(1)==1&&owned.allow(2)==0,"picking up the axe does not free only the axe");
            owned.update(true,true,1.f/90);
            check(owned.allow(1)==1,"one unsettled frame knocks the axe out of his hand");
        }
        {
            // Right hand already gripping the axe; left takes the guitar.
            ShoulderGrab grabs[2];ChordGuard guard;
            const auto frame=[&](float z,float left,float right) {
                const bool blocked=guard.update(reachingOverShoulder(grabs),left>.65f&&right>.65f);
                const bool chord=!blocked&&left>.65f&&right>.65f;
                grabs[0].update(-.23f,-.16f,z,left,true,!chord,0,1);
                grabs[1].update(.3f,-.4f,-.5f,right,true,!chord,1,1);
                return chord;
            };
            bool fired=false;
            fired|=frame(-.4f,0,1);fired|=frame(.08f,0,1);fired|=frame(.08f,1,1);
            check(grabs[0].cue==2,"axe grip blocks taking the guitar");
            fired|=frame(-.1f,1,1);fired|=frame(-.4f,1,1);
            check(grabs[0].cue==3,"axe grip blocks drawing the guitar");
            for(int i=0;i<90;++i)fired|=frame(-.4f,1,1);
            check(!fired,"drawing with both hands closed fires an Earthshaker");
            frame(-.4f,0,1);
            check(frame(-.4f,1,1),"deliberate Earthshaker lost after a draw");
        }
        {
            NeckTake take;ChordGuard guard;
            const auto blocked=[&](bool left,bool right,bool atNeck) {
                return guard.update(take.update(left,right,atNeck,1.f/90),left&&right);
            };
            for(int i=0;i<30;++i)blocked(false,true,true);
            check(blocked(true,true,true),"taking the neck with the axe hand closed fires an Earthshaker");
            check(blocked(true,true,false),"carrying the guitar away from the neck fires an Earthshaker");
            check(!blocked(false,true,true),"letting go does not free the chord");
            blocked(false,false,true);
            for(int i=0;i<30;++i)check(!blocked(true,true,true),"squeezing both at the neck lost the Earthshaker");
        }
        {
            const auto neck=GuitarNeck::below(1.f);
            check(neck.distance(GuitarNeck::X,.5f,GuitarNeck::Z)<1e-6f,"a hand on the neck is not at the neck");
            check(std::fabs(neck.distance(GuitarNeck::X,neck.highest+.1f,GuitarNeck::Z)-.1f)<1e-5f,"the neck does not end at the headstock");
            check(neck.fret(GuitarNeck::Lowest)==0&&neck.fret(neck.highest)==12&&neck.fret(9.f)==12,"frets do not span the neck");
            check(GuitarNeck::below(-1000.f).highest>GuitarNeck::Lowest,"a guitar without a headstock has no neck");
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
        {
            // The album opening, played by people rather than by a robot.
            using Album=AlbumOpening;constexpr float dt=1.f/72;
            using Pair=std::array<Album::Input,2>;
            const auto palms=[](float dx,float dz,float left,float right) {
                Pair p;p[0]={true,-Album::PalmX+dx,Album::PalmZ+dz,left};p[1]={true,Album::PalmX+dx,Album::PalmZ+dz,right};return p;
            };
            const auto until=[&](Album& a,Album::Phase phase,const Pair& p,float limit,bool skip=false) {
                float t=0;for(;a.phase!=phase&&t<limit;t+=dt)a.update(dt,p,skip);return t;
            };
            const Pair away=palms(0,.2f,.35f,.35f);
            Album a;check(!a.active()&&a.power(0)==1&&a.power(2)==1,"a stage without an opening is dark");
            a.start();until(a,Album::Invite,away,12);
            check(a.phase==Album::Invite,"film never reaches the hands");
            for(float t=0;t<5;t+=dt)a.update(dt,away,false);
            check(a.phase==Album::Invite,"hands bind while still in the air");
            // Eight centimetres off, one palm on a controller's thickness.
            const Pair sloppy=palms(.05f,-.06f,.045f,.03f);
            check(until(a,Album::Lifting,sloppy,2)<.6f,"a loosely placed pair of hands is refused");
            check((a.cues[0]&Album::CueBound)&&(a.cues[1]&Album::CueBound),"placing hands is not felt");
            for(int i=0;i<200;++i)a.update(dt,palms(.05f+.004f*std::sin(i*.3f),-.06f,.045f+.004f*std::sin(i*.4f),.03f),false);
            check(a.hands[0].follow==0&&a.hands[1].follow==0,"a resting tremor peels the hands");
            // A slow four-second lift, with a wobble back down in the middle.
            float highest=0;bool peeled=false,reversed=false;
            for(float t=0;t<4;t+=dt) {
                const float y=.045f+.16f*Album::smooth(t/4)-.03f*std::exp(-(t-2)*(t-2)*20);
                a.update(dt,palms(.05f,-.06f,y,y-.015f),false);
                reversed=reversed||a.hands[0].follow<highest;highest=a.hands[0].follow;peeled=peeled||(a.cues[0]&Album::CuePeel);
            }
            check(peeled&&!reversed&&highest==1,"a slow lift does not peel smoothly to the end");
            check(until(a,Album::Cover,palms(.05f,-.06f,.21f,.20f),3)<2.5f,"hands never become Eddie's");
            check(a.handsYours(),"hands are not handed over");
            Pair touch=away;for(int i=0;i<40;++i)a.update(dt,touch,false);
            touch[1]={true,.06f,.05f,.03f};a.update(dt,touch,false);
            check(a.phase==Album::Opening&&(a.cues[1]&Album::CueTouch),"touching the album does not open it");
            until(a,Album::Arrive,away,10);check(a.phase==Album::Arrive&&a.power(0)==0&&a.power(2)==0,"stage is lit before the first beat");
            unsigned beats=0;float previous=0;bool ordered=true;
            for(int i=0;i<600&&a.active();++i){a.update(dt,away,false);if(a.cues[0]&Album::CueBeat)++beats;
                ordered=ordered&&!(a.power(2)>0&&a.power(1)<=0)&&!(a.power(1)>0&&a.power(0)<=0);previous=a.power(2);}
            check(beats==3&&ordered&&!a.active()&&previous>=1,"boom, boom, boom does not land in order");
            // Skipping from anywhere lands on the same stage.
            Album quick;quick.start();quick.update(dt,away,true);check(quick.phase==Album::Arrive&&quick.handsYours(),"trigger does not skip");
            // A desk in the way and arms that cannot reach: still never stuck.
            Album stuck;stuck.start();until(stuck,Album::Invite,away,12);
            check(until(stuck,Album::Lifting,palms(.25f,.2f,.40f,.40f),30)<19,"someone who cannot reach is trapped at the table");
            // One controller asleep after binding: the free hand brings it along.
            Album lost;lost.start();until(lost,Album::Invite,away,12);until(lost,Album::Lifting,palms(0,0,.02f,.02f),2);
            Pair one=palms(0,0,.25f,.25f);one[0].tracked=false;
            check(until(lost,Album::Cover,one,20)<14,"a sleeping controller strands the opening");
            check(until(lost,Album::Opening,away,20)<13,"an untouched album waits for ever");
            // However anybody moves, everybody gets to the stage.
            std::mt19937 random(11);const auto pick=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(random);};
            for(int player=0;player<4000;++player) {
                const float lift[2]{pick(0,.4f),pick(0,.4f)},pace=pick(.2f,5),late=pick(0,2),reach=pick(0,.6f),desk=pick(-.2f,.6f);
                const int asleep=player%5==0?player%2:-1;
                Album someone;someone.start();float clock=0,up=0;bool forward=true;
                while(someone.phase!=Album::Arrive&&clock<75) {
                    if(someone.phase==Album::Lifting)up+=dt;
                    Pair p=palms(0,0,0,0);
                    for(int side=0;side<2;++side) {
                        p[side].x+=reach*.7f;p[side].z+=reach*.7f;p[side].height=desk+lift[side]*Album::smooth((up-(side?late:0))/pace)+pick(-.004f,.004f);
                        p[side].tracked=!(someone.phase==Album::Lifting&&side==asleep)&&pick(0,1)<.98f;
                    }
                    const auto was=someone.hands;someone.update(dt,p,false);clock+=dt;
                    for(int side=0;side<2;++side)forward=forward&&(!was[side].bound||(someone.hands[side].swell>=was[side].swell&&someone.hands[side].follow>=was[side].follow&&someone.hands[side].skin>=was[side].skin));
                }
                check(clock<75,"a player never reaches the stage");check(forward,"a hand sinks back into the photograph");
            }
            // A stall or a bad clock cannot jump the story.
            Album stall;stall.start();stall.update(3,away,false);stall.update(std::numeric_limits<float>::quiet_NaN(),away,false);
            check(stall.phase==Album::Lay&&stall.time==0,"a loading hitch skips the film");
        }
        {
            using Guardian=GuardianMind;constexpr float dt=1.f/72;
            const auto fresh=[]{Guardian g;g.length={3,1.3f,2.5f,2.9f,4.2f,2.8f};return g;};
            const auto settle=[&](Guardian& g,Guardian::Senses s,float seconds){for(float t=0;t<seconds;t+=dt)g.update(dt,s);};
            // One brisk poke in the chest and away again.
            const auto poke=[&](Guardian& g){Guardian::Senses s;s.tracked[1]=true;unsigned felt=0;
                for(int i=0;i<=20;++i){const float t=.55f-.45f*std::sin(3.14159f*static_cast<float>(i)/20);s.hand[1]={g.x*(1-t),1.3f,g.z*(1-t)};g.update(dt,s);felt|=g.cues[1];}
                return (felt&Guardian::CuePoked)!=0;};
            const Guardian::Senses alone;
            auto g=fresh();settle(g,alone,1);check(g.x==Guardian::WingsX,"the Guardian does not wait in the wings");
            settle(g,alone,5.4f);check(std::fabs(g.x-Guardian::MarkX)<.05f&&std::fabs(g.z-Guardian::MarkZ)<.05f&&g.act==Guardian::Wave,"the Guardian does not arrive and wave");
            settle(g,alone,4);check(g.act==Guardian::Breathe,"the Guardian never settles");
            check(poke(g)&&g.act==Guardian::Shrug,"a poke is ignored");settle(g,alone,1);
            check(poke(g)&&g.act==Guardian::Sulk,"a second poke does not annoy him");settle(g,alone,1);
            check(poke(g)&&g.act==Guardian::Horns&&g.fury==0,"a third poke is forgiven");settle(g,alone,1.2f);
            check(g.fury>.8f,"the stage does not answer him");settle(g,alone,8);check(g.fury==0&&g.act==Guardian::Breathe,"the fire never dies down");
            poke(g);settle(g,alone,8);poke(g);check(g.act==Guardian::Shrug,"he holds a grudge");settle(g,alone,8);
            // His glasses come away in a closing hand and always go home.
            Guardian::Senses reach;reach.tracked[0]=true;reach.shades={g.x,1.95f,g.z+.1f};reach.hand[0]=reach.shades;reach.hand[0].x+=.4f;
            settle(g,reach,.1f);reach.hand[0]=reach.shades;reach.grip[0]=true;g.update(dt,reach);
            check(g.shades==Guardian::Shades::Held&&(g.cues[0]&Guardian::CueShadesTaken),"his glasses cannot be borrowed");
            reach.hand[0].x+=.5f;settle(g,reach,2);check(g.shades==Guardian::Shades::Held,"borrowed glasses slip away");
            auto dropped=g;reach.grip[0]=false;settle(dropped,reach,.6f);check(dropped.shades==Guardian::Shades::Worn,"dropped glasses do not return");
            reach.grip[0]=true;settle(g,reach,Guardian::Borrow-1);check(g.shades==Guardian::Shades::Worn&&g.act==Guardian::Horns,"stolen glasses are never called home");
            // Whatever anybody does, he stays himself.
            std::mt19937 random(7);const auto pick=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(random);};
            for(int player=0;player<400;++player) {
                g=fresh();if(player%3==0)g.attend();
                Guardian::Senses s;bool sane=true;
                for(int i=0;i<1500;++i) {
                    if(i%9==0) {
                        s.head={pick(-1.5f,1.5f),pick(1,1.9f),pick(-1.2f,1.5f)};s.film=pick(0,1)<.1f;s.shades={g.x,1.95f,g.z+.1f};
                        for(int hand=0;hand<2;++hand) {
                            s.tracked[hand]=pick(0,1)<.9f;s.grip[hand]=pick(0,1)<.5f;
                            s.hand[hand]=pick(0,1)<.3f?s.shades:DirectX::XMFLOAT3{g.x+pick(-.6f,.6f),pick(.3f,2.2f),g.z+pick(-.6f,.6f)};
                        }
                    }
                    g.update(i%311==310?3.f:dt,s);
                    sane=sane&&std::isfinite(g.x+g.z+g.heading+g.leanX+g.leanZ+g.gazeYaw+g.gazePitch)&&std::fabs(g.leanX)<1&&std::fabs(g.leanZ)<1&&
                        std::fabs(g.x)<5.5f&&std::fabs(g.z)<4&&g.act<Guardian::Acts&&g.blend()<=1;
                }
                check(sane,"rough handling breaks the Guardian");
                settle(g,alone,14);check(g.shades==Guardian::Shades::Worn&&g.act==Guardian::Breathe&&std::fabs(g.leanX)<.01f,"the Guardian does not recover");
            }
        }
        FeedbackPulse pulse;pulse.trigger(.8f,100,100);
        check(pulse.sample(99)==0&&pulse.sample(100)==.8f,"haptic start");
        check(pulse.sample(150)>.2f&&pulse.sample(150)<.8f,"haptic decay");
        check(pulse.sample(200)==0&&pulse.sample(1000)==0,"haptic lease expires");
        std::cout<<"PASS "<<checks<<" shoulder, swing, haptic, sayings and first-room checks\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
