// Generated: the other D3DX functions of D3dx9_25.def, each to d3dx9_25.dll (D3D9) or to the portable code (D3D11).

decltype(D3DXComputeBoundingBox) bf2d9_D3DXComputeBoundingBox;
HRESULT WINAPI D3DXComputeBoundingBox(const D3DXVECTOR3* first, DWORD n, DWORD stride, D3DXVECTOR3* lo, D3DXVECTOR3* hi)
{
    if (bf2gfx11::active()) return bf2d9_D3DXComputeBoundingBox(first, n, stride, lo, hi);
    return BF2_D3DX(D3DXComputeBoundingBox)(first, n, stride, lo, hi);
}

decltype(D3DXComputeBoundingSphere) bf2d9_D3DXComputeBoundingSphere;
HRESULT WINAPI D3DXComputeBoundingSphere(const D3DXVECTOR3* first, DWORD n, DWORD stride, D3DXVECTOR3* center, FLOAT* radius)
{
    if (bf2gfx11::active()) return bf2d9_D3DXComputeBoundingSphere(first, n, stride, center, radius);
    return BF2_D3DX(D3DXComputeBoundingSphere)(first, n, stride, center, radius);
}

decltype(D3DXComputeNormals) bf2d9_D3DXComputeNormals;
HRESULT WINAPI D3DXComputeNormals(ID3DXBaseMesh* mesh, const DWORD* adjacent)
{
    if (bf2gfx11::active()) return bf2d9_D3DXComputeNormals(mesh, adjacent);
    return BF2_D3DX(D3DXComputeNormals)(mesh, adjacent);
}

decltype(D3DXConvertMeshSubsetToSingleStrip) bf2d9_D3DXConvertMeshSubsetToSingleStrip;
HRESULT WINAPI D3DXConvertMeshSubsetToSingleStrip(ID3DXBaseMesh* meshIn, DWORD attribId, DWORD ibOptions, IDirect3DIndexBuffer9** out, DWORD* numIndices)
{
    if (bf2gfx11::active()) return bf2d9_D3DXConvertMeshSubsetToSingleStrip(meshIn, attribId, ibOptions, out, numIndices);
    return BF2_D3DX(D3DXConvertMeshSubsetToSingleStrip)(meshIn, attribId, ibOptions, out, numIndices);
}

decltype(D3DXCreateBox) bf2d9_D3DXCreateBox;
HRESULT WINAPI D3DXCreateBox(IDirect3DDevice9* d, FLOAT w, FLOAT h, FLOAT depth, ID3DXMesh** out, ID3DXBuffer** adjacency)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateBox(d, w, h, depth, out, adjacency);
    return BF2_D3DX(D3DXCreateBox)(d, w, h, depth, out, adjacency);
}

decltype(D3DXCreateBuffer) bf2d9_D3DXCreateBuffer;
HRESULT WINAPI D3DXCreateBuffer(DWORD n, ID3DXBuffer** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateBuffer(n, out);
    return BF2_D3DX(D3DXCreateBuffer)(n, out);
}

decltype(D3DXCreateCylinder) bf2d9_D3DXCreateCylinder;
HRESULT WINAPI D3DXCreateCylinder(IDirect3DDevice9* d, FLOAT r1, FLOAT r2, FLOAT length, UINT slices, UINT stacks, ID3DXMesh** out, ID3DXBuffer** adjacency)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateCylinder(d, r1, r2, length, slices, stacks, out, adjacency);
    return BF2_D3DX(D3DXCreateCylinder)(d, r1, r2, length, slices, stacks, out, adjacency);
}

decltype(D3DXCreateLine) bf2d9_D3DXCreateLine;
HRESULT WINAPI D3DXCreateLine(IDirect3DDevice9* device, ID3DXLine** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateLine(device, out);
    return BF2_D3DX(D3DXCreateLine)(device, out);
}

decltype(D3DXCreateMesh) bf2d9_D3DXCreateMesh;
HRESULT WINAPI D3DXCreateMesh(DWORD faces, DWORD vertices, DWORD options, const D3DVERTEXELEMENT9* decl, IDirect3DDevice9* device, ID3DXMesh** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateMesh(faces, vertices, options, decl, device, out);
    return BF2_D3DX(D3DXCreateMesh)(faces, vertices, options, decl, device, out);
}

