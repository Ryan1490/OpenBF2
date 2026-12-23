// [CHOSEN, not recovered] Names of the portable D3DX functions (Platform/Gfx/Metal/D3DX*.cpp) in the Windows build
// with Direct3D 11: D3dxDispatch.cpp owns the D3DX names and calls these. Force-included into those files.
#pragma once
// before the D3D9 headers: both sides define D3DCOLORVALUE, and only this order is accepted
#include <windows.h>
#include <wincodec.h>
#define D3DXAssembleShader bf2d9_D3DXAssembleShader
#define D3DXComputeBoundingBox bf2d9_D3DXComputeBoundingBox
#define D3DXComputeBoundingSphere bf2d9_D3DXComputeBoundingSphere
#define D3DXComputeNormals bf2d9_D3DXComputeNormals
#define D3DXConvertMeshSubsetToSingleStrip bf2d9_D3DXConvertMeshSubsetToSingleStrip
#define D3DXCreateBox bf2d9_D3DXCreateBox
#define D3DXCreateBuffer bf2d9_D3DXCreateBuffer
#define D3DXCreateCylinder bf2d9_D3DXCreateCylinder
#define D3DXCreateLine bf2d9_D3DXCreateLine
#define D3DXCreateMesh bf2d9_D3DXCreateMesh
#define D3DXCreateMeshFVF bf2d9_D3DXCreateMeshFVF
#define D3DXCreatePolygon bf2d9_D3DXCreatePolygon
#define D3DXCreateRenderToSurface bf2d9_D3DXCreateRenderToSurface
#define D3DXCreateSphere bf2d9_D3DXCreateSphere
#define D3DXCreateTexture bf2d9_D3DXCreateTexture
#define D3DXCreateTextureFromFileExA bf2d9_D3DXCreateTextureFromFileExA
#define D3DXCreateTextureFromFileInMemory bf2d9_D3DXCreateTextureFromFileInMemory
#define D3DXCreateTorus bf2d9_D3DXCreateTorus
#define D3DXFillTexture bf2d9_D3DXFillTexture
#define D3DXFilterTexture bf2d9_D3DXFilterTexture
#define D3DXFloat32To16Array bf2d9_D3DXFloat32To16Array
#define D3DXGetImageInfoFromFileA bf2d9_D3DXGetImageInfoFromFileA
#define D3DXGetImageInfoFromFileInMemory bf2d9_D3DXGetImageInfoFromFileInMemory
#define D3DXGetShaderVersion bf2d9_D3DXGetShaderVersion
#define D3DXLoadSurfaceFromMemory bf2d9_D3DXLoadSurfaceFromMemory
#define D3DXLoadSurfaceFromSurface bf2d9_D3DXLoadSurfaceFromSurface
#define D3DXMatrixInverse bf2d9_D3DXMatrixInverse
#define D3DXMatrixLookAtLH bf2d9_D3DXMatrixLookAtLH
#define D3DXMatrixMultiply bf2d9_D3DXMatrixMultiply
#define D3DXMatrixOrthoLH bf2d9_D3DXMatrixOrthoLH
#define D3DXMatrixRotationZ bf2d9_D3DXMatrixRotationZ
#define D3DXMatrixTranspose bf2d9_D3DXMatrixTranspose
#define D3DXSaveSurfaceToFileA bf2d9_D3DXSaveSurfaceToFileA
#define D3DXSaveTextureToFileA bf2d9_D3DXSaveTextureToFileA
#define D3DXCreateTextureFromFileInMemoryEx bf2d9_D3DXCreateTextureFromFileInMemoryEx
// the renderer's D3D9 and D3DX headers, so that the port files' own subset headers add nothing
#include <d3dx9.h>
