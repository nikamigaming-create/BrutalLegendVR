#pragma once
#include "guardian_mind.h"
#include "opening_stage.h"
#include <memory>

namespace blvr_xr_host {
// The Guardian of Metal's body: the player's own copy of the model and acting,
// posed for the current frame from what his mind decided.
class StageGuardian {
public:
    struct Sight {
        GuardianMind::Senses senses;
        DirectX::XMFLOAT4X4 hand[2]; // grip poses in the room, to carry his shades by
    };
    StageGuardian();~StageGuardian();
    void load(ID3D11Device*,ID3D11DeviceContext*,const std::filesystem::path& file,float scale); // throws
    bool ready() const;
    GuardianMind& mind();
    DirectX::XMFLOAT3 shades() const; // where his sunglasses belong, in the room
    void update(float dt,Sight);
    const std::vector<StageMesh>& meshes() const;
    ID3D11Buffer* palette() const;
private:
    struct Body;std::unique_ptr<Body> body_;
};
}
