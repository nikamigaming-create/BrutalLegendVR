#include "../src/camera/car_shifter.h"
#include "../src/camera/gear_shifter.h"
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace BLVR { void Log(const char*,...) {} }
using namespace BLVR;
static void Check(bool okay,const char* what) {if(!okay){std::fprintf(stderr,"FAIL: %s\n",what);std::exit(1);}}
template<class T> static void Put(void* p,unsigned off,T v) {std::memcpy(static_cast<uint8_t*>(p)+off,&v,sizeof(v));}

static void Lever() {
    constexpr float frame=1.f/90;
    GearShifter shifter;
    GearShifter::Hand hands[2];
    const auto run=[&](int frames,bool button=false){for(int i=0;i<frames;++i)shifter.update(hands,button,frame);};

    hands[1]={true,.5f,0};run(5);
    Check(!shifter.held(),"a fist closed out of reach grabbed the lever");
    hands[1].distance=.05f;run(5);
    Check(!shifter.held(),"a fist already closed (on the wheel) picked the lever up in passing");

    hands[1].closed=false;run(2);hands[1]={true,.05f,.1f};run(20);
    Check(shifter.holder()==1&&shifter.angle()<.001f,"taking the knob off centre moved the lever");
    hands[1].angle=.1f+GearShifter::Travel*.5f;run(20);
    Check(!shifter.engaged(),"half a pull fired the nitro");
    hands[1].angle=.1f+GearShifter::Travel;run(20);
    Check(shifter.engaged()&&std::fabs(shifter.angle()-GearShifter::Travel)<.002f,"a full pull did not fire the nitro");
    hands[1].angle=.1f+GearShifter::Travel*3;run(20);
    Check(shifter.angle()<=GearShifter::Travel,"the lever went through its stop");
    hands[1].angle=.1f+GearShifter::Travel*.5f;run(20);
    Check(shifter.engaged(),"the nitro chattered around its trigger point");
    hands[1].closed=false;run(1);
    Check(!shifter.held()&&!shifter.engaged(),"letting go left the nitro burning");
    run(120);Check(shifter.angle()<.002f,"the lever did not spring back");

    run(1,true);run(12);
    Check(shifter.angle()>GearShifter::Travel*.85f,"a tap of the nitro button did not throw the lever");
    Check(!shifter.engaged(),"the button's own throw fired the nitro a second time");
    run(120);Check(shifter.angle()<.002f,"the lever stayed thrown after the button");
}

static void Car() {
    const uintptr_t base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint8_t car[0x68]{},mesh[0xb0]{},skeleton[0x28]{},animation[0x54]{},resource[0x50]{},scene[0x1160]{},snapshot[0x138]{},palette[8]{};
    const char names[]="Chassis\0Shifter\0";
    uint32_t identifiers[]={0,0,8,0};
    float skin[2][12]{},original[2][12];
    for(auto& bone:skin){bone[0]=bone[5]=bone[10]=1;bone[7]=.1f;}  // riding .1 m up on its springs
    std::memcpy(original,skin,sizeof(skin));
    // Facing along world +x, ten metres out.
    const float world[16]={0,0,-1,0, 0,1,0,0, 1,0,0,0, 10,2,-3,1};
    uint8_t* entries[]={snapshot};
    Put(car,0x24,skeleton);Put(car,0x38,mesh);Put(mesh,0,base+0xa9796c);Put(skeleton,0,base+0xaf8b00);
    Put(skeleton,0x24,animation);Put(animation,4,resource);Put(resource,8,names);Put(resource,0x14,2u);Put(resource,0x18,identifiers);
    Put(scene,0x1100,64u);Put(scene,0x1108,entries);Put(snapshot,0,base+0xab18b4);Put(snapshot,0xe0,mesh);
    std::memcpy(snapshot+0x70,world,sizeof(world));Put(snapshot,0x134,palette);Put(palette,0,skin);Put(palette,4,uint16_t(2));

    const float knob[3]={10-.404f,2+1.447f+.1f,-3+.023f};
    ShifterHand hands[2];
    ShifterGrip grip=CarShifter_Begin(scene,car,hands,false);
    Check(grip.hand==-1,"nobody is holding the lever");
    for(int k=0;k<3;++k)Check(std::fabs(grip.knob[k]-knob[k])<.001f,"the knob is where the car's model puts it");
    Check(std::memcmp(skin,original,sizeof(skin))==0,"a lever at rest is drawn exactly as the game drew it");

    hands[1].tracked=hands[1].closed=true;std::memcpy(hands[1].palm,knob,sizeof(knob));
    grip=CarShifter_Begin(scene,car,hands,false);
    Check(grip.hand==1&&CarShifter_Input().rightHandBusy,"the right hand takes the knob and leaves the wheel");
    for(int i=0;i<12;++i) {
        Sleep(16);hands[1].palm[0]=knob[0]-.30f;                   // haul it back towards the seat
        grip=CarShifter_Begin(scene,car,hands,false);
    }
    Check(CarShifter_Input().nitro,"hauling the lever back asks the game for nitro");
    Check(grip.knob[0]<knob[0]-.2f&&std::fabs(grip.knob[2]-knob[2])<.001f,"the knob comes back with the hand, in the lever's plane");
    Check(std::memcmp(skin[0],original[0],sizeof(skin[0]))==0,"only the lever moves, never the car");
    Check(std::memcmp(skin[1],original[1],sizeof(skin[1]))!=0,"the lever is drawn where the hand put it");
    CarShifter_End();
    Check(std::memcmp(skin,original,sizeof(skin))==0,"the car's packet is given back untouched");

    Check(CarShifter_Begin(scene,nullptr,hands,false).hand==-1,"on foot there is no lever");
    Sleep(260);Check(!CarShifter_Input().nitro&&!CarShifter_Input().rightHandBusy,"leaving the car lets go of the nitro");
    Put(snapshot,0xe0,car);
    Check(CarShifter_Begin(scene,car,hands,false).hand==-1&&std::memcmp(skin,original,sizeof(skin))==0,"another entity's packet is never edited");
}
int main() {Lever();Car();std::puts("PASS car shifter");}
