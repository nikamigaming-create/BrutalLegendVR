#include "../src/openxr_host/physical_feedback.h"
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
        for(float dt:{1.f/72,1.f/90,1.f/120}) {
            WeightedSwing swing;
            for(int i=0;i<10;++i)check(!swing.update(0,dt),"rest attacks");
            check(!swing.update(.025f,dt),"small wrist flick attacks");
            bool struck=false;
            for(int i=0;i<5;++i)struck=swing.update(.04f,dt)||struck;
            check(struck,"committed arc does not attack");
            for(int i=0;i<20;++i)check(!swing.update(.04f,dt),"swing repeats without recovery");
            for(int i=0;i<10;++i)swing.update(0,dt);
            check(!swing.update(.3f,dt)&&!swing.armed,"tracking jump attacks");
            check(!swing.update(.1f,.2f),"long frame attacks");
            for(int i=0;i<10;++i)swing.update(0,dt);
            for(int i=0;i<45;++i)check(!swing.update(dt*.8f,dt),"slow movement attacks");
            check(!swing.update(.04f,dt),"old travel contributes to a later flick");
        }
        FeedbackPulse pulse;pulse.trigger(.8f,100,100);
        check(pulse.sample(99)==0&&pulse.sample(100)==.8f,"haptic start");
        check(pulse.sample(150)>.2f&&pulse.sample(150)<.8f,"haptic decay");
        check(pulse.sample(200)==0&&pulse.sample(1000)==0,"haptic lease expires");
        std::cout<<"PASS "<<checks<<" shoulder, swing, haptic and sayings checks\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
