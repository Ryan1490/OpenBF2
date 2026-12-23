// [CHOSEN, not recovered] docs/steady-image.md, "Fine colours": the picture with 16 bits for each colour, drawn and shown without the game. Needs a
// graphics card. deep_picture.cmd builds and runs it.
#include "../BF2/RendDX9/DeepPicture.h"

#include <d3d9.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

#include "../BF2/RendDX9/DeepPicture.cpp"

namespace deep = dice::hfe::dx9rend::deep;

namespace {

int g_failures = 0;

void check(bool good, const char* what, int samples)
{
    if (!good)
        ++g_failures;
    std::printf("%s %d samples: %s\n", good ? "ok  " : "FAIL", samples, what);
}

struct Bench
{
    IDirect3D9*        d3d;
    IDirect3DDevice9*  device;
    IDirect3DSurface9* back;
    UINT               width, height;
    int                samples;
};

bool open(Bench& bench, HWND window, UINT width, UINT height, int samples)
{
    bench = Bench();
    bench.d3d = Direct3DCreate9(D3D_SDK_VERSION);
    bench.width = width;
    bench.height = height;
    bench.samples = samples;
    D3DPRESENT_PARAMETERS how = {};
    how.BackBufferWidth = width;
    how.BackBufferHeight = height;
    how.BackBufferFormat = D3DFMT_A8R8G8B8;
    how.BackBufferCount = 1;
    how.MultiSampleType = static_cast<D3DMULTISAMPLE_TYPE>(samples);
    how.SwapEffect = D3DSWAPEFFECT_DISCARD;
    how.hDeviceWindow = window;
    how.Windowed = TRUE;
    how.EnableAutoDepthStencil = TRUE;
    how.AutoDepthStencilFormat = D3DFMT_D24S8;
    how.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    return bench.d3d
        && SUCCEEDED(bench.d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &how, &bench.device))
        && SUCCEEDED(bench.device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bench.back));
}

std::vector<unsigned> read(Bench& bench)
{
    std::vector<unsigned> points(bench.width * bench.height);
    IDirect3DSurface9* one = 0;
    IDirect3DSurface9* memory = 0;
    D3DLOCKED_RECT locked;
    if (SUCCEEDED(bench.device->CreateRenderTarget(bench.width, bench.height, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &one, 0))
        && SUCCEEDED(bench.device->StretchRect(bench.back, 0, one, 0, D3DTEXF_NONE))
        && SUCCEEDED(bench.device->CreateOffscreenPlainSurface(bench.width, bench.height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &memory, 0))
        && SUCCEEDED(bench.device->GetRenderTargetData(one, memory)) && SUCCEEDED(memory->LockRect(&locked, 0, D3DLOCK_READONLY)))
    {
        for (UINT y = 0; y < bench.height; ++y)
            for (UINT x = 0; x < bench.width; ++x)
                points[y * bench.width + x] = reinterpret_cast<const unsigned*>(static_cast<const char*>(locked.pBits) + y * locked.Pitch)[x];
        memory->UnlockRect();
    }
    if (memory)
        memory->Release();
    if (one)
        one->Release();
    return points;
}

// The colours that 8 bits can hold, one beside another.
void drawSteps(Bench& bench)
{
    const LONG wide = static_cast<LONG>(bench.width / 256);
    for (int i = 0; i < 256; ++i)
    {
        const D3DRECT column = { i * wide, 0, (i + 1) * wide, static_cast<LONG>(bench.height) };
        bench.device->Clear(1, &column, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, i, 255 - i, i / 2), 1.0f, 0);
    }
}

