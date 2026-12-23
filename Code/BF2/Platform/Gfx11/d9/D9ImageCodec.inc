// [CHOSEN, not recovered] PNG and JPEG through the Windows Imaging Component, for the portable D3DX image code
// (Platform/Gfx/Metal/D3DXImages.cpp, inside namespace bf2d3dx). d3dx9 carries its own codecs; WIC is part of Windows.
namespace wic {
template <class T> struct Ptr {
    T* p = nullptr;
    ~Ptr() { if (p) p->Release(); }
    T** out() { return &p; }
    T* operator->() const { return p; }
};
struct Com {
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Com() { if (SUCCEEDED(hr)) CoUninitialize(); }
};

bool open(IWICImagingFactory* factory, const unsigned char* p, std::size_t size, Ptr<IWICStream>& stream,
          Ptr<IWICBitmapDecoder>& decoder, Ptr<IWICBitmapFrameDecode>& frame)
{
    return SUCCEEDED(factory->CreateStream(stream.out())) &&
           SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(p), static_cast<DWORD>(size))) &&
           SUCCEEDED(factory->CreateDecoderFromStream(stream.p, nullptr, WICDecodeMetadataCacheOnDemand, decoder.out())) &&
           SUCCEEDED(decoder->GetFrame(0, frame.out()));
}

bool factory(Ptr<IWICImagingFactory>& out)
{
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(out.out())));
}
} // namespace wic

// info, and the pixels when asked for: L8 for a grey JPEG, else A8R8G8B8 / X8R8G8B8
static bool wicRead(const unsigned char* p, std::size_t size, D3DXIMAGE_INFO& info, Bytes* pixels)
{
    if (size < 4 || size > 0x7FFFFFFFu) return false;
    wic::Com com;
    wic::Ptr<IWICImagingFactory> factory;
    wic::Ptr<IWICStream> stream;
    wic::Ptr<IWICBitmapDecoder> decoder;
    wic::Ptr<IWICBitmapFrameDecode> frame;
    if (!wic::factory(factory) || !wic::open(factory.p, p, size, stream, decoder, frame)) return false;
    UINT w = 0, h = 0;
    WICPixelFormatGUID format = {};
    if (FAILED(frame->GetSize(&w, &h)) || FAILED(frame->GetPixelFormat(&format)) || !w || !h || w > 16384 || h > 16384)
        return false;
    const bool jpegFile = p[0] == 0xff;
    const bool gray = jpegFile && format == GUID_WICPixelFormat8bppGray;
    info = { w, h, 1, 1, gray ? D3DFMT_L8 : jpegFile ? D3DFMT_X8R8G8B8 : D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE,
             jpegFile ? D3DXIFF_JPG : D3DXIFF_PNG };
    if (!pixels) return true;
    wic::Ptr<IWICFormatConverter> converter;
    const UINT stride = w * (gray ? 1 : 4);
    pixels->resize(std::size_t(stride) * h);
    return SUCCEEDED(factory->CreateFormatConverter(converter.out())) &&
           SUCCEEDED(converter->Initialize(frame.p, gray ? GUID_WICPixelFormat8bppGray : GUID_WICPixelFormat32bppBGRA,
                                           WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) &&
           SUCCEEDED(converter->CopyPixels(nullptr, stride, static_cast<UINT>(pixels->size()), pixels->data()));
}

static bool wicImage(const unsigned char* p, std::size_t size, Image& out)
{
    Bytes pixels;
    if (!wicRead(p, size, out.info, &pixels)) return false;
    out.data.push_back(std::move(pixels));
    return true;
}
static bool wicInfo(const unsigned char* p, std::size_t size, D3DXIMAGE_INFO& info)
{
    return wicRead(p, size, info, nullptr);
}
static bool jpeg(const unsigned char* p, std::size_t size, Image& out)
{
    return completeJPEG(p, size) && wicImage(p, size, out);
}
static bool png(const unsigned char* p, std::size_t size, Image& out) { return wicImage(p, size, out); }

// `rgba` is A8B8G8R8 in memory
static bool wicEncode(const Bytes& rgba, unsigned width, unsigned height, bool alpha, D3DXIMAGE_FILEFORMAT format,
                      Bytes& out)
{
    wic::Com com;
    wic::Ptr<IWICImagingFactory> factory;
    wic::Ptr<IStream> memory;
    wic::Ptr<IWICBitmapEncoder> encoder;
    wic::Ptr<IWICBitmapFrameEncode> frame;
    if (!wic::factory(factory) || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, memory.out()))) return false;
    if (FAILED(factory->CreateEncoder(format == D3DXIFF_PNG ? GUID_ContainerFormatPng : GUID_ContainerFormatJpeg,
                                      nullptr, encoder.out())) ||
        FAILED(encoder->Initialize(memory.p, WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(frame.out(), nullptr)) || FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(width, height)))
        return false;
    const unsigned channels = alpha ? 4 : 3;
    Bytes bgr(std::size_t(width) * height * channels);
    for (std::size_t i = 0; i < std::size_t(width) * height; ++i) {
        for (unsigned c = 0; c < 3; ++c) bgr[i * channels + c] = rgba[i * 4 + 2 - c];
        if (alpha) bgr[i * channels + 3] = rgba[i * 4 + 3];
    }
    WICPixelFormatGUID pixel = alpha ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR;
    const WICPixelFormatGUID wanted = pixel;
    if (FAILED(frame->SetPixelFormat(&pixel)) || pixel != wanted ||
        FAILED(frame->WritePixels(height, width * channels, static_cast<UINT>(bgr.size()), bgr.data())) ||
        FAILED(frame->Commit()) || FAILED(encoder->Commit()))
        return false;
    STATSTG stat = {};
    LARGE_INTEGER start = {};
    ULONG read = 0;
    if (FAILED(memory->Stat(&stat, STATFLAG_NONAME)) || FAILED(memory->Seek(start, STREAM_SEEK_SET, nullptr)))
        return false;
    out.resize(static_cast<std::size_t>(stat.cbSize.QuadPart));
    return SUCCEEDED(memory->Read(out.data(), static_cast<ULONG>(out.size()), &read)) && read == out.size();
}
