// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
// One worker thread owns the asynchronous hardware MFT and its compressed ring.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <codecapi.h>
#include <strmif.h>
#include <winrt/base.h>
#include <algorithm>
#include <deque>
#include <vector>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <string>
#include <stdexcept>
#include <cmath>

using winrt::com_ptr;
using winrt::check_hresult;
using Tick = LONGLONG;
constexpr Tick second = 10000000;
inline Tick clock100ns() {
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    return q.QuadPart/f.QuadPart*second + q.QuadPart%f.QuadPart*second/f.QuadPart;
}

struct Packet {
    Tick time;
    bool key;
    std::vector<BYTE> bytes;
};

class Encoder {
    com_ptr<IMFTransform> codec;
    com_ptr<IMFMediaEventGenerator> events;
    com_ptr<IMFMediaType> output;
    unsigned credits = 0;
    std::deque<Packet> ring;
    size_t bytes = 0;
    const unsigned width, height, fps;
    const Tick history;
    Tick firstInput = -1;
    MFT_OUTPUT_STREAM_INFO info = {};
    void property(const GUID& id, ULONG n) {
        auto api = codec.try_as<ICodecAPI>();
        if(!api) return;
        VARIANT v = {};
        v.vt = VT_UI4;
        v.ulVal = n;
        api->SetValue(&id, &v);
    }
    com_ptr<IMFMediaType> type(const GUID& sub) {
        com_ptr<IMFMediaType> t;
        check_hresult(MFCreateMediaType(t.put()));
        check_hresult(t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
        check_hresult(t->SetGUID(MF_MT_SUBTYPE, sub));
        check_hresult(MFSetAttributeSize(t.get(), MF_MT_FRAME_SIZE, width, height));
        check_hresult(MFSetAttributeRatio(t.get(), MF_MT_FRAME_RATE, fps, 1));
        check_hresult(MFSetAttributeRatio(t.get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1));
        check_hresult(t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive));
        return t;
    }
    static com_ptr<IMFSample> sample(DWORD size) {
        com_ptr<IMFMediaBuffer> b;
        com_ptr<IMFSample> s;
        check_hresult(MFCreateMemoryBuffer(size, b.put()));
        check_hresult(MFCreateSample(s.put()));
        check_hresult(s->AddBuffer(b.get()));
        return s;
    }
    void receive() {
        MFT_OUTPUT_DATA_BUFFER o = {};
        com_ptr<IMFSample> s;
        if(!(info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES)) {
            s = sample(std::max<DWORD>(info.cbSize, width*height*2));
            o.pSample = s.get();
        }
        DWORD status = 0;
        HRESULT hr = codec->ProcessOutput(0,1,&o,&status);
        if(o.pEvents) o.pEvents->Release();
        if(!s && o.pSample) s.attach(o.pSample);
        if(hr==MF_E_TRANSFORM_NEED_MORE_INPUT) return;
        if(hr==MF_E_TRANSFORM_STREAM_CHANGE) {
            output = nullptr;
            check_hresult(codec->GetOutputAvailableType(0,0,output.put()));
            check_hresult(codec->SetOutputType(0,output.get(),0));
            check_hresult(codec->GetOutputStreamInfo(0,&info));
            return;
        }
        check_hresult(hr);
        if(!s) return;
        Tick pts;
        check_hresult(s->GetSampleTime(&pts));
        com_ptr<IMFMediaBuffer> b;
        check_hresult(s->ConvertToContiguousBuffer(b.put()));
        DWORD len;
        check_hresult(b->GetCurrentLength(&len));
        if(!len) return;
        Packet packet{firstInput+pts, MFGetAttributeUINT32(s.get(),MFSampleExtension_CleanPoint,0)!=0, {}};
        packet.bytes.resize(len);
        BYTE* ptr;
        check_hresult(b->Lock(&ptr,nullptr,nullptr));
        memcpy(packet.bytes.data(),ptr,len);
        b->Unlock();
        if(!ring.empty() && packet.time<=ring.back().time) throw std::runtime_error("non-monotonic-pts");
        bytes+=len;
        ring.push_back(std::move(packet));
        while(!ring.empty() && (ring.back().time-ring.front().time>history || bytes>128u*1024*1024)) {
            bytes-=ring.front().bytes.size();
            ring.pop_front();
        }
    }
public:
    Encoder(unsigned w,unsigned h,unsigned rate,unsigned kbps,int seconds)
        : width(w),height(h),fps(rate),history((seconds+2)*second) {
        MFT_REGISTER_TYPE_INFO in = {MFMediaType_Video, MFVideoFormat_NV12};
        MFT_REGISTER_TYPE_INFO out = {MFMediaType_Video, MFVideoFormat_H264};
        IMFActivate** list = nullptr;
        UINT32 n = 0;
        check_hresult(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,
            MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER,&in,&out,&list,&n));
        for(unsigned i=0;i<n;++i) {
            if(!codec) list[i]->ActivateObject(__uuidof(IMFTransform),codec.put_void());
            list[i]->Release();
        }
        CoTaskMemFree(list);
        if(!codec) throw std::runtime_error("no-hardware-h264");
        com_ptr<IMFAttributes> attrs;
        check_hresult(codec->GetAttributes(attrs.put()));
        check_hresult(attrs->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK,TRUE));
        attrs->SetUINT32(MF_LOW_LATENCY,TRUE);
        events = codec.as<IMFMediaEventGenerator>();
        property(CODECAPI_AVEncMPVDefaultBPictureCount,0);
        property(CODECAPI_AVEncMPVGOPSize,fps);
        output = type(MFVideoFormat_H264);
        check_hresult(output->SetUINT32(MF_MT_AVG_BITRATE,kbps*1000));
        check_hresult(output->SetUINT32(MF_MT_MPEG2_PROFILE,eAVEncH264VProfile_Main));
        check_hresult(codec->SetOutputType(0,output.get(),0));
        auto input = type(MFVideoFormat_NV12);
        check_hresult(codec->SetInputType(0,input.get(),0));
        property(CODECAPI_AVEncMPVGOPSize,fps);
        check_hresult(codec->GetOutputStreamInfo(0,&info));
        check_hresult(codec->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING,0));
        check_hresult(codec->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM,0));
    }
    ~Encoder() {
        codec->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH,0);
        codec->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING,0);
        auto shutdown = codec.try_as<IMFShutdown>();
        if(shutdown) shutdown->Shutdown();
    }
    void poll() {
        for(int i=0;i<64;i++) {
            com_ptr<IMFMediaEvent> e;
            HRESULT hr=events->GetEvent(MF_EVENT_FLAG_NO_WAIT,e.put());
            if(hr==MF_E_NO_EVENTS_AVAILABLE) return;
            check_hresult(hr);
            MediaEventType type;
            check_hresult(e->GetType(&type));
            check_hresult(e->GetStatus(&hr));
            check_hresult(hr);
            if(type==METransformNeedInput) ++credits;
            if(type==METransformHaveOutput) receive();
        }
    }
    bool ready() const { return credits!=0; }
    void encode(Tick time,const BYTE* src,unsigned pitch) {
        if(!credits) return;
        if(firstInput<0) firstInput=time;
        const DWORD size=width*height*3/2;
        auto s=sample(size);
        com_ptr<IMFMediaBuffer> b;
        check_hresult(s->GetBufferByIndex(0,b.put()));
        BYTE* ptr;
        check_hresult(b->Lock(&ptr,nullptr,nullptr));
        for(unsigned y=0;y<height*3/2;++y) memcpy(ptr+y*width,src+y*pitch,width);
        b->Unlock();
        check_hresult(b->SetCurrentLength(size));
        check_hresult(s->SetSampleTime(time-firstInput));
        check_hresult(s->SetSampleDuration(second/fps));
        check_hresult(codec->ProcessInput(0,s.get(),0));
        --credits;
    }
    size_t count() const { return ring.size(); }

    // Only mux existing compressed access units, starting at an independent picture.
    unsigned save(Tick from,Tick until,Tick origin) {
        auto begin=std::find_if(ring.begin(),ring.end(),[&](const Packet& p){return p.key && p.time>=from;});
        if(begin==ring.end() || begin->time>until) return 0;
        com_ptr<IMFMediaType> format;
        check_hresult(codec->GetOutputCurrentType(0,format.put()));
        com_ptr<IMFSinkWriter> writer;
        check_hresult(MFCreateSinkWriterFromURL(L"capture.mp4",nullptr,nullptr,writer.put()));
        DWORD stream;
        check_hresult(writer->AddStream(format.get(),&stream));
        check_hresult(writer->SetInputMediaType(stream,format.get(),nullptr));
        check_hresult(writer->BeginWriting());
        std::ofstream csv("video.csv");
        csv.exceptions(std::ios::badbit|std::ios::failbit);
        csv<<"video_s,t,key\n"<<std::fixed<<std::setprecision(7);
        unsigned num=0;
        for(auto it=begin;it!=ring.end() && it->time<=until;++it) {
            const DWORD size=static_cast<DWORD>(it->bytes.size());
            auto s=sample(size);
            com_ptr<IMFMediaBuffer> b;
            check_hresult(s->GetBufferByIndex(0,b.put()));
            BYTE* ptr;
            check_hresult(b->Lock(&ptr,nullptr,nullptr));
            memcpy(ptr,it->bytes.data(),size);
            b->Unlock();
            check_hresult(b->SetCurrentLength(size));
            Tick t=it->time-begin->time;
            auto next=it+1;
            Tick duration=next!=ring.end() && next->time<=until ? next->time-it->time : second/fps;
            check_hresult(s->SetSampleTime(t));
            check_hresult(s->SetSampleDuration(duration));
            if(it->key) s->SetUINT32(MFSampleExtension_CleanPoint,TRUE);
            check_hresult(writer->WriteSample(stream,s.get()));
            csv<<double(t)/second<<","<<double(it->time-origin)/second<<","<<it->key<<"\n";
            ++num;
        }
        check_hresult(writer->Finalize());
        csv.close();
        return num;
    }
};
