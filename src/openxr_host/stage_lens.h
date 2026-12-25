#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>

namespace blvr_xr_host {
// Turns the stage's linear light into the picture an eye sees: lamp beams
// through smoke, glow round hot things, ink round shapes, then display colour.
class StageLens {
    template<class T> using ComPtr=Microsoft::WRL::ComPtr<T>;
public:
    struct Look {
        DirectX::XMFLOAT4X4 viewProjection,shadow;
        DirectX::XMFLOAT3 eye;float time=0;
        DirectX::XMFLOAT4 power{}; // lamps, fire, moving heads
        float flash=0,fury=0;
        bool onStage=true; // the album table is a photograph: no smoke, ink or grading
    };
    void create(ID3D11Device*);
    // Aim drawing at the linear picture, sized to match this eye.
    void open(ID3D11DeviceContext*,unsigned width,unsigned height);
    ID3D11DepthStencilView* depth() const {return depthView_.Get();}
    void develop(ID3D11DeviceContext*,ID3D11RenderTargetView* output,ID3D11ShaderResourceView* shadowMap,const Look&);
private:
    static constexpr unsigned Glows=5;
    struct Plate {ComPtr<ID3D11RenderTargetView> target;ComPtr<ID3D11ShaderResourceView> view;unsigned width=0,height=0;};
    Plate plate(unsigned width,unsigned height,unsigned samples=1) const;
    void pass(ID3D11DeviceContext*,ID3D11PixelShader*,ID3D11RenderTargetView*,unsigned width,unsigned height,ID3D11ShaderResourceView*,bool add=false);
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11VertexShader> cover_;
    ComPtr<ID3D11PixelShader> resolve_,smoke_,shrink_,spread_,print_;
    ComPtr<ID3D11Buffer> constants_;
    ComPtr<ID3D11SamplerState> smooth_,compare_;
    ComPtr<ID3D11BlendState> add_;
    ComPtr<ID3D11DepthStencilView> depthView_;ComPtr<ID3D11ShaderResourceView> depthPicture_;
    Plate scene_,flat_,fog_,glow_[Glows];
};
}