decltype(D3DXCreateMeshFVF) bf2d9_D3DXCreateMeshFVF;
HRESULT WINAPI D3DXCreateMeshFVF(DWORD faces, DWORD vertices, DWORD options, DWORD fvf, IDirect3DDevice9* device, ID3DXMesh** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateMeshFVF(faces, vertices, options, fvf, device, out);
    return BF2_D3DX(D3DXCreateMeshFVF)(faces, vertices, options, fvf, device, out);
}

decltype(D3DXCreatePolygon) bf2d9_D3DXCreatePolygon;
HRESULT WINAPI D3DXCreatePolygon(IDirect3DDevice9* d, FLOAT length, UINT sides, ID3DXMesh** out, ID3DXBuffer** adjacency)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreatePolygon(d, length, sides, out, adjacency);
    return BF2_D3DX(D3DXCreatePolygon)(d, length, sides, out, adjacency);
}

decltype(D3DXCreateRenderToSurface) bf2d9_D3DXCreateRenderToSurface;
HRESULT WINAPI D3DXCreateRenderToSurface(IDirect3DDevice9* d, UINT w, UINT h, D3DFORMAT f, BOOL z, D3DFORMAT zf, ID3DXRenderToSurface** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateRenderToSurface(d, w, h, f, z, zf, out);
    return BF2_D3DX(D3DXCreateRenderToSurface)(d, w, h, f, z, zf, out);
}

decltype(D3DXCreateSphere) bf2d9_D3DXCreateSphere;
HRESULT WINAPI D3DXCreateSphere(IDirect3DDevice9* d, FLOAT radius, UINT slices, UINT stacks, ID3DXMesh** out, ID3DXBuffer** adjacency)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateSphere(d, radius, slices, stacks, out, adjacency);
    return BF2_D3DX(D3DXCreateSphere)(d, radius, slices, stacks, out, adjacency);
}

decltype(D3DXCreateTexture) bf2d9_D3DXCreateTexture;
HRESULT WINAPI D3DXCreateTexture(IDirect3DDevice9* d, UINT w, UINT h, UINT n, DWORD usage, D3DFORMAT f, D3DPOOL pool, IDirect3DTexture9** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateTexture(d, w, h, n, usage, f, pool, out);
    return BF2_D3DX(D3DXCreateTexture)(d, w, h, n, usage, f, pool, out);
}

decltype(D3DXCreateTextureFromFileExA) bf2d9_D3DXCreateTextureFromFileExA;
HRESULT WINAPI D3DXCreateTextureFromFileExA(IDirect3DDevice9* d, LPCSTR path, UINT w, UINT h, UINT n, DWORD usage, D3DFORMAT f, D3DPOOL pool, DWORD filter, DWORD mipFilter, D3DCOLOR key, D3DXIMAGE_INFO* info, PALETTEENTRY* palette, IDirect3DTexture9** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateTextureFromFileExA(d, path, w, h, n, usage, f, pool, filter, mipFilter, key, info, palette, out);
    return BF2_D3DX(D3DXCreateTextureFromFileExA)(d, path, w, h, n, usage, f, pool, filter, mipFilter, key, info, palette, out);
}

decltype(D3DXCreateTextureFromFileInMemory) bf2d9_D3DXCreateTextureFromFileInMemory;
HRESULT WINAPI D3DXCreateTextureFromFileInMemory(IDirect3DDevice9* d, LPCVOID p, UINT n, IDirect3DTexture9** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateTextureFromFileInMemory(d, p, n, out);
    return BF2_D3DX(D3DXCreateTextureFromFileInMemory)(d, p, n, out);
}

decltype(D3DXCreateTextureFromFileInMemoryEx) bf2d9_D3DXCreateTextureFromFileInMemoryEx;
HRESULT WINAPI D3DXCreateTextureFromFileInMemoryEx(IDirect3DDevice9* d, LPCVOID p, UINT n, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT f, D3DPOOL pool, DWORD filter, DWORD mipFilter, D3DCOLOR key, D3DXIMAGE_INFO* info, PALETTEENTRY* palette, IDirect3DTexture9** out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateTextureFromFileInMemoryEx(d, p, n, w, h, levels, usage, f, pool, filter, mipFilter, key, info, palette, out);
    return BF2_D3DX(D3DXCreateTextureFromFileInMemoryEx)(d, p, n, w, h, levels, usage, f, pool, filter, mipFilter, key, info, palette, out);
}