// From 10 to 14 of 255 over the whole width.
void drawSlope(Bench& bench)
{
    struct Corner { float x, y, z, w; DWORD color; };
    const float right = static_cast<float>(bench.width) - 0.5f, low = static_cast<float>(bench.height) - 0.5f;
    const Corner corners[4] = { { -0.5f, -0.5f, 0.5f, 1.0f, 0xFF0A0A0A }, { right, -0.5f, 0.5f, 1.0f, 0xFF0E0E0E },
                                { -0.5f, low, 0.5f, 1.0f, 0xFF0A0A0A }, { right, low, 0.5f, 1.0f, 0xFF0E0E0E } };
    bench.device->SetPixelShader(0);
    bench.device->SetVertexShader(0);
    bench.device->SetTexture(0, 0);
    bench.device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    bench.device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    bench.device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    bench.device->SetRenderState(D3DRS_ZENABLE, FALSE);
    bench.device->SetRenderState(D3DRS_LIGHTING, FALSE);
    bench.device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    bench.device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    bench.device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Corner));
}

// White over black, with an edge that leans: points of every share of white along it.
void drawEdge(Bench& bench)
{
    struct Corner { float x, y, z, w; DWORD color; };
    const float low = static_cast<float>(bench.height);
    const Corner corners[4] = { { 200.0f, 0.0f, 0.5f, 1.0f, 0xFFFFFFFF }, { 600.0f, 0.0f, 0.5f, 1.0f, 0xFFFFFFFF },
                                { 237.0f, low, 0.5f, 1.0f, 0xFFFFFFFF }, { 637.0f, low, 0.5f, 1.0f, 0xFFFFFFFF } };
    bench.device->Clear(0, 0, D3DCLEAR_TARGET, 0xFF000000, 1.0f, 0);
    bench.device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Corner));
}

// By how much a point of an edge is darker at most than the driver makes it with 8 bits.
int darker(const std::vector<unsigned>& eight, const std::vector<unsigned>& fine)
{
    std::map<int, std::pair<int, int> > means;
    int most = 0;
    for (size_t i = 0; i < eight.size(); ++i)
    {
        const int was = eight[i] >> 8 & 255, is = fine[i] >> 8 & 255;
        most = (std::max)(most, was - is);
        if (was > 4 && was < 251)
        {
            means[was].first += is;
            ++means[was].second;
        }
    }
    std::printf("     an edge, 8 bits and 16:");
    for (const auto& one : means)
        std::printf(" %d %.0f", one.first, static_cast<double>(one.second.first) / one.second.second);
    std::printf("\n");
    return most;
}

// The largest distance, in steps of 8 bits, from the slope to the mean of a block of 32 columns.
float worst(const Bench& bench, const std::vector<unsigned>& points)
{
    float most = 0.0f;
    for (UINT left = 0; left + 32 <= bench.width; left += 32)
    {
        double sum = 0.0;
        for (UINT y = 0; y < bench.height; ++y)
            for (UINT x = left; x < left + 32; ++x)
                sum += points[y * bench.width + x] >> 8 & 255;
        const float wanted = 10.0f + 4.0f * (left + 16.0f) / bench.width;
        most = (std::max)(most, std::fabs(static_cast<float>(sum / (32.0 * bench.height)) - wanted));
    }
    return most;
}

