#pragma once
#include <cstdint>
namespace BLVR {
bool VrPrompts_Init();
// A live, owned tutorial movie with captured text. This is presentation state;
// it does not alter the game's cinematic/pause state or dismiss the card.
bool VrPrompts_IsTutorialActive();
void VrPrompts_Publish(uint64_t epoch);
}