decltype(D3DXCreateTorus) bf2d9_D3DXCreateTorus;
HRESULT WINAPI D3DXCreateTorus(IDirect3DDevice9* d, FLOAT innerRadius, FLOAT outerRadius, UINT sides, UINT rings, ID3DXMesh** out, ID3DXBuffer** adjacency)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateTorus(d, innerRadius, outerRadius, sides, rings, out, adjacency);
    return BF2_D3DX(D3DXCreateTorus)(d, innerRadius, outerRadius, sides, rings, out, adjacency);
}

decltype(D3DXFillTexture) bf2d9_D3DXFillTexture;
HRESULT WINAPI D3DXFillTexture(IDirect3DTexture9* t, LPD3DXFILL2D function, void* data)
{
    if (bf2gfx11::active()) return bf2d9_D3DXFillTexture(t, function, data);
    return BF2_D3DX(D3DXFillTexture)(t, function, data);
}

decltype(D3DXFilterTexture) bf2d9_D3DXFilterTexture;
HRESULT WINAPI D3DXFilterTexture(IDirect3DBaseTexture9* t, const PALETTEENTRY* palette, UINT level, DWORD filter)
{
    if (bf2gfx11::active()) return bf2d9_D3DXFilterTexture(t, palette, level, filter);
    return BF2_D3DX(D3DXFilterTexture)(t, palette, level, filter);
}

decltype(D3DXFloat32To16Array) bf2d9_D3DXFloat32To16Array;
D3DXFLOAT16* WINAPI D3DXFloat32To16Array(D3DXFLOAT16* out, const FLOAT* in, UINT n)
{
    if (bf2gfx11::active()) return bf2d9_D3DXFloat32To16Array(out, in, n);
    return BF2_D3DX(D3DXFloat32To16Array)(out, in, n);
}

decltype(D3DXGetImageInfoFromFileA) bf2d9_D3DXGetImageInfoFromFileA;
HRESULT WINAPI D3DXGetImageInfoFromFileA(LPCSTR path, D3DXIMAGE_INFO* out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXGetImageInfoFromFileA(path, out);
    return BF2_D3DX(D3DXGetImageInfoFromFileA)(path, out);
}

decltype(D3DXGetImageInfoFromFileInMemory) bf2d9_D3DXGetImageInfoFromFileInMemory;
HRESULT WINAPI D3DXGetImageInfoFromFileInMemory(LPCVOID p, UINT n, D3DXIMAGE_INFO* out)
{
    if (bf2gfx11::active()) return bf2d9_D3DXGetImageInfoFromFileInMemory(p, n, out);
    return BF2_D3DX(D3DXGetImageInfoFromFileInMemory)(p, n, out);
}

decltype(D3DXLoadSurfaceFromMemory) bf2d9_D3DXLoadSurfaceFromMemory;
HRESULT WINAPI D3DXLoadSurfaceFromMemory(IDirect3DSurface9* dst, const PALETTEENTRY* dp, const RECT* destRect, LPCVOID src, D3DFORMAT sf, UINT pitch, const PALETTEENTRY* sp, const RECT* sourceRect, DWORD filter, D3DCOLOR key)
{
    if (bf2gfx11::active()) return bf2d9_D3DXLoadSurfaceFromMemory(dst, dp, destRect, src, sf, pitch, sp, sourceRect, filter, key);
    return BF2_D3DX(D3DXLoadSurfaceFromMemory)(dst, dp, destRect, src, sf, pitch, sp, sourceRect, filter, key);
}

decltype(D3DXLoadSurfaceFromSurface) bf2d9_D3DXLoadSurfaceFromSurface;
HRESULT WINAPI D3DXLoadSurfaceFromSurface(IDirect3DSurface9* dst, const PALETTEENTRY* dp, const RECT* destRect, IDirect3DSurface9* src, const PALETTEENTRY* sp, const RECT* sourceRect, DWORD filter, D3DCOLOR key)
{
    if (bf2gfx11::active()) return bf2d9_D3DXLoadSurfaceFromSurface(dst, dp, destRect, src, sp, sourceRect, filter, key);
    return BF2_D3DX(D3DXLoadSurfaceFromSurface)(dst, dp, destRect, src, sp, sourceRect, filter, key);
}

decltype(D3DXMatrixInverse) bf2d9_D3DXMatrixInverse;
D3DXMATRIX* WINAPI D3DXMatrixInverse(D3DXMATRIX* out, FLOAT* det, const D3DXMATRIX* a)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixInverse(out, det, a);
    return BF2_D3DX(D3DXMatrixInverse)(out, det, a);
}