void run(HWND window, int samples)
{
    Bench bench;
    if (!open(bench, window, 1280, 256, samples))
    {
        check(false, "a device", samples);
        return;
    }
    IDirect3DDevice9* const device = bench.device;
    IDirect3DSurface9* const fine = deep::target(device, bench.back);
    D3DSURFACE_DESC desc = {};
    check(fine && SUCCEEDED(fine->GetDesc(&desc)) && desc.Format == D3DFMT_A16B16G16R16 && desc.Width == 1280 && desc.Height == 256
          && desc.MultiSampleType == static_cast<D3DMULTISAMPLE_TYPE>(samples), "a surface like the back buffer", samples);
    check(deep::target(device, bench.back) == fine, "the same one again", samples);
    if (!fine)
        return;

    device->SetRenderTarget(0, fine);
    device->BeginScene();
    drawSteps(bench);
    device->SetRenderState(D3DRS_ZENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, 7);
    device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_ANISOTROPIC);
    IDirect3DVertexDeclaration9* declaration = 0;
    IDirect3DVertexBuffer9* corners = 0;
    IDirect3DTexture9* texture = 0;
    const D3DVERTEXELEMENT9 elements[] = { { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, D3DDECL_END() };
    device->CreateVertexDeclaration(elements, &declaration);
    device->CreateVertexBuffer(120, 0, 0, D3DPOOL_DEFAULT, &corners, 0);
    device->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, 0);
    device->SetVertexDeclaration(declaration);
    device->SetStreamSource(0, corners, 24, 12);
    device->SetTexture(0, texture);
    const D3DVIEWPORT9 part = { 10, 20, 300, 100, 0.0f, 0.5f };
    device->SetViewport(&part);
    check(deep::show(device, bench.back), "it is shown", samples);
    DWORD depth = 0, blend = 0, write = 0, filter = 0;
    UINT from = 0, stride = 0;
    IDirect3DVertexDeclaration9* declared = 0;
    IDirect3DVertexBuffer9* stream = 0;
    IDirect3DBaseTexture9* bound = 0;
    IDirect3DPixelShader9* shader = 0;
    D3DVIEWPORT9 now = {};
    IDirect3DSurface9* target = 0;
    device->GetRenderState(D3DRS_ZENABLE, &depth);
    device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
    device->GetRenderState(D3DRS_COLORWRITEENABLE, &write);
    device->GetSamplerState(0, D3DSAMP_MINFILTER, &filter);
    device->GetVertexDeclaration(&declared);
    device->GetStreamSource(0, &stream, &from, &stride);
    device->GetTexture(0, &bound);
    device->GetPixelShader(&shader);
    device->GetViewport(&now);
    device->GetRenderTarget(0, &target);
    check(depth == TRUE && blend == TRUE && write == 7 && filter == D3DTEXF_ANISOTROPIC && declared == declaration
          && stream == corners && from == 24 && stride == 12 && bound == texture && !shader && now.X == 10 && now.Y == 20 && now.Width == 300
          && now.Height == 100 && now.MaxZ == 0.5f, "the state is what it was", samples);
    check(target == bench.back, "the back buffer is the target", samples);
    IUnknown* const taken[] = { target, declared, stream, bound, declaration, corners, texture };
    for (IUnknown* one : taken)
        if (one)
            one->Release();
    device->SetTexture(0, 0);
    device->SetStreamSource(0, 0, 0, 0);
    device->EndScene();

    const std::vector<unsigned> steps = read(bench);
    int wrong = 0;
    for (UINT y = 0; y < bench.height; ++y)
        for (UINT x = 0; x < bench.width; ++x)
        {
            const unsigned i = x / 5;
            const unsigned wanted = 0xFF000000u | i << 16 | (255 - i) << 8 | i / 2, got = steps[y * bench.width + x];
            if (got != wanted && wrong++ < 6)
                std::printf("     column %u, row %u: %08X in place of %08X\n", x, y, got, wanted);
        }
    std::printf("     %d of %u points\n", wrong, bench.width * bench.height);
    check(wrong == 0, "every colour of 8 bits comes out as it was", samples);

    const D3DVIEWPORT9 whole = { 0, 0, bench.width, bench.height, 0.0f, 1.0f };
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->BeginScene();
    device->SetRenderTarget(0, bench.back);
    device->SetViewport(&whole);
    drawSlope(bench);
    device->EndScene();
    const float before = worst(bench, read(bench));
    device->BeginScene();
    device->SetRenderTarget(0, fine);
    device->SetViewport(&whole);
    drawSlope(bench);
    deep::show(device, bench.back);
    device->EndScene();
    const float after = worst(bench, read(bench));
    std::printf("     a slope of four steps: off by %.2f of a step with 8 bits, %.2f with 16\n", before, after);
    check(before > 0.4f && after < 0.1f, "a slope has no steps", samples);

    // Drivers put the samples of 8 bits together in the light that they stand for: half white is 186 of 255 there.
    device->BeginScene();
    device->SetRenderTarget(0, bench.back);
    drawEdge(bench);
    device->EndScene();
    const std::vector<unsigned> eight = read(bench);
    device->BeginScene();
    device->SetRenderTarget(0, fine);
    drawEdge(bench);
    deep::show(device, bench.back);
    device->EndScene();
    const int most = darker(eight, read(bench));
    std::printf("     darker by %d of 255 at most\n", most);
    check(most <= 12, "an edge is as soft as with 8 bits", samples);

    deep::release();
    bench.back->Release();
    check(device->Release() == 0, "nothing is left of it", samples);
    bench.d3d->Release();
}

