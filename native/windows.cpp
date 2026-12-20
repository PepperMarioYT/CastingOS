// SPDX-License-Identifier: MIT
#include "kvcore.hpp"
#include <windows.h>
#include <gdiplus.h>
#include <objidl.h>
#include <mutex>
#include <memory>
using namespace Gdiplus;
namespace {
HWND ip,pin,status,start,stopButton,findButton;
std::thread worker;std::atomic<bool> stopping{false},running{false};
std::mutex lock;std::string message,found;
void report(std::string m){std::lock_guard<std::mutex> guard(lock);message=std::move(m);}
std::string value(HWND w){char text[128]{};GetWindowTextA(w,text,sizeof(text));return text;}
struct ScreenDC{HDC h=GetDC(nullptr);~ScreenDC(){if(h)ReleaseDC(nullptr,h);}};
struct MemoryDC{HDC h;explicit MemoryDC(HDC screen):h(CreateCompatibleDC(screen)){}~MemoryDC(){if(h)DeleteDC(h);}};
struct BitmapHandle{HBITMAP h;~BitmapHandle(){if(h)DeleteObject(h);}};
kv::Frame capture(){
    ScreenDC screen;if(!screen.h)throw std::runtime_error("Screen capture unavailable");
    unsigned sw=GetSystemMetrics(SM_CXSCREEN),sh=GetSystemMetrics(SM_CYSCREEN);
    auto [w,h]=kv::dimensions(sw,sh);
    MemoryDC mem(screen.h);BitmapHandle bitmap{CreateCompatibleBitmap(screen.h,w,h)};
    if(!mem.h||!bitmap.h)throw std::runtime_error("Could not allocate capture");
    auto old=SelectObject(mem.h,bitmap.h);
    SetStretchBltMode(mem.h,HALFTONE);
    BOOL ok=StretchBlt(mem.h,0,0,w,h,screen.h,0,0,sw,sh,SRCCOPY|CAPTUREBLT);
    SelectObject(mem.h,old);if(!ok)throw std::runtime_error("Screen capture failed");
    Bitmap image(bitmap.h,nullptr);
    UINT count=0,size=0;GetImageEncodersSize(&count,&size);
    if(!size)throw std::runtime_error("JPEG encoder unavailable");
    std::vector<unsigned char> buf(size);
    auto codecs=reinterpret_cast<ImageCodecInfo*>(buf.data());
    if(GetImageEncoders(count,size,codecs)!=Ok)throw std::runtime_error("JPEG encoder unavailable");
    CLSID jpeg{};bool has=false;
    for(UINT i=0;i<count;i++)if(wcscmp(codecs[i].MimeType,L"image/jpeg")==0){jpeg=codecs[i].Clsid;has=true;break;}
    if(!has)throw std::runtime_error("JPEG encoder unavailable");
    IStream* raw=nullptr;if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&raw)))throw std::runtime_error("JPEG buffer failed");
    auto release=[](IStream* p){p->Release();};std::unique_ptr<IStream,decltype(release)> stream(raw,release);
    ULONG quality=65;EncoderParameters params{};params.Count=1;params.Parameter[0].Guid=EncoderQuality;params.Parameter[0].NumberOfValues=1;params.Parameter[0].Type=EncoderParameterValueTypeLong;params.Parameter[0].Value=&quality;
    if(image.Save(raw,&jpeg,&params)!=Ok)throw std::runtime_error("JPEG encoding failed");
    STATSTG st{};if(FAILED(raw->Stat(&st,STATFLAG_NONAME))||st.cbSize.QuadPart>4*1024*1024)throw std::runtime_error("JPEG buffer failed");
    LARGE_INTEGER zero{};if(FAILED(raw->Seek(zero,STREAM_SEEK_SET,nullptr)))throw std::runtime_error("JPEG buffer failed");
    kv::Frame frame{w,h,std::vector<unsigned char>(static_cast<size_t>(st.cbSize.QuadPart))};
    ULONG read=0;if(FAILED(raw->Read(frame.jpeg.data(),static_cast<ULONG>(frame.jpeg.size()),&read))||read!=frame.jpeg.size())throw std::runtime_error("JPEG buffer failed");
    return frame;
}
template<class F>void launch(F fn){
    if(running)return;if(worker.joinable())worker.join();stopping=false;running=true;
    worker=std::thread([fn](){try{fn();}catch(const std::exception& e){report(stopping?"Stopped.":e.what());}running=false;});
}
HWND control(HWND parent,const char* kind,const char* text,DWORD style,int x,int y,int w,int h,int id=0){
    auto child=CreateWindowExA(!strcmp(kind,"EDIT")?WS_EX_CLIENTEDGE:0,kind,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,parent,reinterpret_cast<HMENU>(static_cast<intptr_t>(id)),GetModuleHandle(nullptr),nullptr);
    SendMessage(child,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);return child;
}
LRESULT CALLBACK window(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:
        control(w,"STATIC","KVMCast - Cast your screen",0,20,16,390,22);
        control(w,"STATIC","Receiver IP address",0,20,48,180,20);
        ip=control(w,"EDIT","",ES_AUTOHSCROLL|WS_TABSTOP,20,70,260,27);
        findButton=control(w,"BUTTON","Find",BS_PUSHBUTTON|WS_TABSTOP,295,70,105,27,1);
        control(w,"STATIC","8-digit pairing code",0,20,109,300,20);
        pin=control(w,"EDIT","",ES_NUMBER|ES_PASSWORD|WS_TABSTOP,20,130,260,26);
        SendMessage(pin,EM_SETLIMITTEXT,8,0);
        control(w,"STATIC","Video is not encrypted. Use a trusted LAN.\r\nOnly the primary screen is shared. Audio is not sent.",0,20,168,390,44);
        start=control(w,"BUTTON","Start casting",BS_PUSHBUTTON|WS_TABSTOP,20,222,180,34,2);
        stopButton=control(w,"BUTTON","Stop",BS_PUSHBUTTON|WS_TABSTOP,220,222,180,34,3);
        status=control(w,"STATIC","Find a receiver or enter its IP.",0,20,270,390,80);
        SetTimer(w,1,100,nullptr);return 0;
    case WM_COMMAND:
        if(LOWORD(wp)==1)launch([]{report("Looking for receivers...");auto r=kv::discover();if(r.size()==1){std::lock_guard<std::mutex> guard(lock);found=r[0].ip;message="Found "+r[0].name+" ("+r[0].ip+")";}else if(r.empty())report("No idle receivers found. Enter its IP.");else{std::string m="Multiple receivers; enter the correct IP: ";for(auto& a:r)m+=a.ip+" ";report(m);}});
        if(LOWORD(wp)==2){auto a=value(ip),p=value(pin);launch([a,p]{report("Connecting...");kv::cast(a,p,kv::port,stopping,capture,report);report("Stopped.");});}
        if(LOWORD(wp)==3){stopping=true;report("Stopping...");}return 0;
    case WM_TIMER:{
        std::lock_guard<std::mutex> guard(lock);
        if(!message.empty()){SetWindowTextA(status,message.c_str());message.clear();}
        if(!found.empty()){SetWindowTextA(ip,found.c_str());found.clear();}
        BOOL active=running.load();EnableWindow(start,!active);EnableWindow(findButton,!active);EnableWindow(ip,!active);EnableWindow(pin,!active);EnableWindow(stopButton,active);return 0;
    }
    case WM_CLOSE:stopping=true;DestroyWindow(w);return 0;
    case WM_DESTROY:KillTimer(w,1);PostQuitMessage(0);return 0;
    default:return DefWindowProc(w,msg,wp,lp);
    }
}
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR cmd,int show){
    if(std::string(cmd)=="--self-test")return kv::self_test();
    WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return 1;
    ULONG_PTR token;GdiplusStartupInput input;if(GdiplusStartup(&token,&input,nullptr)!=Ok){WSACleanup();return 1;}
    SetProcessDPIAware();
    WNDCLASSA wc{};wc.lpfnWndProc=window;wc.hInstance=inst;wc.lpszClassName="KVMCastWindow";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    RegisterClassA(&wc);HWND w=CreateWindowExA(0,wc.lpszClassName,"KVMCast",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,445,396,nullptr,nullptr,inst,nullptr);
    if(!w){GdiplusShutdown(token);WSACleanup();return 1;}
    ShowWindow(w,show);MSG m;while(GetMessage(&m,nullptr,0,0)>0){if(!IsDialogMessage(w,&m)){TranslateMessage(&m);DispatchMessage(&m);}}
    stopping=true;if(worker.joinable())worker.join();GdiplusShutdown(token);WSACleanup();return 0;
}
