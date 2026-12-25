#pragma once
#include "../bridge/blvr_rig_bridge.h"
#include "../bridge/blvr_ui_bridge.h"

namespace BLVR {
// The native chase camera targets the mount while driving. Resolve its rider
// through CoMount instead of treating the vehicle skeleton as Eddie.
void* PlayerViewRig_ResolveActor(void* cameraActor);
// Boss cameras can target Eddie even while he is driving. Resolve the mount
// from CoPlayer's carrier handle and verify the reciprocal CoMount rider.
void* PlayerViewRig_ResolveMount(void* playerActor);
// A bounded edit of the player's render snapshot; simulation and shadow
// snapshots are left alone. Begin returns the anatomical eye midpoint in a
// level root frame, excluding combat animation bob and tilt.
bool PlayerViewRig_Begin(void* scene, void* playerActor, float eyeWorld[3], bool mounted=false);
// Collection must use the same anatomical seat/root policy as stereo rendering.
bool PlayerViewRig_ReadLiveEyeAnchor(void* playerActor,bool mounted,float eyeWorld[3]);
// What each hand has hold of in the car, in world space: the middle of the thing
// under the hand, its thickness, and the way it runs if it is a bar.
struct CarHold {bool held=false;float at[3]{},along[3]{},radius=0;};
struct CarHolds {CarHold hand[2];};
bool PlayerViewRig_TrackedPalm(const blvr_xr_bridge::RigFrame&,const float headWorld[16],int hand,float palm[3]);
bool PlayerViewRig_ApplyTracked(const blvr_xr_bridge::RigFrame&,const float headWorld[16],bool nativeDrivingPose=false,bool wheelGrip=true,const CarHolds& holds={});
void PlayerViewRig_PublishRenderedUi(uint64_t sourceFrame,uint64_t poseFrame,
    int64_t displayTime,uint64_t epoch,const float headWorld[16],bool mounted);
bool PlayerViewRig_ReadTracked(uint64_t frame,int64_t displayTime,uint64_t epoch,
                              blvr_xr_bridge::RigFrame&);
// Only available while the exact stereo scene owns its tracked weapon edit.
// The source matrix is the original render packet, never a simulation pose.
struct TrackedWeaponAttachment {
    float nativeWorld[16]{},trackedWorld[16]{};
    uint32_t handle=0xffffffffu;
    uint64_t poseFrame=0,epoch=0;
    int64_t displayTime=0;
};
bool PlayerViewRig_ReadWeaponAttachment(uint32_t handle,void* scene,
    uint64_t poseFrame,int64_t displayTime,uint64_t epoch,TrackedWeaponAttachment&);
// A visual particle is born on the simulation thread, before its eventual
// render packet exists. Retain only the last successfully submitted weapon
// pose for that birth; later frames must not drag its world-space history.
void PlayerViewRig_PublishEffectPose(uint64_t sourceFrame);
bool PlayerViewRig_ReadEffectBirthPose(uint32_t weapon,uintptr_t actor,uint64_t now,
                                     TrackedWeaponAttachment&);
void PlayerViewRig_End();
// blvr_ui_bridge AxeMissing/GuitarMissing, from Eddie's inventory slots. Zero
// whenever that inventory was not read recently: never deny on a guess.
uint32_t PlayerViewRig_MissingWeapons();
bool PlayerViewRig_IsEditedSnapshot(const void* snapshot);
// Exact matched closed geometry only; native face/hair retain their hidden
// palette. Available during the current tracked stereo render transaction.
bool PlayerViewRig_ReadNeckSkin(uint64_t skeletonSignature,float output[12]);
void PlayerViewRig_SetNeckGeometrySignature(uint64_t skeletonSignature);
}
