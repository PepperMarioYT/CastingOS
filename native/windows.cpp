// SPDX-License-Identifier: MIT
#include "kvcore.hpp"
#include <windows.h>
#include <gdiplus.h>
#include <objidl.h>
#include <commdlg.h>
#include <commctrl.h>
#include <mutex>
#include <memory>
using namespace Gdiplus;
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
namespace {
HWND ip,pin,status,start,stopButton,findButton,deviceBox,qualityBox,shareButton;
HFONT normalFont=nullptr,titleFont=nullptr;int dpi=96;
std::thread worker;std::atomic<bool> stopping{false},running{false};
std::mutex lock;std::string message;std::vector<kv::Receiver> discovered,visible;bool devicesReady=false;
void report(std::string m){std::lock_guard<std::mutex> guard(lock);message=std::move(m);}
std::string value(HWND w){char text[128]{};GetWindowTextA(w,text,sizeof(text));return text;}
struct ScreenDC{HDC h=GetDC(nullptr);~ScreenDC(){if(h)ReleaseDC(nullptr,h);}};
struct MemoryDC{HDC h;explicit MemoryDC(HDC screen):h(CreateCompatibleDC(screen)){}~MemoryDC(){if(h)DeleteDC(h);}};
struct BitmapHandle{HBITMAP h;~BitmapHandle(){if(h)DeleteObject(h);}};
kv::Frame capture(kv::Quality quality){
    ScreenDC screen;if(!screen.h)throw std::runtime_error("Screen capture unavailable");
    unsigned sw=GetSystemMetrics(SM_CXSCREEN),sh=GetSystemMetrics(SM_CYSCREEN);
    auto [w,h]=kv::dimensions(sw,sh,quality);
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
    ULONG jpegQuality=65;EncoderParameters params{};params.Count=1;params.Parameter[0].Guid=EncoderQuality;params.Parameter[0].NumberOfValues=1;params.Parameter[0].Type=EncoderParameterValueTypeLong;params.Parameter[0].Value=&jpegQuality;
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
int px(int x){return MulDiv(x,dpi,96);}
HWND control(HWND parent,const char* kind,const char* text,DWORD style,int x,int y,int w,int h,int id=0){
    auto child=CreateWindowExA(!strcmp(kind,"EDIT")?WS_EX_CLIENTEDGE:0,kind,text,WS_CHILD|WS_VISIBLE|style,px(x),px(y),px(w),px(h),parent,reinterpret_cast<HMENU>(static_cast<intptr_t>(id)),GetModuleHandle(nullptr),nullptr);
    SendMessage(child,WM_SETFONT,reinterpret_cast<WPARAM>(normalFont),TRUE);return child;
}
int selected(HWND combo){return static_cast<int>(SendMessage(combo,CB_GETCURSEL,0,0));}
unsigned receiver_port(const std::string& host){int i=selected(deviceBox)-1;return i>=0&&size_t(i)<visible.size()&&visible[i].ip==host?visible[i].port:kv::port;}
void choose_media(HWND parent){
    auto a=value(ip),p=value(pin);if(!kv::valid_pin(p)){report("Enter the eight-digit pairing code.");return;}
    wchar_t path[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=parent;
    dialog.lpstrFilter=L"Images, audio and video\0*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.gif;*.wav;*.mp3;*.flac;*.ogg;*.mp4;*.mkv;*.webm\0All files\0*.*\0";
    dialog.lpstrFile=path;dialog.nMaxFile=static_cast<DWORD>(sizeof(path)/sizeof(path[0]));
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(GetOpenFileNameW(&dialog)){std::filesystem::path file(path);launch([a,p,file]{kv::share_media(a,p,file,stopping,report);});}
}
LRESULT CALLBACK window(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{
        auto heading=control(w,"STATIC","KVMCast",0,24,18,450,38);SendMessage(heading,WM_SETFONT,reinterpret_cast<WPARAM>(titleFont),TRUE);
        control(w,"STATIC","Cast to a nearby display",0,25,61,450,23);
        control(w,"STATIC","Receiver",0,24,96,450,22);
        deviceBox=control(w,"COMBOBOX","",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,24,121,326,220,4);
        SendMessageA(deviceBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>("Enter manually"));SendMessage(deviceBox,CB_SETCURSEL,0,0);
        findButton=control(w,"BUTTON","Find",BS_PUSHBUTTON|WS_TABSTOP,365,121,109,28,1);
        ip=control(w,"EDIT","",ES_AUTOHSCROLL|WS_TABSTOP,24,165,450,30);
        SendMessageW(ip,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(L"Receiver IPv4 address"));
        control(w,"STATIC","Pairing code",0,24,209,450,22);
        pin=control(w,"EDIT","",ES_NUMBER|ES_PASSWORD|WS_TABSTOP,24,235,450,30);
        SendMessage(pin,EM_SETLIMITTEXT,8,0);SendMessageW(pin,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(L"8 digits shown on receiver"));
        control(w,"STATIC","Screen quality",0,24,280,450,22);
        qualityBox=control(w,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,24,306,450,140,5);
        SendMessageA(qualityBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>("Fast - up to 480p"));
        SendMessageA(qualityBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>("Detail - up to 1280 px wide"));SendMessage(qualityBox,CB_SETCURSEL,0,0);
        start=control(w,"BUTTON","Start casting",BS_PUSHBUTTON|WS_TABSTOP,24,353,326,38,2);
        stopButton=control(w,"BUTTON","Stop",BS_PUSHBUTTON|WS_TABSTOP,365,353,109,38,3);
        shareButton=control(w,"BUTTON","Share media...",BS_PUSHBUTTON|WS_TABSTOP,24,401,450,36,6);
        status=control(w,"STATIC","Find a receiver or enter its address.",0,24,454,450,57);
        control(w,"STATIC","Trusted LAN only: screen and files are not encrypted.\r\nPrimary screen capture; audio is not sent.",0,24,516,450,50);
        SetTimer(w,1,100,nullptr);return 0;}
    case WM_COMMAND:
        if(LOWORD(wp)==1)launch([]{report("Finding nearby receivers...");auto r=kv::discover();std::lock_guard<std::mutex> guard(lock);discovered=std::move(r);devicesReady=true;message=discovered.empty()?"No idle receivers found. Enter an address manually.":"Select a receiver and enter its pairing code.";});
        if(LOWORD(wp)==2){auto a=value(ip),p=value(pin);auto q=selected(qualityBox)==1?kv::Quality::detail:kv::Quality::fast;auto port=receiver_port(a);launch([a,p,q,port]{report("Connecting...");kv::cast(a,p,port,stopping,[q]{return capture(q);},report);report("Disconnected.");});}
        if(LOWORD(wp)==3){stopping=true;report("Stopping...");}
        if(LOWORD(wp)==4&&HIWORD(wp)==CBN_SELCHANGE){int i=selected(deviceBox)-1;if(i>=0&&size_t(i)<visible.size())SetWindowTextA(ip,visible[i].ip.c_str());}
        if(LOWORD(wp)==6)choose_media(w);return 0;
    case WM_TIMER:{
        std::lock_guard<std::mutex> guard(lock);
        if(!message.empty()){SetWindowTextA(status,message.c_str());message.clear();}
        if(devicesReady){visible=std::move(discovered);devicesReady=false;SendMessage(deviceBox,CB_RESETCONTENT,0,0);
            SendMessageA(deviceBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>("Enter manually"));
            for(auto& d:visible){auto line=d.name+"  -  "+d.ip;SendMessageA(deviceBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(line.c_str()));}
            SendMessage(deviceBox,CB_SETCURSEL,visible.size()==1?1:0,0);if(visible.size()==1)SetWindowTextA(ip,visible[0].ip.c_str());}
        BOOL active=running.load();for(HWND child:{start,findButton,ip,pin,deviceBox,qualityBox,shareButton})EnableWindow(child,!active);EnableWindow(stopButton,active);return 0;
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
    SetProcessDPIAware();HDC screen=GetDC(nullptr);if(screen){dpi=GetDeviceCaps(screen,LOGPIXELSX);ReleaseDC(nullptr,screen);}
    normalFont=CreateFontA(-px(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
    titleFont=CreateFontA(-px(29),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");

    WNDCLASSA wc{};wc.lpfnWndProc=window;wc.hInstance=inst;wc.lpszClassName="KVMCastWindow";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    RegisterClassA(&wc);DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;RECT r{0,0,px(498),px(575)};AdjustWindowRect(&r,style,FALSE);
    HWND w=CreateWindowExA(0,wc.lpszClassName,"KVMCast",style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,inst,nullptr);
    if(!w){GdiplusShutdown(token);WSACleanup();return 1;}
    ShowWindow(w,show);MSG m;while(GetMessage(&m,nullptr,0,0)>0){if(!IsDialogMessage(w,&m)){TranslateMessage(&m);DispatchMessage(&m);}}
    stopping=true;if(worker.joinable())worker.join();DeleteObject(normalFont);DeleteObject(titleFont);GdiplusShutdown(token);WSACleanup();return 0;
}
