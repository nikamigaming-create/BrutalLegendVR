#pragma once
#include <d3d9.h>
namespace BLVR {
bool FirstPersonGeometry_Init();
void FirstPersonGeometry_Reset();
using NativeIndexedDraw=HRESULT(WINAPI*)(IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);
bool FirstPersonGeometry_Draw(IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT,NativeIndexedDraw,HRESULT&);
}
