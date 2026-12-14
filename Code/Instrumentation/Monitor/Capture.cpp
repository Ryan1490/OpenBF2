// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
#include "VideoWindow.h"
#include <sstream>

static int selfTest() {
    Encoder e(1280,720,30,4000,2);
    Scaler scaler(1280,720);
    std::vector<unsigned> pixels(3440*1440,0xffeeeeee);
    D3D11_TEXTURE2D_DESC desc={};
    desc.Width=3440; desc.Height=1440; desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    D3D11_SUBRESOURCE_DATA init={pixels.data(),3440*4,0};
    com_ptr<ID3D11Texture2D> texture;
    check_hresult(scaler.gpu->CreateTexture2D(&desc,&init,texture.put()));
    std::vector<BYTE> pattern(1280*720*3/2,128);
    for(int i=0;i<180;i++) {
        for(int j=0;j<1000 && !e.ready();j++) { e.poll(); Sleep(1); }
        if(!e.ready()) throw std::runtime_error("timeout");
        memset(pattern.data(),16+i,1280*720);
        if(i==0) scaler.submit(texture.get(),0,e,true);
        else e.encode(i*second/30,pattern.data(),1280);
        e.poll();
    }
    for(int j=0;j<100;j++) { e.poll(); Sleep(2); }
    std::cout<<"cached "<<e.count()<<std::endl;
    unsigned n=e.save(3*second,6*second,0);
    if(!n) throw std::runtime_error("no-keyframe");
    com_ptr<IMFSourceReader> reader;
    check_hresult(MFCreateSourceReaderFromURL(L"capture.mp4",nullptr,reader.put()));
    com_ptr<IMFMediaType> type;
    check_hresult(MFCreateMediaType(type.put()));
    check_hresult(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
    check_hresult(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_NV12));
    check_hresult(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,nullptr,type.get()));
    unsigned count=0;
    for(;;) {
        DWORD flags=0;
        com_ptr<IMFSample> s;
        check_hresult(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM,0,nullptr,&flags,nullptr,s.put()));
        if(s) ++count;
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    std::cout<<"encoded "<<n<<" decoded "<<count<<std::endl;
    return n==count && count>=55 && count<=90 && e.count()<=121 ? 0 : 1;
}

static int record(int argc,char** argv) {
    if(argc!=9) return 2;
    bool synthetic=std::string(argv[1])=="--synthetic";
    if(!synthetic && std::string(argv[1])!="--record") return 2;
    DWORD pid=std::stoul(argv[2]);
    Tick origin=std::stoll(argv[3]);
    unsigned w=std::stoul(argv[4]), h=std::stoul(argv[5]), rate=std::stoul(argv[6]);
    unsigned kbps=std::stoul(argv[7]), history=std::stoul(argv[8]);
    if(w<320 || h<180 || w>1920 || h>1080 || (w|h)%2 || rate<5 || rate>60 ||
       kbps<500 || kbps>20000 || history>330) return 2;
    winrt::handle game(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid));
    wchar_t path[32768];
    DWORD length=_countof(path);
    if(!game || !QueryFullProcessImageNameW(game.get(),0,path,&length)) return 3;
    if(!synthetic && (length<8 || _wcsicmp(path+length-8,L"\\BF2.exe")!=0)) return 3;
    if(!synthetic && !cap::GraphicsCaptureSession::IsSupported()) return 4;
    Scaler scaler(w,h);
    Encoder encoder(w,h,rate,kbps,history);
    std::unique_ptr<WindowStream> stream;
    Tick period=second/rate, last=0, next=0, retry=0;
    std::vector<BYTE> pattern;
    if(synthetic) pattern.resize(w*h*3/2,128);
    HANDLE pipe=GetStdHandle(STD_INPUT_HANDLE);
    std::string pending;
    std::cout<<"ready"<<std::endl;
    for(;;) {
        DWORD available=0;
        if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr)) break;
        encoder.poll();
        if(available) {
            // A redirected .NET console may emit a UTF-8 BOM separately, before
            // the first request. Never block capture waiting for a full line.
            char text[96];
            DWORD read=0;
            if(!ReadFile(pipe,text,std::min<DWORD>(sizeof(text),available),&read,nullptr) || !read) break;
            pending.append(text,read);
            if(pending.size()>96) return 5;
            if(pending.find('\n')==std::string::npos) continue;
            if(pending.compare(0,3,"\xEF\xBB\xBF")==0) pending.erase(0,3);
            std::istringstream cmd(pending);
            pending.clear();
            Tick from=0,to=0;
            if(!(cmd>>from>>to) || to<=from) return 5;
            unsigned n=encoder.save(origin+from,origin+to,origin);
            std::cout<<n<<std::endl;
        }
        Tick now=clock100ns();
        if(synthetic) {
            if(now>=next && encoder.ready()) {
                encoder.encode(now,pattern.data(),w);
                next=now+period;
            }
            Sleep(4);
            continue;
        }
        HWND hwnd=GetForegroundWindow();
        bool active=WaitForSingleObject(game.get(),0)==WAIT_TIMEOUT && owns(hwnd,pid);
        if(stream && (!active || stream->window!=hwnd)) stream.reset();
        if(active && !stream && now>=retry) {
            try { stream=std::make_unique<WindowStream>(hwnd,pid,scaler); }
            catch(const winrt::hresult_error& e) {
                std::cerr<<"WGC 0x"<<std::hex<<unsigned(e.code().value)<<std::endl;
                retry=now+second;
            } catch(const std::runtime_error&) { retry=now+second; }
        }
        if(stream && encoder.ready() && now>=next) {
            try {
                if(stream->take(scaler,encoder,last,period-std::min<Tick>(period/10,12000),pid))
                    next=last+period-10000;
            } catch(const winrt::hresult_error& e) {
                // A window can disappear during a mode switch. Keep the previous clip.
                std::cerr<<"WGC frame 0x"<<std::hex<<unsigned(e.code().value)<<std::endl;
                stream.reset();
                retry=now+second;
            }
        }
        Sleep(stream ? 4 : 30);
    }
    return 0;
}

int main(int argc,char** argv) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        check_hresult(MFStartup(MF_VERSION));
        int status=argc==2 && std::string(argv[1])=="--test"?selfTest():record(argc,argv);
        MFShutdown();
        return status;
    } catch(const winrt::hresult_error& e) {
        std::cerr<<"HRESULT "<<std::hex<<unsigned(e.code().value)<<" "<<winrt::to_string(e.message())<<std::endl;
    } catch(const std::exception& e) { std::cerr<<e.what()<<std::endl; }
    return 1;
}
