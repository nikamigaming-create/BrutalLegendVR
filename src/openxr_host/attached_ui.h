#pragma once
#include "eddie_lobby.h"
#include "../bridge/blvr_ui_bridge.h"
#include <algorithm>
#include <array>
#include <vector>

namespace blvr_xr_host {
inline bool hasNativePauseControls(const uint8_t* bgra,uint32_t width,uint32_t height) {
    if(!bgra||width<16||height<16)return false;
    unsigned occupied=0,total=0,left=0,right=0,rows=0,firstRow=height,lastRow=0;
    // The verified pause page keeps its navigation row in the upper central
    // band. The native idle logo is elsewhere and cannot replace these pixels.
    for(unsigned y=0;y<height/7;y+=4) {
      unsigned rowOccupied=0;
      for(unsigned x=width/6;x<width*5/6;x+=4) {
        ++total;const auto* pixel=bgra+(size_t(y)*width+x)*4;
        if(pixel[3]>220&&(std::max)({pixel[0],pixel[1],pixel[2]})>160) {
            ++occupied;++rowOccupied;
            if(x<width/3)++left;
            if(x>width*2/3)++right;
        }
      }
      if(rowOccupied>=3) {++rows;firstRow=(std::min)(firstRow,y);lastRow=y;}
    }
    // The retail idle animation slides the row offscreen. Horizontal border
    // fragments remain bright across its full width; require both text rows
    // before replacing the last complete pause image and its crop.
    return occupied>total/50&&left>2&&right>2&&rows>height/70&&
        lastRow>=firstRow&&lastRow-firstRow>height/12;
}
// Status is hidden during ordinary play. Raising the left forearm towards
// the eyes reveals it; hysteresis prevents small tracking changes flickering.
class LeftArmHudVisibility {
    bool visible_=false;
    uint64_t candidateSince_=0;
public:
    void reset() {visible_=false;candidateSince_=0;}
    bool update(const XrPosef& head,const UiMounts& mounts,uint64_t now) {
        if(!(mounts.validMask&(1u<<LeftForearm))) {visible_=false;candidateSince_=0;return false;}
        const auto& arm=mounts.poses[LeftForearm];
        const float dx=head.position.x-arm.position.x,dy=head.position.y-arm.position.y,dz=head.position.z-arm.position.z;
        const float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
        const auto& q=arm.orientation;
        const XrVector3f normal{2*(q.x*q.z+q.w*q.y),2*(q.y*q.z-q.w*q.x),1-2*(q.x*q.x+q.y*q.y)};
        const float facing=distance>.001f?(normal.x*dx+normal.y*dy+normal.z*dz)/distance:0;
        const bool candidate=distance>.20f&&distance<(visible_?.85f:.65f)&&
            dy<(visible_?.40f:.28f)&&facing>(visible_?.45f:.70f);
        if(!candidate){visible_=false;candidateSince_=0;return false;}
        if(!candidateSince_||now<candidateSince_)candidateSince_=now;
        if(now-candidateSince_>=150)visible_=true;
        return visible_;
    }
};
struct AttachedUiPanel {
    UiMount mount = AbovePalm;
    XrVector4f uv{0,0,1,1};
    float width = .66f, height = .37125f;
    XrVector3f localOffset{};
    // Belongs upright in front of the player: the game has stopped the world
    // until this card is answered, so it must never hide on a wrist.
    bool ahead = false;
};

inline XrVector3f rotateUiVector(const XrQuaternionf& q,const XrVector3f& v) {
    const XrVector3f t{2*(q.y*v.z-q.z*v.y),2*(q.z*v.x-q.x*v.z),2*(q.x*v.y-q.y*v.x)};
    return {v.x+q.w*t.x+q.y*t.z-q.z*t.y,v.y+q.w*t.y+q.z*t.x-q.x*t.z,v.z+q.w*t.z+q.x*t.y-q.y*t.x};
}
inline XrPosef attachedUiPanelPose(const AttachedUiPanel& panel,const XrPosef& mount) {
    auto pose=mount;const auto offset=rotateUiVector(mount.orientation,panel.localOffset);
    pose.position.x+=offset.x;pose.position.y+=offset.y;pose.position.z+=offset.z;
    return pose;
}

// A loading movie paints the whole canvas solid. Menus, HUD and solo vignettes
// always leave see-through pixels, so they can never be mistaken for one.
inline bool coversWholeView(const uint8_t* bgra,uint32_t width,uint32_t height) {
    if(!bgra||width<16||height<16)return false;
    unsigned solid=0,samples=0;
    for(uint32_t y=4;y<height;y+=12)for(uint32_t x=4;x<width;x+=12) {
        ++samples;solid+=bgra[(size_t(y)*width+x)*4+3]>=250;
    }
    return solid*100u>=samples*99u;
}

// The game stopped the world to show a card (tutorials do this mid-fight).
inline bool stoppedForCard(uint32_t flags) {
    return (flags&blvr_ui_bridge::LoadingCover)&&!(flags&(blvr_ui_bridge::PauseMenu|
        blvr_ui_bridge::SoloRadial|blvr_ui_bridge::SoloNotes|blvr_ui_bridge::BuildRadial));
}

// Gameplay pixels go to an anatomical/weapon attachment. The one exception is
// a card the world is waiting on, which stands still ahead of the player. Transparent margins are cropped using
// alpha, never a color key. Source aspect is retained by each physical panel.
inline std::vector<AttachedUiPanel> layoutAttachedUi(const uint8_t* bgra,
    uint32_t width,uint32_t height,uint32_t flags) {
    std::vector<AttachedUiPanel> output;
    if(!bgra||!width||!height) return output;
    const auto append=[&](UiMount mount,unsigned left,unsigned right,float meters,
                          unsigned top=0,unsigned bottom=0) {
        if(!bottom)bottom=height;
        unsigned x0=right,y0=bottom,x1=left,y1=top;
        for(unsigned y=top;y<bottom;++y) for(unsigned x=left;x<right;++x)
            if(bgra[(size_t(y)*width+x)*4+3]>12) {
                x0=(std::min)(x0,x);x1=(std::max)(x1,x+1);
                y0=(std::min)(y0,y);y1=(std::max)(y1,y+1);
            }
        if(x0>=x1||y0>=y1) return;
        // Quantized margins avoid tiny glyph/antialiasing changes resizing a
        // screen. Solo interaction uses this same crop to map touches back.
        x0=(std::max)(left,(x0/32)*32);y0=(std::max)(top,(y0/32)*32);
        x1=(std::min)(right,((x1+31)/32)*32);y1=(std::min)(bottom,((y1+31)/32)*32);
        AttachedUiPanel panel;
        panel.mount=mount;panel.width=meters;
        panel.height=meters*float(y1-y0)/float(x1-x0);
        if(panel.height>.52f) {panel.width*=.52f/panel.height;panel.height=.52f;}
        panel.uv={float(x0)/width,float(y0)/height,float(x1)/width,float(y1)/height};
        output.push_back(panel);
    };
    if(flags&blvr_ui_bridge::BuildRadial) {
        // Stage recruitment is a native command menu, separate from solos.
        // Keep its complete queue and selected-unit text on the palm panel.
        append(AbovePalm,0,width,.70f);
    } else if(flags&(blvr_ui_bridge::SoloRadial|blvr_ui_bridge::SoloNotes)) {
        append(GuitarHeadstock,0,width,.52f);
        if((flags&blvr_ui_bridge::SoloRadial)&&!output.empty()) {
            // The native direction needle extends outside its dial. Give the
            // dial/description a stable viewport so moving that needle cannot
            // resize the touch surface or fling content off the instrument.
            auto& panel=output[0];panel.uv={.23f,.10f,.77f,.83f};
            panel.width=.62f;panel.height=.62f*(.73f*height)/(.54f*width);
        } else if((flags&blvr_ui_bridge::SoloNotes)&&!output.empty()) {
            // The native solo adds a translucent full-screen vignette. Its
            // alpha is not a content bound. Keep the authored title/three-lane
            // note track readable on the headstock instead of shrinking it
            // inside the original desktop-sized dark surround.
            auto& panel=output[0];panel.uv={.24f,.07f,.77f,.34f};
            panel.width=.72f;panel.height=.72f*(.27f*height)/(.53f*width);
        }
    } else {
        unsigned center=0;
        for(unsigned y=height/8;y<height*7/8;y+=4)
            for(unsigned x=width/4;x<width*3/4;x+=4)
                if(bgra[(size_t(y)*width+x)*4+3]>32) ++center;
        // Native pause/tutorial cards occupy the central display. Sparse
        // gameplay information stays on the left arm and left palm.
        const bool ahead=stoppedForCard(flags);
        const bool popup=ahead||center>width*height/16/512;
        if(popup) {
            // Native pause combines its controls and distant objectives in
            // one desktop canvas. Empty space between them must not shrink
            // the controls to wristwatch size. Keep every occupied band,
            // joining nearby lines and splitting only large transparent gaps.
            std::vector<std::array<unsigned,2>> bands;
            unsigned first=height,last=0;
            for(unsigned y=0;y<height;++y) {
                bool occupied=false;
                for(unsigned x=0;x<width&&!occupied;++x)
                    occupied=bgra[(size_t(y)*width+x)*4+3]>12;
                if(!occupied)continue;
                if(first!=height&&y-last>height/5) {
                    bands.push_back({first,last+1});first=height;
                }
                if(first==height)first=y;
                last=y;
            }
            if(first!=height)bands.push_back({first,last+1});
            for(size_t i=0;i<bands.size();++i) {
                const unsigned top=i?((bands[i-1][1]+bands[i][0])/2):0;
                const unsigned bottom=i+1<bands.size()?((bands[i][1]+bands[i+1][0])/2):height;
                append(AbovePalm,0,width,i?.48f:.70f,top,bottom);
            }
            // A complete native menu is wider than a wrist status display.
            // Give it room above the left palm: screen-right shifts inward,
            // and negative screen-normal moves it farther from the viewer.
            // The offset follows the exact rendered mount in each eye; it is
            // neither fitted independently per eye nor locked to the head.
            float centerY=0;
            for(size_t i=0;i<output.size();++i) {
                if(i)centerY-=(output[i-1].height+output[i].height)*.5f+.035f;
                output[i].localOffset={.20f,centerY,-.30f};
            }
            if(ahead) {
                // One scale for the whole canvas keeps every card's text the
                // same comfortable size, however small its crop.
                constexpr float Canvas=1.9f;
                const float aspect=static_cast<float>(height)/width;
                for(auto& panel:output) {
                    panel.ahead=true;
                    panel.width=Canvas*(panel.uv.z-panel.uv.x);
                    panel.height=Canvas*aspect*(panel.uv.w-panel.uv.y);
                    panel.localOffset={Canvas*((panel.uv.x+panel.uv.z)*.5f-.5f),
                        Canvas*aspect*(.5f-(panel.uv.y+panel.uv.w)*.5f),0};
                }
            }
        }
        else {
            append(LeftForearm,0,width/4,.26f);
            append(AbovePalm,width/4,width*3/4,.60f);
            const auto prior=output.size();
            append(LeftForearm,width*3/4,width,.26f);
            if(output.size()!=prior)output.back().localOffset={0,-.18f,0};
        }
    }
    return output;
}
}
