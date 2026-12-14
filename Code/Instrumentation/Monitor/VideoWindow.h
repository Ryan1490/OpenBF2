// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
#pragma once
#include "VideoEncoder.h"
#include <d3d11_4.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <memory>

namespace cap = winrt::Windows::Graphics::Capture;
namespace dx = winrt::Windows::Graphics::DirectX;
using Size = winrt::Windows::Graphics::SizeInt32;

class Scaler {
    com_ptr<ID3D11DeviceContext> context;
    com_ptr<ID3D11VideoContext> video;
    com_ptr<ID3D11VideoDevice> device;
    com_ptr<ID3D11VideoProcessor> processor;
    com_ptr<ID3D11Texture2D> input, output, staging;
    com_ptr<ID3D11VideoProcessorInputView> inView;
    com_ptr<ID3D11VideoProcessorOutputView> outView;
    UINT width,height,srcW=0,srcH=0;

    void resize(UINT w,UINT h) {
        processor=nullptr; inView=nullptr; outView=nullptr;
        input=nullptr; output=nullptr; staging=nullptr;
        D3D11_VIDEO_PROCESSOR_CONTENT_DESC desc={};
        desc.InputFrameFormat=D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        desc.InputWidth=w; desc.InputHeight=h;
        desc.OutputWidth=width; desc.OutputHeight=height;
        desc.InputFrameRate=desc.OutputFrameRate={30,1};
        desc.Usage=D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
        com_ptr<ID3D11VideoProcessorEnumerator> en;
        check_hresult(device->CreateVideoProcessorEnumerator(&desc,en.put()));
        check_hresult(device->CreateVideoProcessor(en.get(),0,processor.put()));
        D3D11_TEXTURE2D_DESC tex={};
        tex.Width=w; tex.Height=h; tex.MipLevels=1; tex.ArraySize=1; tex.SampleDesc.Count=1;
        tex.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        tex.BindFlags=D3D11_BIND_RENDER_TARGET;
        check_hresult(gpu->CreateTexture2D(&tex,nullptr,input.put()));
        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC iv={};
        iv.ViewDimension=D3D11_VPIV_DIMENSION_TEXTURE2D;
        check_hresult(device->CreateVideoProcessorInputView(input.get(),en.get(),&iv,inView.put()));
        tex.Width=width; tex.Height=height; tex.Format=DXGI_FORMAT_NV12;
        check_hresult(gpu->CreateTexture2D(&tex,nullptr,output.put()));
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC ov={};
        ov.ViewDimension=D3D11_VPOV_DIMENSION_TEXTURE2D;
        check_hresult(device->CreateVideoProcessorOutputView(output.get(),en.get(),&ov,outView.put()));
        tex.BindFlags=0; tex.Usage=D3D11_USAGE_STAGING; tex.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        check_hresult(gpu->CreateTexture2D(&tex,nullptr,staging.put()));
        double ratio=std::min(double(width)/w,double(height)/h);
        LONG dw=std::max(2L,LONG(w*ratio+0.5)&~1L), dh=std::max(2L,LONG(h*ratio+0.5)&~1L);
        LONG x=(LONG(width)-dw)/2 & ~1L, y=(LONG(height)-dh)/2 & ~1L;
        RECT rect={x,y,x+dw,y+dh};
        video->VideoProcessorSetStreamDestRect(processor.get(),0,TRUE,&rect);
        video->VideoProcessorSetStreamAutoProcessingMode(processor.get(),0,FALSE);
        video->VideoProcessorSetStreamFrameFormat(processor.get(),0,D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
        D3D11_VIDEO_COLOR black={};
        black.RGBA.A=1;
        video->VideoProcessorSetOutputBackgroundColor(processor.get(),FALSE,&black);
        srcW=w; srcH=h;
    }
public:
    com_ptr<ID3D11Device> gpu;
    dx::Direct3D11::IDirect3DDevice captureDevice{nullptr};
    Scaler(unsigned w,unsigned h):width(w),height(h) {
        check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT|D3D11_CREATE_DEVICE_VIDEO_SUPPORT,
            nullptr,0,D3D11_SDK_VERSION,gpu.put(),nullptr,context.put()));
        device=gpu.as<ID3D11VideoDevice>();
        video=context.as<ID3D11VideoContext>();
        auto multi=context.as<ID3D11Multithread>();
        multi->SetMultithreadProtected(TRUE);
        com_ptr<IInspectable> obj;
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(gpu.as<IDXGIDevice>().get(),obj.put()));
        captureDevice=obj.as<dx::Direct3D11::IDirect3DDevice>();
    }
    void submit(ID3D11Texture2D* surface,Tick t,Encoder& encoder,bool test=false) {
        D3D11_TEXTURE2D_DESC desc;
        surface->GetDesc(&desc);
        if(srcW!=desc.Width || srcH!=desc.Height) resize(desc.Width,desc.Height);
        context->CopyResource(input.get(),surface);
        D3D11_VIDEO_PROCESSOR_STREAM stream={};
        stream.Enable=TRUE;
        stream.pInputSurface=inView.get();
        check_hresult(video->VideoProcessorBlt(processor.get(),outView.get(),0,1,&stream));
        context->CopyResource(staging.get(),output.get());
        D3D11_MAPPED_SUBRESOURCE mapped;
        check_hresult(context->Map(staging.get(),0,D3D11_MAP_READ,0,&mapped));
        try {
            auto data=static_cast<BYTE*>(mapped.pData);
            if(test && (data[width/2]>32 || data[height/2*mapped.RowPitch+width/2]<180))
                throw std::runtime_error("letterbox-check");
            encoder.encode(t,data,mapped.RowPitch);
        } catch(...) { context->Unmap(staging.get(),0); throw; }
        context->Unmap(staging.get(),0);
    }
};

