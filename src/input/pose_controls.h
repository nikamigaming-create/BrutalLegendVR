#pragma once
#include "touch_controls.h"
#include "../bridge/blvr_xr_pose_bridge.h"
#include <cstring>

namespace BLVR {
inline void SetPoseInput(blvr_xr_bridge::PoseBridge& frame,TouchInput input,float value) {
    using namespace blvr_xr_bridge;
    auto& l=frame.controllers[0];auto& r=frame.controllers[1];
    const auto button=[&](auto& c,uint32_t bit){if(value>.5f)c.buttons|=bit;else c.buttons&=~bit;};
    switch(input) {
    case TI::A:button(r,ControllerPrimaryClick);break;case TI::B:button(r,ControllerSecondaryClick);break;
    case TI::X:button(l,ControllerPrimaryClick);break;case TI::Y:button(l,ControllerSecondaryClick);break;
    case TI::LeftClick:button(l,ControllerThumbstickPressed);break;case TI::RightClick:button(r,ControllerThumbstickPressed);break;
    case TI::Menu:button(l,ControllerMenuClick);button(r,ControllerMenuClick);break;
    case TI::LeftTrigger:l.trigger=value;break;case TI::RightTrigger:r.trigger=value;break;
    case TI::LeftGrip:l.squeeze=value;break;case TI::RightGrip:r.squeeze=value;break;
    case TI::LeftUp:l.thumbstickY=value;break;case TI::LeftDown:l.thumbstickY=-value;break;
    case TI::LeftLeft:l.thumbstickX=-value;break;case TI::LeftRight:l.thumbstickX=value;break;
    case TI::RightUp:r.thumbstickY=value;break;case TI::RightDown:r.thumbstickY=-value;break;
    case TI::RightLeft:r.thumbstickX=-value;break;case TI::RightRight:r.thumbstickX=value;break;
    case TI::None:break;
    }
}
inline TouchControls TouchFromPose(const blvr_xr_bridge::PoseBridge& frame) {
    using namespace blvr_xr_bridge;
    const auto& l=frame.controllers[0];const auto& r=frame.controllers[1];
    TouchControls t{};
    t.lx=l.thumbstickX;t.ly=l.thumbstickY;t.rx=r.thumbstickX;t.ry=r.thumbstickY;
    t.lt=l.trigger;t.rt=r.trigger;t.lg=l.squeeze;t.rg=r.squeeze;
    t.a=(r.buttons&ControllerPrimaryClick)!=0;t.b=(r.buttons&ControllerSecondaryClick)!=0;
    t.x=(l.buttons&ControllerPrimaryClick)!=0;t.y=(l.buttons&ControllerSecondaryClick)!=0;
    t.leftClick=(l.buttons&ControllerThumbstickPressed)!=0;t.rightClick=(r.buttons&ControllerThumbstickPressed)!=0;
    t.menu=((l.buttons|r.buttons)&ControllerMenuClick)!=0;
    t.hostRadial=(r.activeFlags&HostRadialMetadata)!=0;t.hostAccept=(r.activeFlags&HostAcceptMetadata)!=0;
    t.buildRadial=(r.activeFlags&BuildRadialMetadata)!=0;
    t.hostSayings=(r.activeFlags&HostSayingsMetadata)!=0;
    t.shoulderReach=(r.activeFlags&ShoulderReachMetadata)!=0;
    return t;
}
inline uint32_t PackRadialAxes(float x,float y) {
    const auto quantize=[](float v){return static_cast<int16_t>(std::clamp(v,-1.f,1.f)*32767.f);};
    return uint32_t(uint16_t(quantize(x)))|(uint32_t(uint16_t(quantize(y)))<<16);
}
inline void UnpackRadialAxes(uint32_t packed,float& x,float& y) {
    x=float(static_cast<int16_t>(packed&0xffff))/32767.f;y=float(static_cast<int16_t>(packed>>16))/32767.f;
}
}