// Milliseconds of the graphics card for showing one, on the screen that is asked for.
void time(HWND window, UINT width, UINT height, int samples)
{
    Bench bench;
    if (!open(bench, window, width, height, samples))
        return;
    IDirect3DDevice9* const device = bench.device;
    IDirect3DSurface9* const fine = deep::target(device, bench.back);
    IDirect3DQuery9* query[4] = {};         // disjoint, frequency, start, end
    static const D3DQUERYTYPE kinds[4] = { D3DQUERYTYPE_TIMESTAMPDISJOINT, D3DQUERYTYPE_TIMESTAMPFREQ, D3DQUERYTYPE_TIMESTAMP, D3DQUERYTYPE_TIMESTAMP };
    bool good = fine != 0;
    for (int i = 0; i < 4; ++i)
        good = good && SUCCEEDED(device->CreateQuery(kinds[i], &query[i]));
    double least = 1e9;
    LARGE_INTEGER ticks, from, to;
    QueryPerformanceFrequency(&ticks);
    double processor = 0.0;
    for (int i = 0; good && i < 60; ++i)
    {
        device->SetRenderTarget(0, fine);
        device->BeginScene();
        drawSlope(bench);
        query[0]->Issue(D3DISSUE_BEGIN);
        query[2]->Issue(D3DISSUE_END);
        QueryPerformanceCounter(&from);
        deep::show(device, bench.back);
        QueryPerformanceCounter(&to);
        processor += 1000.0 * (to.QuadPart - from.QuadPart) / ticks.QuadPart;
        query[3]->Issue(D3DISSUE_END);
        query[1]->Issue(D3DISSUE_END);
        query[0]->Issue(D3DISSUE_END);
        device->EndScene();
        BOOL disjoint = TRUE;
        UINT64 rate = 0, start = 0, end = 0;
        while (query[0]->GetData(&disjoint, sizeof(disjoint), D3DGETDATA_FLUSH) == S_FALSE) {}
        while (query[1]->GetData(&rate, sizeof(rate), D3DGETDATA_FLUSH) == S_FALSE) {}
        while (query[2]->GetData(&start, sizeof(start), D3DGETDATA_FLUSH) == S_FALSE) {}
        while (query[3]->GetData(&end, sizeof(end), D3DGETDATA_FLUSH) == S_FALSE) {}
        if (!disjoint && rate)
            least = (std::min)(least, 1000.0 * (end - start) / rate);
    }
    std::printf("     %u x %u, %d samples: shown in %.3f ms of the card, %.3f of the processor\n", width, height, samples, least, processor / 60.0);
    for (IDirect3DQuery9* one : query)
        if (one)
            one->Release();
    deep::release();
    bench.back->Release();
    device->Release();
    bench.d3d->Release();
}

} // anonymous namespace

int main()
{
    HWND const window = CreateWindowA("STATIC", "deep_picture", WS_POPUP, 0, 0, 1280, 256, 0, 0, GetModuleHandle(0), 0);
    run(window, 0);
    run(window, 8);
    time(window, 3440, 1440, 0);
    time(window, 3440, 1440, 8);
    DestroyWindow(window);
    std::printf(g_failures ? "%d checks FAILED\n" : "all checks passed\n", g_failures);
    return g_failures != 0;
}
