#pragma once
#include "player_view_rig.h"

namespace BLVR {
// Puts the player's hands on the car they are driving: either on the shifter,
// the left on the rim of the wheel. Begin moves the lever in this stereo render
// only; End gives the packet back.
struct CarHand {
    bool closed=false,tracked=false;
    float palm[3]{};                     // world space
};
CarHolds CarControls_Begin(void* scene,void* car,const CarHand (&hands)[2],bool nitroButton);
void CarControls_End();
// For the input thread. Both are false once the car stops being drawn.
struct CarInput {bool nitro=false,rightHandBusy=false;};
CarInput CarControls_Input();
}
