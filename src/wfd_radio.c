/* Privileged Wi-Fi Direct link controller. The untrusted RTSP/media parser is
   a separate worker. Only a locally accepted PBC request forms a group. */
#define _GNU_SOURCE
#include "wfd_shared.h"
#include "wfd_probe.h"
#include "wfd_diag.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static volatile sig_atomic_t stopped=0;
static WfdShared *s;
static int ctl=-1,events=-1,global_ctl=-1;
static char iface[IFNAMSIZ],group[IFNAMSIZ],pending[18],approved[18],source[16],local[16];
static pid_t supp=0,dhcp=0,media=0;
static WfdDiagnostic diag;
static WfdPeerTracker observed;
/* Snapshots are atomic and RAM-only. Diagnostics never modify the radio.
   Do not create or publish them during the standalone capability probe. */
static void diag_publish(void){
    FILE *f=fopen(WFD_DIAG_FILE ".tmp","w");if(!f)return;
    bool ok=wd_emit(f,&diag);if(fclose(f))ok=false;
    if(ok)rename(WFD_DIAG_FILE ".tmp",WFD_DIAG_FILE);
    else unlink(WFD_DIAG_FILE ".tmp");
}
static void diag_adapter(const char *ifname,unsigned capability){
    snprintf(diag.iface,sizeof diag.iface,"%s",ifname);diag.capability=capability;
    diag.driver[0]=0;char path[160],target[256];
    snprintf(path,sizeof path,"/sys/class/net/%s/device/driver/module",ifname);
    ssize_t n=readlink(path,target,sizeof target-1);
    if(n<0){snprintf(path,sizeof path,"/sys/class/net/%s/device/driver",ifname);n=readlink(path,target,sizeof target-1);}
    if(n>0){target[n]=0;const char *base=strrchr(target,'/');base=base?base+1:target;wd_clean(diag.driver,sizeof diag.driver,base,strlen(base));}
    diag_publish();
}
static long long clockms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000LL+t.tv_nsec/1000000;}
static void signal_stop(int sig){(void)sig;stopped=1;}
static bool stop(void){return stopped||atomic_load(&s->command)==WFD_STOP;}
static void status(unsigned phase,const char *message){snprintf(s->status,sizeof s->status,"%s",message);atomic_store_explicit(&s->phase,phase,memory_order_release);fprintf(stderr,"Casting WFD radio: %s\n",message);mkdir("/run/wfd",0700);FILE *f=fopen("/run/wfd/status","w");if(f){fprintf(f,"%s\n",message);fclose(f);}f=fopen("/run/wfd/radio.log","a");if(f){fprintf(f,"Status: %s\n",message);fclose(f);}}
static bool valid_iface(const char *x){return *x&&strlen(x)<IFNAMSIZ&&strcmp(x,".")&&strcmp(x,"..")&&strspn(x,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==strlen(x);}
static bool valid_mac(const char *p){if(strlen(p)!=17)return false;for(int i=0;i<17;i++)if(i%3==2?p[i]!=':':!isxdigit((unsigned char)p[i]))return false;return true;}
static bool valid_ip(const char *p){struct in_addr a;return inet_pton(AF_INET,p,&a)==1&&a.s_addr&&a.s_addr!=INADDR_BROADCAST;}
static pid_t launch(char *const argv[]){
    pid_t p=fork();if(p==0){prctl(PR_SET_PDEATHSIG,SIGTERM);execvp(argv[0],argv);_exit(127);}return p;
}
static bool run(char *const argv[],int timeout){
    pid_t p=launch(argv);if(p<0)return false;long long end=clockms()+timeout*1000;
    while(clockms()<end&&!stop()){int st;pid_t r=waitpid(p,&st,WNOHANG);if(r==p)return WIFEXITED(st)&&WEXITSTATUS(st)==0;usleep(50000);}
    kill(p,SIGKILL);waitpid(p,NULL,0);return false;
}
static void terminate(pid_t *p){if(*p<=0)return;kill(*p,SIGTERM);for(int i=0;i<20;i++){if(waitpid(*p,NULL,WNOHANG)!=0){*p=0;return;}usleep(50000);}kill(*p,SIGKILL);waitpid(*p,NULL,0);*p=0;}
static bool path_exists(const char *p){return access(p,F_OK)==0;}
static bool radio_capable(const char *ifname){
    char command[100];snprintf(command,sizeof command,"iw dev %s info 2>/dev/null",ifname);FILE *f=popen(command,"r");if(!f)return false;
    char line[256];int wiphy=-1;while(fgets(line,sizeof line,f))if(sscanf(line," wiphy %d",&wiphy)==1)break;pclose(f);if(wiphy<0||wiphy>4096)return false;
    snprintf(command,sizeof command,"iw phy phy%d info 2>/dev/null",wiphy);f=popen(command,"r");if(!f)return false;
    bool capable=wfd_supported_modes(f);pclose(f);return capable;
}
static bool find_radio(void){
    glob_t g={0};if(glob("/sys/class/net/*",0,NULL,&g)!=0){globfree(&g);return false;}
    char occupied[IFNAMSIZ]={0};
    for(size_t i=0;i<g.gl_pathc;i++){
        const char *p=strrchr(g.gl_pathv[i],'/');if(!p||!valid_iface(++p)||*p=='-')continue;
        char path[160];snprintf(path,sizeof path,"/sys/class/net/%s/phy80211",p);if(!path_exists(path))continue;
        if(!radio_capable(p)){if(!diag.iface[0])diag_adapter(p,WD_FAILED);FILE *d=fopen("/run/wfd/radio.log","a");if(d){fprintf(d,"%s: P2P client/GO capabilities not reported\n",p);fclose(d);}continue;}
        diag_adapter(p,WD_ACCEPTED);
        snprintf(path,sizeof path,"/run/wifi/%s/lock",p);if(path_exists(path))continue;
        snprintf(path,sizeof path,"/run/wifi/%s/control/%s",p,p);
        if(path_exists(path)){if(!occupied[0])strcpy(occupied,p);continue;}
        snprintf(path,sizeof path,"/sys/class/net/%s/carrier",p);
        FILE *f=fopen(path,"r");int carrier=0;if(f){if(fscanf(f,"%d",&carrier)!=1)carrier=0;fclose(f);}
        if(carrier)continue; /* Never take over an unmanaged association. */
        strcpy(iface,p);globfree(&g);return true;
    }globfree(&g);
    if(occupied[0]){
        status(WFD_SEARCH,"Temporarily pausing regular Wi-Fi for Miracast");
        char *args[]={"/bin/wifi","suspend",occupied,NULL};
        if(run(args,15)){strcpy(iface,occupied);diag_adapter(iface,WD_ACCEPTED);return true;}
    }
    return false;
}
static int unix_client(const char *remote,const char *localpath){
    int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);if(fd<0)return -1;
    struct sockaddr_un a={.sun_family=AF_UNIX},b={.sun_family=AF_UNIX};
    if(strlen(localpath)>=sizeof a.sun_path||strlen(remote)>=sizeof b.sun_path){close(fd);return -1;}
    strcpy(a.sun_path,localpath);strcpy(b.sun_path,remote);unlink(localpath);
    if(bind(fd,(struct sockaddr*)&a,sizeof a)<0||connect(fd,(struct sockaddr*)&b,sizeof b)<0){close(fd);unlink(localpath);return -1;}return fd;
}
static bool command(int fd,const char *cmd,char *reply,size_t len){
    if(fd<0||send(fd,cmd,strlen(cmd),MSG_NOSIGNAL)!=(ssize_t)strlen(cmd))return false;
    struct pollfd p={fd,POLLIN,0};if(poll(&p,1,1800)<=0)return false;
    ssize_t n=recv(fd,reply,len-1,0);if(n<=0)return false;reply[n]=0;return true;
}
static bool ok(int fd,const char *cmd){char reply[256];return command(fd,cmd,reply,sizeof reply)&&!strncmp(reply,"OK",2);}
/* SET wifi_display is a supplicant-global setting, not a configuration-file
   variable. Some versions reject it on the interface-specific P2P socket.
   Keep this socket private to the dedicated WFD supplicant. */