decltype(D3DXMatrixLookAtLH) bf2d9_D3DXMatrixLookAtLH;
D3DXMATRIX* WINAPI D3DXMatrixLookAtLH(D3DXMATRIX* out, const D3DXVECTOR3* eye, const D3DXVECTOR3* at, const D3DXVECTOR3* up)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixLookAtLH(out, eye, at, up);
    return BF2_D3DX(D3DXMatrixLookAtLH)(out, eye, at, up);
}

decltype(D3DXMatrixMultiply) bf2d9_D3DXMatrixMultiply;
D3DXMATRIX* WINAPI D3DXMatrixMultiply(D3DXMATRIX* out, const D3DXMATRIX* a, const D3DXMATRIX* b)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixMultiply(out, a, b);
    return BF2_D3DX(D3DXMatrixMultiply)(out, a, b);
}

decltype(D3DXMatrixOrthoLH) bf2d9_D3DXMatrixOrthoLH;
D3DXMATRIX* WINAPI D3DXMatrixOrthoLH(D3DXMATRIX* out, FLOAT w, FLOAT h, FLOAT zn, FLOAT zf)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixOrthoLH(out, w, h, zn, zf);
    return BF2_D3DX(D3DXMatrixOrthoLH)(out, w, h, zn, zf);
}

decltype(D3DXMatrixPerspectiveFovLH) bf2d9_D3DXMatrixPerspectiveFovLH;
D3DXMATRIX* WINAPI D3DXMatrixPerspectiveFovLH(D3DXMATRIX* out, FLOAT fovy, FLOAT aspect, FLOAT zn, FLOAT zf)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixPerspectiveFovLH(out, fovy, aspect, zn, zf);
    return BF2_D3DX(D3DXMatrixPerspectiveFovLH)(out, fovy, aspect, zn, zf);
}

decltype(D3DXMatrixRotationZ) bf2d9_D3DXMatrixRotationZ;
D3DXMATRIX* WINAPI D3DXMatrixRotationZ(D3DXMATRIX* out, FLOAT a)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixRotationZ(out, a);
    return BF2_D3DX(D3DXMatrixRotationZ)(out, a);
}

decltype(D3DXMatrixScaling) bf2d9_D3DXMatrixScaling;
D3DXMATRIX* WINAPI D3DXMatrixScaling(D3DXMATRIX* out, FLOAT sx, FLOAT sy, FLOAT sz)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixScaling(out, sx, sy, sz);
    return BF2_D3DX(D3DXMatrixScaling)(out, sx, sy, sz);
}

decltype(D3DXMatrixTranslation) bf2d9_D3DXMatrixTranslation;
D3DXMATRIX* WINAPI D3DXMatrixTranslation(D3DXMATRIX* out, FLOAT x, FLOAT y, FLOAT z)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixTranslation(out, x, y, z);
    return BF2_D3DX(D3DXMatrixTranslation)(out, x, y, z);
}

decltype(D3DXMatrixTranspose) bf2d9_D3DXMatrixTranspose;
D3DXMATRIX* WINAPI D3DXMatrixTranspose(D3DXMATRIX* out, const D3DXMATRIX* a)
{
    if (bf2gfx11::active()) return bf2d9_D3DXMatrixTranspose(out, a);
    return BF2_D3DX(D3DXMatrixTranspose)(out, a);
}

decltype(D3DXSaveSurfaceToFileA) bf2d9_D3DXSaveSurfaceToFileA;
HRESULT WINAPI D3DXSaveSurfaceToFileA(LPCSTR path, D3DXIMAGE_FILEFORMAT format, IDirect3DSurface9* s, const PALETTEENTRY* palette, const RECT* rect)
{
    if (bf2gfx11::active()) return bf2d9_D3DXSaveSurfaceToFileA(path, format, s, palette, rect);
    return BF2_D3DX(D3DXSaveSurfaceToFileA)(path, format, s, palette, rect);
}

decltype(D3DXSaveTextureToFileA) bf2d9_D3DXSaveTextureToFileA;
HRESULT WINAPI D3DXSaveTextureToFileA(LPCSTR path, D3DXIMAGE_FILEFORMAT format, IDirect3DBaseTexture9* t, const PALETTEENTRY* palette)
{
    if (bf2gfx11::active()) return bf2d9_D3DXSaveTextureToFileA(path, format, t, palette);
    return BF2_D3DX(D3DXSaveTextureToFileA)(path, format, t, palette);
}