inline bool owns(HWND window,DWORD pid) {
    DWORD active=0;
    return window && GetWindowThreadProcessId(window,&active) && active==pid && !IsIconic(window);
}

class WindowStream {
    cap::Direct3D11CaptureFramePool pool{nullptr};
    cap::GraphicsCaptureSession session{nullptr};
    Size size{};
    Tick opened=clock100ns();
    static constexpr auto format=dx::DirectXPixelFormat::B8G8R8A8UIntNormalized;
public:
    HWND window;
    WindowStream(HWND hwnd,DWORD pid,Scaler& scaler):window(hwnd) {
        auto factory=winrt::get_activation_factory<cap::GraphicsCaptureItem,IGraphicsCaptureItemInterop>();
        cap::GraphicsCaptureItem item{nullptr};
        if(!owns(hwnd,pid)) throw std::runtime_error("invalid-window");
        check_hresult(factory->CreateForWindow(hwnd,winrt::guid_of<cap::GraphicsCaptureItem>(),winrt::put_abi(item)));
        if(!owns(hwnd,pid)) throw std::runtime_error("window-changed");
        size=item.Size();
        pool=cap::Direct3D11CaptureFramePool::CreateFreeThreaded(scaler.captureDevice,format,2,size);
        session=pool.CreateCaptureSession(item);
        session.IsCursorCaptureEnabled(false);
        session.StartCapture();
    }
    ~WindowStream() {
        try { session.Close(); pool.Close(); } catch(...) {}
    }
    bool take(Scaler& scaler,Encoder& encoder,Tick& last,Tick period,DWORD pid) {
        auto frame=pool.TryGetNextFrame();
        if(!frame) return false;
        if(auto newer=pool.TryGetNextFrame()) frame=std::move(newer);
        auto current=frame.ContentSize();
        if(current.Width!=size.Width || current.Height!=size.Height) {
            frame.Close();
            if(current.Width>0 && current.Height>0) {
                size=current;
                pool.Recreate(scaler.captureDevice,format,2,size);
            }
            return false;
        }
        Tick time=frame.SystemRelativeTime().count();
        if(time<opened || time<last+period || GetForegroundWindow()!=window || !owns(window,pid)) return false;
        auto surface=frame.Surface().as<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        com_ptr<ID3D11Texture2D> texture;
        check_hresult(surface->GetInterface(__uuidof(ID3D11Texture2D),texture.put_void()));
        scaler.submit(texture.get(),time,encoder);
        last=time;
        return true;
    }
};