static bool logged_command(int fd,const char *route,const char *cmd,char *reply,size_t len){
    bool got=command(fd,cmd,reply,len);
    FILE *f=fopen("/run/wfd/radio.log","a");
    if(f){fprintf(f,"%s: %s: %s%s",route,cmd,got?reply:"no response",got&&strchr(reply,'\n')?"":"\n");fclose(f);}
    return got;
}
static bool logged_ok(int fd,const char *route,const char *cmd){
    char reply[256]={0};
    return logged_command(fd,route,cmd,reply,sizeof reply)&&!strncmp(reply,"OK",2);
}
static bool wfd_setting(const char *cmd){
    return logged_ok(global_ctl,"global",cmd)||logged_ok(ctl,"interface fallback",cmd);
}
static bool discovery(void){
    bool accepted=logged_ok(ctl,"P2P","P2P_FIND")||
           logged_ok(ctl,"P2P","P2P_FIND type=social")||
           logged_ok(global_ctl,"global fallback","P2P_FIND");
    diag.discovery=accepted?WD_ACCEPTED:WD_FAILED;
    if(s)diag_publish();
    return accepted;
}
static bool start_radio(void){
    mkdir("/run/wfd",0700);memset(&diag,0,sizeof diag);memset(&observed,0,sizeof observed);diag_publish();FILE *initial=fopen("/run/wfd/radio.log","w");if(initial){fputs("Wi-Fi Direct adapter discovery\n",initial);fclose(initial);}
    if(!find_radio()){status(WFD_ERROR,"No compatible Wi-Fi adapter available. Check your adapter or retry.");return false;}
    mkdir("/run/wfd",0700);mkdir("/run/wfd/control",0700);unlink("/run/wfd/addr");
    FILE *f=fopen("/run/wfd/supplicant.conf","w");if(!f)return false;
    char name[25]="Casting OS";FILE *nf=fopen("/run/casting-name","r");if(nf){if(fgets(name,sizeof name,nf))name[strcspn(name,"\r\n")]=0;fclose(nf);}if(!name[0]||strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -")!=strlen(name))strcpy(name,"Casting OS");
    snprintf(diag.name,sizeof diag.name,"%s",name);diag_publish();
    fprintf(f,"ctrl_interface=/run/wfd/control\nupdate_config=0\ndevice_name=%s\ndevice_type=7-0050F204-1\nconfig_methods=push_button\np2p_go_intent=7\n",name);
    /* The experimental build uses a single radio interface, with no forced
       concurrent station/group interface. Leave other drivers unchanged. */
    char driverpath[128],driver[128];snprintf(driverpath,sizeof driverpath,"/sys/class/net/%s/device/driver/module",iface);
    ssize_t n=readlink(driverpath,driver,sizeof driver-1);
    if(n>0){driver[n]=0;const char *mod=strrchr(driver,'/');if(mod&&!strcmp(mod+1,"8821au"))fputs("p2p_no_group_iface=1\n",f);}
    fclose(f);
    /* Only WLAN software blocks are lifted, just as in the regular Wi-Fi app. */
    glob_t g={0};if(glob("/sys/class/rfkill/*/type",0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc;i++){
        f=fopen(g.gl_pathv[i],"r");char b[32];bool wlan=f&&fgets(b,sizeof b,f)&&!strncmp(b,"wlan",4);if(f)fclose(f);
        if(wlan){char path[192];snprintf(path,sizeof path,"%.*s/soft",(int)(strlen(g.gl_pathv[i])-5),g.gl_pathv[i]);f=fopen(path,"w");if(f){fputs("0",f);fclose(f);}}
    }globfree(&g);
    char *up[]={"ip","link","set",iface,"up",NULL};if(!run(up,3))return false;
    unlink("/run/wfd/global");
    char *args[]={"wpa_supplicant","-D","nl80211","-i",iface,"-c","/run/wfd/supplicant.conf","-g","/run/wfd/global","-f","/run/wfd/supplicant.log",NULL};supp=launch(args);if(supp<0)return false;
    char path[100];
    for(int i=0;i<50&&!stop();i++){
        int st;if(waitpid(supp,&st,WNOHANG)==supp){supp=0;break;}
        if(global_ctl<0&&path_exists("/run/wfd/global")){
            global_ctl=unix_client("/run/wfd/global","/run/wfd/global-cmd");
        }
        snprintf(path,sizeof path,"/run/wfd/control/p2p-dev-%s",iface);
        if(!path_exists(path))snprintf(path,sizeof path,"/run/wfd/control/%s",iface);
        if(global_ctl>=0&&path_exists(path)){
            ctl=unix_client(path,"/run/wfd/cmd");
            /* Global monitor sees requests emitted on either the station or
               P2P-device interface of this dedicated supplicant. */
            events=unix_client("/run/wfd/global","/run/wfd/event");
            if(events>=0&&!ok(events,"ATTACH")){close(events);events=-1;}
            if(events<0){
                events=unix_client(path,"/run/wfd/event");
                if(events>=0&&!ok(events,"ATTACH")){close(events);events=-1;}
            }
            char pong[32]={0};
            if(ctl>=0&&events>=0&&command(global_ctl,"PING",pong,sizeof pong)&&!strncmp(pong,"PONG",4))break;
            if(ctl>=0)close(ctl);
            if(events>=0)close(events);
            ctl=events=-1;
        }
        usleep(200000);
    }
    if(ctl<0||events<0||global_ctl<0){status(WFD_ERROR,"Wi-Fi Direct control unavailable. See /run/wfd/supplicant.log");return false;}
    FILE *log=fopen("/run/wfd/radio.log","a");
    if(log){fprintf(log,"Interface: %s; P2P control: %s; global control: /run/wfd/global\n",iface,path);fclose(log);}
    if(!wfd_setting("SET wifi_display 1")){
        diag.advertisement=WD_FAILED;diag_publish();
        status(WFD_ERROR,"Wi-Fi Display enable failed on both control sockets. See /run/wfd/radio.log");return false;
    }
    char enabled[256]={0};
    if(logged_command(ctl,"P2P","GET wifi_display",enabled,sizeof enabled)&&enabled[0]=='0'){
        diag.capability=WD_FAILED;diag_publish();
        status(WFD_ERROR,"Wi-Fi Direct driver has not enabled P2P. Try another adapter; see radio.log");return false;
    }
    if(!wfd_setting("WFD_SUBELEM_SET 0 000600111c440064")){
        diag.advertisement=WD_FAILED;diag_publish();
        status(WFD_ERROR,"Wi-Fi Display sink advertisement rejected. See /run/wfd/radio.log");return false;
    }
    char advertised[256]={0};
    diag.advertisement=WD_ACCEPTED;
    if(logged_command(ctl,"P2P","WFD_SUBELEM_GET 0",advertised,sizeof advertised)){
        advertised[strcspn(advertised,"\r\n")]=0;
        if(!strcasecmp(advertised,"000600111c440064")||!strcasecmp(advertised,"00111c440064"))diag.advertisement=WD_CONFIRMED;
    }
    diag_publish();
    if(!discovery()){
        status(WFD_ERROR,"Wi-Fi Direct discovery rejected. See /run/wfd/radio.log");return false;
    }
    status(WFD_SEARCH,"Discover Casting OS in Windows or Android wireless display");return true;
}
static unsigned peer_port(void){
    char cmd[80],reply[2048];snprintf(cmd,sizeof cmd,"P2P_PEER %s",approved);
    if(command(ctl,cmd,reply,sizeof reply)){
        const char *p=strstr(reply,"wfd_subelems=");
        if(p){p+=13;/* Subelements: id (1 byte), size (2 bytes), data. */
            while(isxdigit((unsigned char)*p)&&strlen(p)>=6){
                unsigned id=0,len=0;if(sscanf(p,"%2x%4x",&id,&len)!=2||len>255||strlen(p)<6+len*2)break;
                if(id==0&&len>=6){unsigned port=0;if(sscanf(p+10,"%4x",&port)==1&&port&&port<=65535)return port;}
                p+=6+len*2;
            }
        }
    }return 7236;
}
static bool group_start(const char *role){
    char *up[]={"ip","link","set",group,"up",NULL};if(!run(up,3))return false;
    if(!strcmp(role,"GO")){
        char *addr[]={"ip","addr","add","192.168.49.1/24","dev",group,NULL};if(!run(addr,3))return false;
        FILE *f=fopen("/run/wfd/udhcpd.conf","w");if(!f)return false;
        fprintf(f,"start 192.168.49.2\nend 192.168.49.2\ninterface %s\nmax_leases 1\nlease_file /run/wfd/leases\npidfile /run/wfd/udhcpd.pid\noption subnet 255.255.255.0\noption lease 300\n",group);fclose(f);
        f=fopen("/run/wfd/leases","w");if(f)fclose(f);
        char *args[]={"udhcpd","-f","/run/wfd/udhcpd.conf",NULL};dhcp=launch(args);if(dhcp<0)return false;
        strcpy(local,"192.168.49.1");strcpy(source,"192.168.49.2");
    }else if(!strcmp(role,"client")){
        setenv("WFD_GROUP",group,1);char *args[]={"udhcpc","-n","-q","-f","-t","6","-T","2","-i",group,"-s","/bin/wfd-dhcp",NULL};
        if(!run(args,18))return false;
        FILE *f=fopen("/run/wfd/addr","r");if(!f)return false;int n=fscanf(f,"%15s %15s",local,source);fclose(f);if(n!=2||!valid_ip(local)||!valid_ip(source))return false;
    }else return false;
    char port[8];snprintf(port,sizeof port,"%u",peer_port());
    char *args[]={"/bin/casting-wfd-media",source,local,group,port,NULL};media=launch(args);return media>0;
}
static void cleanup(void){
    atomic_store(&s->command,WFD_STOP);
    if(diag.discovery==WD_ACCEPTED)diag.discovery=WD_STOPPED;
    diag_publish();
    /* Give the media worker a chance to close its audio helper and pipeline. */
    for(int i=0;media>0&&i<12;i++){if(waitpid(media,NULL,WNOHANG)!=0){media=0;break;}usleep(50000);}
    terminate(&media);terminate(&dhcp);
    if(group[0]&&ctl>=0){char cmd[80];snprintf(cmd,sizeof cmd,"P2P_GROUP_REMOVE %s",group);ok(ctl,cmd);}
    if(ctl>=0){ok(ctl,"P2P_STOP_FIND");wfd_setting("WFD_SUBELEM_SET 0 000600011c440064");close(ctl);}
    if(global_ctl>=0){close(global_ctl);global_ctl=-1;}
    if(events>=0)close(events);
    terminate(&supp);unlink("/run/wfd/cmd");unlink("/run/wfd/event");unlink("/run/wfd/global-cmd");unlink("/run/wfd/global");unlink("/run/wfd/addr");
}
int main(int argc,char **argv){
    if(argc==3&&!strcmp(argv[1],"--probe"))return valid_iface(argv[2])&&radio_capable(argv[2])?0:1;
    if(argc!=1)return 2;
    signal(SIGTERM,signal_stop);signal(SIGINT,signal_stop);
    s=mmap(NULL,sizeof *s,PROT_READ|PROT_WRITE,MAP_SHARED,3,0);if(s==MAP_FAILED)return 2;
    /* The media child inherits the same mapping fd. */
    fcntl(3,F_SETFD,0);
    if(!start_radio()){if(atomic_load(&s->phase)!=WFD_ERROR)status(WFD_ERROR,"Cannot initialize Miracast radio");cleanup();return 1;}
    long long pending_until=0,link_until=0,next_find=clockms()+90000;
    while(!stop()){
        if(media>0){int st;if(waitpid(media,&st,WNOHANG)==media){media=0;if(atomic_load(&s->phase)!=WFD_ERROR)status(WFD_FINISHED,"Miracast disconnected");break;}}
        unsigned c=atomic_exchange(&s->command,WFD_NONE);if(c==WFD_STOP)break;
        if(c==WFD_ACCEPT&&pending[0]&&!approved[0]){
            strcpy(approved,pending);char cmd[100];snprintf(cmd,sizeof cmd,"P2P_CONNECT %s pbc go_intent=7",approved);
            if(!ok(ctl,cmd)){status(WFD_ERROR,"Wi-Fi Direct negotiation rejected");break;}
            status(WFD_LINK,"Pairing with approved Wi-Fi Direct source");link_until=clockms()+30000;
        }else if(c==WFD_REJECT&&pending[0]&&!approved[0]){
            char cmd[80];snprintf(cmd,sizeof cmd,"P2P_REJECT %s",pending);ok(ctl,cmd);pending[0]=0;s->peer[0]=0;discovery();status(WFD_SEARCH,"Waiting for another wireless display request");
        }
        if(pending[0]&&!approved[0]&&clockms()>pending_until){pending[0]=0;s->peer[0]=0;discovery();status(WFD_SEARCH,"Request expired; waiting for source");}
        if(approved[0]&&!group[0]&&clockms()>link_until){status(WFD_ERROR,"Wi-Fi Direct pairing timed out");break;}
        if(!approved[0]&&!pending[0]&&clockms()>next_find){discovery();next_find=clockms()+90000;}
        struct pollfd p={events,POLLIN,0};if(poll(&p,1,150)<=0)continue;
        char msg[2048];ssize_t len=recv(events,msg,sizeof msg-1,0);if(len<=0)continue;msg[len]=0;char *event=strchr(msg,'>');event=event?event+1:msg;
        if(wd_event(&observed,event)){wd_peers(&diag,&observed);diag_publish();}
        if(!strncmp(event,"P2P-FIND-STOPPED",16)&&diag.discovery!=WD_STOPPED){diag.discovery=WD_STOPPED;diag_publish();}
        char mac[18]={0};
        if(sscanf(event,"P2P-PROV-DISC-PBC-REQ %17s",mac)==1||sscanf(event,"P2P-GO-NEG-REQUEST %17s",mac)==1){
            if(!valid_mac(mac))continue;
            if(approved[0]&&strcmp(mac,approved))continue;
            if(!approved[0]&&!pending[0]){strcpy(pending,mac);snprintf(s->peer,sizeof s->peer,"%s",mac);pending_until=clockms()+30000;status(WFD_APPROVAL,"Incoming request: verify source and press Enter to accept");}
        }else if(!strncmp(event,"P2P-PROV-DISC-SHOW-PIN",21)||!strncmp(event,"P2P-PROV-DISC-ENTER-PIN",22)){
            if(!approved[0])status(WFD_SEARCH,"This preview supports push-button pairing only");
        }else if(!strncmp(event,"P2P-GROUP-STARTED ",18)){
            char name[IFNAMSIZ],role[10];if(sscanf(event+18,"%15s %9s",name,role)!=2||!valid_iface(name))continue;
            if(!approved[0]||group[0]){char cmd[80];snprintf(cmd,sizeof cmd,"P2P_GROUP_REMOVE %s",name);ok(ctl,cmd);continue;}
            strcpy(group,name);status(WFD_LINK,"Wi-Fi Direct group formed; configuring private link");
            wfd_setting("WFD_SUBELEM_SET 0 000600011c440064");
            if(!group_start(role)){status(WFD_ERROR,"Wi-Fi Direct group formed but IP setup failed");break;}
        }else if(!strncmp(event,"P2P-GROUP-REMOVED",17)||!strncmp(event,"P2P-GO-NEG-FAILURE",18)||!strncmp(event,"P2P-GROUP-FORMATION-FAILURE",27)){
            if(approved[0]){status(WFD_ERROR,"Wi-Fi Direct link ended");break;}
        }
    }
    cleanup();
    if(atomic_load(&s->phase)!=WFD_ERROR)status(WFD_FINISHED,"Miracast stopped");
    return atomic_load(&s->phase)==WFD_ERROR?1:0;
}
