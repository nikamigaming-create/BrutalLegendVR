#pragma once
#include "player_view_rig.h"

namespace BLVR {
// Puts the player's hands on the shifter of the car they are driving. Begin
// moves the lever in this stereo render only; End gives the packet back.
struct ShifterHand {
    bool closed=false,tracked=false;
    float palm[3]{};                     // world space
};
ShifterGrip CarShifter_Begin(void* scene,void* car,const ShifterHand (&hands)[2],bool nitroButton);
void CarShifter_End();
// For the input thread. Both are false once the car stops being drawn.
struct ShifterInput {bool nitro=false,rightHandBusy=false;};
ShifterInput CarShifter_Input();
}
