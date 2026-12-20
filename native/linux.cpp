// SPDX-License-Identifier: MIT
#include "kvcore.hpp"
#include <gtk/gtk.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <mutex>
#include <memory>
namespace {
GtkWidget *ip,*pin,*status,*start,*stop_button,*find_button,*devices_box,*quality,*share_button,*win;
std::thread worker;std::atomic<bool> stopping{false},running{false};
std::mutex lock;std::string message;std::vector<kv::Receiver> discovered,visible;bool devices_ready=false;
void report(std::string m){std::lock_guard<std::mutex> guard(lock);message=std::move(m);}
template<class F>void launch(F fn){
    if(running)return;if(worker.joinable())worker.join();stopping=false;running=true;
    worker=std::thread([fn]{try{fn();}catch(const std::exception& e){report(stopping?"Stopped.":e.what());}running=false;});
}
unsigned char channel(unsigned long pixel,unsigned long mask){
    if(!mask)return 0;unsigned shift=0;while(!(mask&1)){mask>>=1;shift++;}
    return static_cast<unsigned char>(((pixel>>shift)&mask)*255UL/mask);
}
class Capture {
    Display* d=nullptr;
public:
    Capture(){
        const char* session=g_getenv("XDG_SESSION_TYPE");
        if((session&&std::string(session)=="wayland")||g_getenv("WAYLAND_DISPLAY"))
            throw std::runtime_error("Wayland capture is not supported in this build. Use an X11 session.");
        d=XOpenDisplay(nullptr);if(!d)throw std::runtime_error("Could not open X11 display");
    }
    ~Capture(){if(d)XCloseDisplay(d);}
    kv::Frame frame(kv::Quality quality){
        Window root=DefaultRootWindow(d);XWindowAttributes a{};
        if(!XGetWindowAttributes(d,root,&a)||a.width<=0||a.height<=0)throw std::runtime_error("Screen dimensions unavailable");
        auto [w,h]=kv::dimensions(a.width,a.height,quality);
        XImage* raw=XGetImage(d,root,0,0,a.width,a.height,AllPlanes,ZPixmap);
        if(!raw)throw std::runtime_error("Screen capture failed");
        auto free_image=[](XImage* x){XDestroyImage(x);};std::unique_ptr<XImage,decltype(free_image)> x(raw,free_image);
        auto unref=[](GdkPixbuf* p){g_object_unref(p);};
        std::unique_ptr<GdkPixbuf,decltype(unref)> pix(gdk_pixbuf_new(GDK_COLORSPACE_RGB,FALSE,8,w,h),unref);
        if(!pix)throw std::runtime_error("Could not allocate frame");
        auto pixels=gdk_pixbuf_get_pixels(pix.get());auto stride=gdk_pixbuf_get_rowstride(pix.get());
        for(unsigned y=0;y<h;y++)for(unsigned i=0;i<w;i++){
            auto p=XGetPixel(raw,i*unsigned(a.width)/w,y*unsigned(a.height)/h);
            auto dst=pixels+y*stride+i*3;dst[0]=channel(p,raw->red_mask);dst[1]=channel(p,raw->green_mask);dst[2]=channel(p,raw->blue_mask);
        }
        gchar* buf=nullptr;gsize size=0;GError* err=nullptr;
        if(!gdk_pixbuf_save_to_buffer(pix.get(),&buf,&size,"jpeg",&err,"quality","65",nullptr)){
            std::string reason=err?err->message:"JPEG encoding failed";if(err)g_error_free(err);throw std::runtime_error(reason);
        }
        std::unique_ptr<gchar,decltype(&g_free)> data(buf,g_free);
        return {w,h,std::vector<unsigned char>(buf,buf+size)};
    }
};
void find(GtkButton*,gpointer){launch([]{report("Finding nearby receivers...");auto r=kv::discover();std::lock_guard<std::mutex> guard(lock);discovered=std::move(r);devices_ready=true;message=discovered.empty()?"No idle receivers found. Enter an address manually.":"Select a receiver and enter its pairing code.";});}
void selected(GtkComboBox* box,gpointer){int i=gtk_combo_box_get_active(box)-1;if(i>=0&&size_t(i)<visible.size())gtk_entry_set_text(GTK_ENTRY(ip),visible[i].ip.c_str());}
unsigned receiver_port(const std::string& a){int i=gtk_combo_box_get_active(GTK_COMBO_BOX(devices_box))-1;return i>=0&&size_t(i)<visible.size()&&visible[i].ip==a?visible[i].port:kv::port;}
void begin(GtkButton*,gpointer){
    std::string a=gtk_entry_get_text(GTK_ENTRY(ip)),p=gtk_entry_get_text(GTK_ENTRY(pin));
    auto q=gtk_combo_box_get_active(GTK_COMBO_BOX(quality))==1?kv::Quality::detail:kv::Quality::fast;auto port=receiver_port(a);
    launch([a,p,q,port]{report("Connecting...");std::unique_ptr<Capture> c;kv::cast(a,p,port,stopping,[&]{if(!c)c=std::make_unique<Capture>();return c->frame(q);},report);report("Disconnected.");});
}
void share(GtkButton*,gpointer){
    std::string a=gtk_entry_get_text(GTK_ENTRY(ip)),p=gtk_entry_get_text(GTK_ENTRY(pin));
    if(!kv::valid_pin(p)){report("Enter the eight-digit pairing code.");return;}
    auto* dialog=gtk_file_chooser_dialog_new("Share media",GTK_WINDOW(win),GTK_FILE_CHOOSER_ACTION_OPEN,"Cancel",GTK_RESPONSE_CANCEL,"Share",GTK_RESPONSE_ACCEPT,nullptr);
    auto* filter=gtk_file_filter_new();gtk_file_filter_set_name(filter,"Images, audio and video");
    for(auto* type:{"*.jpg","*.jpeg","*.png","*.webp","*.bmp","*.gif","*.wav","*.mp3","*.flac","*.ogg","*.mp4","*.mkv","*.webm"})gtk_file_filter_add_pattern(filter,type);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog),filter);
    if(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT){gchar* f=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));if(f){std::filesystem::path path(f);g_free(f);launch([a,p,path]{kv::share_media(a,p,path,stopping,report);});}}
    gtk_widget_destroy(dialog);
}
void halt(GtkButton*,gpointer){stopping=true;report("Stopping...");}
gboolean refresh(gpointer){
    std::lock_guard<std::mutex> guard(lock);
    if(!message.empty()){gtk_label_set_text(GTK_LABEL(status),message.c_str());message.clear();}
    if(devices_ready){visible=std::move(discovered);devices_ready=false;gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(devices_box));gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(devices_box),"Enter manually");
        for(auto& d:visible){auto line=d.name+"  -  "+d.ip;gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(devices_box),line.c_str());}
        gtk_combo_box_set_active(GTK_COMBO_BOX(devices_box),visible.size()==1?1:0);}
    bool active=running.load();for(auto* w:{ip,pin,start,find_button,devices_box,quality,share_button})gtk_widget_set_sensitive(w,!active);
    gtk_widget_set_sensitive(stop_button,active);return G_SOURCE_CONTINUE;
}
GtkWidget* label(GtkWidget* box,const char* text,const char* style=nullptr){auto* l=gtk_label_new(text);gtk_label_set_xalign(GTK_LABEL(l),0);gtk_label_set_line_wrap(GTK_LABEL(l),TRUE);if(style)gtk_style_context_add_class(gtk_widget_get_style_context(l),style);gtk_box_pack_start(GTK_BOX(box),l,FALSE,FALSE,0);return l;}
GtkWidget* row(GtkWidget* box){auto* r=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,10);gtk_box_pack_start(GTK_BOX(box),r,FALSE,FALSE,0);return r;}
void pack(GtkWidget* box,GtkWidget* child,bool expand){gtk_box_pack_start(GTK_BOX(box),child,expand,expand,0);}
}
int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1])=="--self-test")return kv::self_test();
    if(!XInitThreads())return 1;gtk_init(&argc,&argv);
    win=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win),"KVMCast");gtk_window_set_default_size(GTK_WINDOW(win),500,560);
    gtk_container_set_border_width(GTK_CONTAINER(win),24);
    auto* css=gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,".title {font-size:26px; font-weight:700;} .muted {opacity:0.78; font-size:12px;} .status {padding:10px;}",-1,nullptr);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);g_object_unref(css);
    auto* box=gtk_box_new(GTK_ORIENTATION_VERTICAL,11);gtk_container_add(GTK_CONTAINER(win),box);
    label(box,"KVMCast","title");label(box,"Cast to a nearby display","muted");
    label(box,"Receiver");auto* r=row(box);
    devices_box=gtk_combo_box_text_new();gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(devices_box),"Enter manually");gtk_combo_box_set_active(GTK_COMBO_BOX(devices_box),0);pack(r,devices_box,true);
    find_button=gtk_button_new_with_label("Find");pack(r,find_button,false);
    ip=gtk_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(ip),"Receiver IPv4 address");pack(box,ip,false);
    label(box,"Pairing code");pin=gtk_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(pin),"8 digits shown on the receiver");gtk_entry_set_max_length(GTK_ENTRY(pin),8);gtk_entry_set_visibility(GTK_ENTRY(pin),FALSE);pack(box,pin,false);
    label(box,"Screen quality");quality=gtk_combo_box_text_new();gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(quality),"Fast - up to 480p");gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(quality),"Detail - up to 1280 px wide");gtk_combo_box_set_active(GTK_COMBO_BOX(quality),0);pack(box,quality,false);
    r=row(box);start=gtk_button_new_with_label("Start casting");gtk_style_context_add_class(gtk_widget_get_style_context(start),"suggested-action");stop_button=gtk_button_new_with_label("Stop");pack(r,start,true);pack(r,stop_button,false);
    share_button=gtk_button_new_with_label("Share media...");pack(box,share_button,false);
    status=label(box,"Find a receiver or enter its address.","status");label(box,"Trusted LAN only: screen and files are not encrypted. X11 screen capture; no Wayland or audio.","muted");
    g_signal_connect(devices_box,"changed",G_CALLBACK(selected),nullptr);g_signal_connect(find_button,"clicked",G_CALLBACK(find),nullptr);g_signal_connect(start,"clicked",G_CALLBACK(begin),nullptr);g_signal_connect(stop_button,"clicked",G_CALLBACK(halt),nullptr);g_signal_connect(share_button,"clicked",G_CALLBACK(share),nullptr);
    g_signal_connect(win,"destroy",G_CALLBACK(gtk_main_quit),nullptr);
    auto timer=g_timeout_add(100,refresh,nullptr);gtk_widget_show_all(win);refresh(nullptr);gtk_main();g_source_remove(timer);
    stopping=true;if(worker.joinable())worker.join();return 0;
}
