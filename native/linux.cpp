// SPDX-License-Identifier: MIT
#include "kvcore.hpp"
#include <gtk/gtk.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <mutex>
#include <memory>
namespace {
GtkWidget *ip,*pin,*status,*start,*stop_button,*find_button;
std::thread worker;std::atomic<bool> stopping{false},running{false};
std::mutex lock;std::string message,found;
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
    kv::Frame frame(){
        Window root=DefaultRootWindow(d);XWindowAttributes a{};
        if(!XGetWindowAttributes(d,root,&a)||a.width<=0||a.height<=0)throw std::runtime_error("Screen dimensions unavailable");
        auto [w,h]=kv::dimensions(a.width,a.height);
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
void find(GtkButton*,gpointer){launch([]{report("Looking for receivers...");auto r=kv::discover();if(r.size()==1){std::lock_guard<std::mutex> guard(lock);found=r[0].ip;message="Found "+r[0].name+" ("+r[0].ip+")";}else if(r.empty())report("No idle receivers found. Enter its IP.");else{std::string m="Multiple receivers; enter the correct IP: ";for(auto& a:r)m+=a.ip+" ";report(m);}});}
void begin(GtkButton*,gpointer){
    std::string a=gtk_entry_get_text(GTK_ENTRY(ip)),p=gtk_entry_get_text(GTK_ENTRY(pin));
    launch([a,p]{report("Connecting...");std::unique_ptr<Capture> c;kv::cast(a,p,kv::port,stopping,[&]{if(!c)c=std::make_unique<Capture>();return c->frame();},report);report("Stopped.");});
}
void halt(GtkButton*,gpointer){stopping=true;report("Stopping...");}
gboolean refresh(gpointer){
    std::lock_guard<std::mutex> guard(lock);
    if(!message.empty()){gtk_label_set_text(GTK_LABEL(status),message.c_str());message.clear();}
    if(!found.empty()){gtk_entry_set_text(GTK_ENTRY(ip),found.c_str());found.clear();}
    bool active=running.load();for(auto* w:{ip,pin,start,find_button})gtk_widget_set_sensitive(w,!active);
    gtk_widget_set_sensitive(stop_button,active);return G_SOURCE_CONTINUE;
}
void label(GtkWidget* box,const char* text){auto* l=gtk_label_new(text);gtk_label_set_xalign(GTK_LABEL(l),0);gtk_label_set_line_wrap(GTK_LABEL(l),TRUE);gtk_box_pack_start(GTK_BOX(box),l,FALSE,FALSE,0);}
}
int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1])=="--self-test")return kv::self_test();
    if(!XInitThreads())return 1;gtk_init(&argc,&argv);
    auto* win=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win),"KVMCast");gtk_window_set_default_size(GTK_WINDOW(win),430,325);
    gtk_container_set_border_width(GTK_CONTAINER(win),20);
    auto* box=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);gtk_container_add(GTK_CONTAINER(win),box);
    label(box,"KVMCast — Cast your screen");label(box,"Receiver IP address");
    auto* row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);gtk_box_pack_start(GTK_BOX(box),row,FALSE,FALSE,0);
    ip=gtk_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(ip),"192.168.1.100");gtk_box_pack_start(GTK_BOX(row),ip,TRUE,TRUE,0);
    find_button=gtk_button_new_with_label("Find");gtk_box_pack_start(GTK_BOX(row),find_button,FALSE,FALSE,0);
    label(box,"8-digit pairing code");pin=gtk_entry_new();gtk_entry_set_max_length(GTK_ENTRY(pin),8);gtk_entry_set_visibility(GTK_ENTRY(pin),FALSE);gtk_box_pack_start(GTK_BOX(box),pin,FALSE,FALSE,0);
    label(box,"Video is not encrypted. Use a trusted LAN.\nThis version captures the X11 desktop; audio and Wayland are not supported.");
    row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);gtk_box_pack_start(GTK_BOX(box),row,FALSE,FALSE,0);
    start=gtk_button_new_with_label("Start casting");stop_button=gtk_button_new_with_label("Stop");
    gtk_box_pack_start(GTK_BOX(row),start,TRUE,TRUE,0);gtk_box_pack_start(GTK_BOX(row),stop_button,TRUE,TRUE,0);
    status=gtk_label_new("Find a receiver or enter its IP.");gtk_label_set_xalign(GTK_LABEL(status),0);gtk_label_set_line_wrap(GTK_LABEL(status),TRUE);gtk_box_pack_start(GTK_BOX(box),status,FALSE,FALSE,0);
    g_signal_connect(find_button,"clicked",G_CALLBACK(find),nullptr);g_signal_connect(start,"clicked",G_CALLBACK(begin),nullptr);g_signal_connect(stop_button,"clicked",G_CALLBACK(halt),nullptr);
    g_signal_connect(win,"destroy",G_CALLBACK(gtk_main_quit),nullptr);
    auto timer=g_timeout_add(100,refresh,nullptr);gtk_widget_show_all(win);refresh(nullptr);gtk_main();g_source_remove(timer);
    stopping=true;if(worker.joinable())worker.join();return 0;
}
