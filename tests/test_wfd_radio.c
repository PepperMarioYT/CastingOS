/* Run the production routing helpers against a mock supplicant control socket.
   No root access, Wi-Fi hardware, or system configuration changes required. */
#define main wfd_radio_main
#include "../src/wfd_radio.c"
#undef main
#include <assert.h>

struct Exchange {const char *command,*reply;};
static pid_t mock_socket(int *fd,const struct Exchange *steps,size_t count){
    int pair[2];assert(socketpair(AF_UNIX,SOCK_DGRAM,0,pair)==0);
    pid_t p=fork();assert(p>=0);
    if(!p){
        close(pair[0]);
        for(size_t i=0;i<count;i++){
            struct pollfd q={pair[1],POLLIN,0};
            if(poll(&q,1,4000)!=1)_exit(11);
            char cmd[200];ssize_t n=recv(pair[1],cmd,sizeof cmd-1,0);
            if(n<=0)_exit(12);
            cmd[n]=0;
            if(strcmp(cmd,steps[i].command))_exit(13);
            if(send(pair[1],steps[i].reply,strlen(steps[i].reply),0)<0)_exit(14);
        }
        close(pair[1]);_exit(0);
    }
    close(pair[1]);*fd=pair[0];return p;
}
static void finish(pid_t p,int fd){
    int st;close(fd);assert(waitpid(p,&st,0)==p);assert(WIFEXITED(st)&&WEXITSTATUS(st)==0);
}
static bool modes(const char *text){
    FILE *f=fmemopen((void *)text,strlen(text),"r");assert(f);
    bool yes=wfd_supported_modes(f);fclose(f);return yes;
}
int main(void){
    assert(!modes("Supported interface modes:\n * IBSS\n * managed\n * AP\n * AP/VLAN\n * monitor\nBand 1:\nSupported TX frame types:\n * P2P-client: 0x40\n * P2P-GO: 0x40\n"));
    assert(modes("Supported interface modes:\n * managed\n * P2P-client\n * P2P-GO\nBand 1:\n"));
    assert(!modes("Supported interface modes:\n * P2P-client\nBand 1:\nSupported RX frame types:\n * P2P-GO: 0x40\n"));
    assert(!modes("Supported TX frame types:\n * P2P-client: 0x40\n * P2P-GO: 0x40\n"));
    puts("Exact supported-interface-mode parser rejects misleading frame-type tables.");
    const struct Exchange global_ok[]={
        {"SET wifi_display 1","OK\n"},
        {"WFD_SUBELEM_SET 0 000600111c440064","OK\n"}
    };
    pid_t g=mock_socket(&global_ctl,global_ok,2);
    ctl=-1;assert(wfd_setting(global_ok[0].command));assert(wfd_setting(global_ok[1].command));
    finish(g,global_ctl);global_ctl=-1;

    const struct Exchange rejected[]={{"SET wifi_display 1","FAIL\n"}};
    const struct Exchange interface_fallback[]={{"SET wifi_display 1","OK\n"}};
    g=mock_socket(&global_ctl,rejected,1);
    pid_t i=mock_socket(&ctl,interface_fallback,1);
    assert(wfd_setting("SET wifi_display 1"));
    finish(g,global_ctl);finish(i,ctl);global_ctl=ctl=-1;

    g=mock_socket(&global_ctl,rejected,1);
    i=mock_socket(&ctl,rejected,1);
    assert(!wfd_setting("SET wifi_display 1"));
    finish(g,global_ctl);finish(i,ctl);global_ctl=ctl=-1;

    const struct Exchange find_fallback[]={
        {"P2P_FIND","FAIL\n"},
        {"P2P_FIND type=social","OK\n"}
    };
    i=mock_socket(&ctl,find_fallback,2);
    assert(discovery());finish(i,ctl);ctl=-1;

    const struct Exchange find_global[]={{"P2P_FIND","OK\n"}};
    g=mock_socket(&global_ctl,find_global,1);
    assert(discovery());finish(g,global_ctl);global_ctl=-1;
    WfdPeerTracker tracker={0};WfdDiagnostic display={0},parsed={0};
    assert(wd_event(&tracker,"P2P-DEVICE-FOUND 02:11:22:33:44:55 name='Windows PC'"));
    assert(!wd_event(&tracker,"P2P-DEVICE-FOUND 02:11:22:33:44:55 name='Windows PC'"));
    assert(wd_event(&tracker,"P2P-DEVICE-FOUND 02:11:22:33:44:66 name='Phone'"));
    assert(!wd_event(&tracker,"P2P-DEVICE-FOUND invalid name='Fake'"));
    assert(!wd_event(&tracker,"P2P-DEVICE-FOUND 02:11:22:33:44:77extra name='Fake'"));
    wd_peers(&display,&tracker);assert(display.count==2&&!strcmp(display.nearby[0],"Windows PC"));
    assert(wd_event(&tracker,"P2P-DEVICE-LOST 02:11:22:33:44:55"));
    wd_peers(&display,&tracker);assert(display.count==1&&!strcmp(display.nearby[0],"Phone"));
    assert(wd_event(&tracker,"P2P-DEVICE-FOUND 02:11:22:33:44:88 name='Bad\nName'"));
    wd_peers(&display,&tracker);assert(!strcmp(display.nearby[1],"Bad?Name"));
    strcpy(display.iface,"wlan0");strcpy(display.driver,"8821au");strcpy(display.name,"Casting OS");
    display.capability=WD_ACCEPTED;display.advertisement=WD_CONFIRMED;display.discovery=WD_ACCEPTED;
    char snapshot[512]={0};FILE *f=fmemopen(snapshot,sizeof snapshot,"w");assert(f&&wd_emit(f,&display));fclose(f);
    f=fmemopen(snapshot,strlen(snapshot),"r");assert(f&&wd_parse(f,&parsed));fclose(f);
    assert(!strcmp(parsed.driver,"8821au")&&parsed.count==2&&parsed.advertisement==WD_CONFIRMED);
    f=fmemopen(snapshot,8,"r");assert(f&&!wd_parse(f,&parsed));fclose(f);
    puts("Diagnostic snapshots: bounded unique peers, lost peers, sanitized names, valid round trip, truncated snapshot rejected.");
    puts("Global-first WFD enable and advertising, fallback, failure and P2P discovery routing passed");
    return 0;
}
