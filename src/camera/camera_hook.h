#pragma once
#include <cstdint>

namespace BLVR {
bool CameraHook_IsBuildUiOpen();
bool CameraHook_IsBuildStageUpgradeSelected();

bool CameraHook_Init();
void CameraHook_Shutdown();
void CameraHook_OnPresent();
bool CameraHook_IsActive();
bool CameraHook_IsCinematic();
// The game's own pause menu is up, over the world or over a paused film.
bool CameraHook_IsPaused();
bool CameraHook_CanPaceRenderQueue();
bool CameraHook_IsStereoRender();
bool CameraHook_GetViewMatrix(float outMatrix[16]);
bool CameraHook_GetWorldMatrix(float outMatrix[16]);
bool CameraHook_GetViewCorrectionMatrix(float outMatrix[16]);
void CameraHook_SetNativeBodyHead(float x, float y, float z);
void CameraHook_SetNativeBodyHeadLocal(float x, float y, float z);
void CameraHook_SetNativeBodyHeadFromSceneOffset(float x, float y, float z);
uint32_t CameraHook_GetUpdateCount();
uint32_t CameraHook_GetGameplayRenderCount();
uint64_t CameraHook_GetStereoSourceFrame();
unsigned CameraHook_GetRenderedActivity();
// Native frontend/loading work can Present from a second thread. It must not
// advance the active world's XR transaction or contend for its pacing timer.
bool CameraHook_IsAuxiliaryPresent();
void CameraHook_ResetProfiler();
unsigned CameraHook_GetSoloNextNote();

} // namespace BLVR
