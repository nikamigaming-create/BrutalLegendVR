#pragma once
#include "album_opening.h"
#include <d3d11.h>
#include <DirectXMath.h>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace blvr_xr_host {
struct StageMesh {
    ID3D11Buffer* vertices=nullptr;ID3D11Buffer* indices=nullptr;unsigned count=0;
    ID3D11ShaderResourceView* texture=nullptr;ID3D11ShaderResourceView* bump=nullptr;ID3D11ShaderResourceView* gloss=nullptr;
    DirectX::XMFLOAT4 color{1,1,1,1};DirectX::XMFLOAT3 shine{};
    DirectX::XMFLOAT4X4 world{};bool skinned=false;
};
struct StageView {
    DirectX::XMFLOAT4X4 room,table,viewProjection;
    DirectX::XMFLOAT3 eye;
    float time=0;bool pressed=false;
    ID3D11ShaderResourceView* menu=nullptr;
    ID3D11Buffer* palette=nullptr;ID3D11Buffer* contactPalette=nullptr;
    const AlbumOpening* show=nullptr;
    const std::vector<StageMesh>* rig=nullptr;
    DirectX::XMFLOAT2 shadow[2]{};float lift[2]{}; // each palm over the table
    // A film watched from the seat: where its screen hangs, and how much of the
    // player's hands is Eddie (1) rather than their own (0).
    const DirectX::XMFLOAT4X4* screen=nullptr;float eddie=1,flash=0,filmCrop=1;
    // Somebody else in the room, and how hard the stage is answering him.
    const std::vector<StageMesh>* guest=nullptr;ID3D11Buffer* guestPalette=nullptr;float fury=0;
    unsigned frame=0; // both eyes of one frame share a shadow map
};
// Concert stage built from the player's own copy of the game, and the album
// table that leads to it. Absent local data simply leaves the older room.
class OpeningStage {
public:
    OpeningStage();~OpeningStage();
    bool load(ID3D11Device*,ID3D11DeviceContext*,const std::filesystem::path& data,const std::filesystem::path& art,std::string& failure);
    bool ready() const;
    bool filmsReady() const;
    void restart();
    // Advance the films once per frame. A live player never waits for a late
    // picture; a rehearsal waits, so that every run shows the same one.
    void play(const AlbumOpening&,float time,bool live);
    void render(ID3D11RenderTargetView*,unsigned width,unsigned height,const StageView&);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
