#define _GNU_SOURCE
#include "wifi_ui.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <ifaddrs.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <net/if.h>

static void clear_input(WifiUI *w){explicit_bzero(w->input,sizeof w->input);w->input_len=0;}
static void status(WifiUI *w,const char *text){snprintf(w->message,sizeof w->message,"%s",text);}
const char *wifi_security(enum WifiSecurity s){
    switch(s){case WSEC_OPEN:return "Open";case WSEC_PSK:return "WPA/WPA2";case WSEC_SAE:return "WPA3";case WSEC_TRANSITION:return "WPA2/WPA3";default:return "Unsupported";}
}
static const char *security_arg(enum WifiSecurity s){
    switch(s){case WSEC_OPEN:return "open";case WSEC_PSK:return "psk";case WSEC_SAE:return "sae";case WSEC_TRANSITION:return "transition";default:return "unsupported";}
}
static enum WifiSecurity parse_flags(const char *f){
    bool psk=strstr(f,"PSK")!=NULL,sae=strstr(f,"SAE")!=NULL;
    if(psk&&sae)return WSEC_TRANSITION;
    if(sae)return WSEC_SAE;
    if(psk)return WSEC_PSK;
    if(strstr(f,"WPA")||strstr(f,"RSN")||strstr(f,"WEP")||strstr(f,"OWE")||strstr(f,"EAP")||strstr(f,"OSEN"))return WSEC_UNSUPPORTED;
    return WSEC_OPEN;
}
/* wpa_cli scan_results printf-escapes control characters and backslashes. */
static int xdigit(unsigned char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
static bool decode_ssid(char out[33],const char *p){
    size_t n=0;
    while(*p){
        unsigned char c=(unsigned char)*p++;
        if(c=='\\'&&*p){
            c=(unsigned char)*p++;
            if(c=='x'){int a=xdigit((unsigned char)p[0]),b=p[0]?xdigit((unsigned char)p[1]):-1;if(a<0||b<0)return false;c=(unsigned char)(a*16+b);p+=2;}
            else if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';
            else if(c=='e')c=27;
        }
        if(c==0||c=='\n'||c=='\r'||n>=32)return false;
        out[n++]=(char)c;
    }
    out[n]=0;return n>0;
}
static bool parse_row(char *line,WifiNetwork *v){
    char *f[5]={line};
    for(int i=1;i<5;i++){char *p=strchr(f[i-1],'\t');if(!p)return false;*p=0;f[i]=p+1;}
    if(strlen(f[0])!=17||f[0][2]!=':')return false;
    char *end=NULL;long signal=strtol(f[2],&end,10);if(!end||*end||signal<-150||signal>0)return false;
    f[4][strcspn(f[4],"\r\n")]=0;
    memset(v,0,sizeof *v);v->signal=(int)signal;v->security=parse_flags(f[3]);return decode_ssid(v->ssid,f[4]);
}
static int by_signal(const void *a,const void *b){
    const WifiNetwork *aa=a,*bb=b;return bb->signal-aa->signal;
}
static void insert_network(WifiUI *w,const WifiNetwork *v){
    for(int i=0;i<w->network_count;i++)if(w->nets[i].security==v->security&&!strcmp(w->nets[i].ssid,v->ssid)){
        if(v->signal>w->nets[i].signal)w->nets[i]=*v;
        return;
    }
    if(w->network_count<WIFI_NETWORK_MAX)w->nets[w->network_count++]=*v;
    else {int lowest=0;for(int i=1;i<w->network_count;i++)if(w->nets[i].signal<w->nets[lowest].signal)lowest=i;if(v->signal>w->nets[lowest].signal)w->nets[lowest]=*v;}
}
static void read_networks(WifiUI *w){
    w->network_count=0;FILE *f=fopen(w->result,"r");if(!f)return;
    char line[1024];WifiNetwork v;
    while(fgets(line,sizeof line,f))if(parse_row(line,&v))insert_network(w,&v);
    fclose(f);qsort(w->nets,(size_t)w->network_count,sizeof w->nets[0],by_signal);
    w->selected=0;w->scroll=0;
}
static bool adapters(WifiUI *w){
    char list[WIFI_ADAPTER_MAX][32]={{0}};int count=0;glob_t g={0};
    if(glob("/sys/class/net/*",0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc&&count<WIFI_ADAPTER_MAX;i++){
        char p[256];const char *name=strrchr(g.gl_pathv[i],'/');if(!name||strlen(++name)>=sizeof list[0])continue;
        snprintf(p,sizeof p,"%s/phy80211",g.gl_pathv[i]);bool yes=access(p,F_OK)==0;
        snprintf(p,sizeof p,"%s/wireless",g.gl_pathv[i]);yes=yes||access(p,F_OK)==0;
        if(yes)snprintf(list[count++],sizeof list[0],"%s",name);
    }
    globfree(&g);
    bool changed=count!=w->adapter_count||memcmp(list,w->adapters,sizeof list);
    if(changed){w->adapter_count=count;memcpy(w->adapters,list,sizeof list);if(w->view==WV_ADAPTER&&w->selected>=count)w->selected=count?count-1:0;}
    return changed;
}
static bool iface_present(WifiUI *w){
    for(int i=0;i<w->adapter_count;i++)if(!strcmp(w->iface,w->adapters[i]))return true;
    return false;
}
static bool refresh_address(WifiUI *w){
    char addr[16]={0};struct ifaddrs *list=NULL;
    if(getifaddrs(&list)==0){for(struct ifaddrs *i=list;i;i=i->ifa_next){
        if(!i->ifa_addr||i->ifa_addr->sa_family!=AF_INET||strcmp(i->ifa_name,w->iface)||!(i->ifa_flags&IFF_UP))continue;
        struct sockaddr_in *a=(struct sockaddr_in*)i->ifa_addr;inet_ntop(AF_INET,&a->sin_addr,addr,sizeof addr);break;
    }freeifaddrs(list);}
    if(strcmp(addr,w->address)){strcpy(w->address,addr);return true;}return false;
}
static bool last_line(WifiUI *w,char *out,size_t n){
    FILE *f=fopen(w->result,"r");if(!f)return false;
    char line[512];out[0]=0;
    while(fgets(line,sizeof line,f)){line[strcspn(line,"\r\n")]=0;if(line[0])snprintf(out,n,"%.*s",(int)n-1,line);}
    fclose(f);return out[0]!=0;
}
static bool launch(WifiUI *w,enum WifiJob job){
    if(w->pid>0)return false;
    if(mkdir("/run/casting-wifi-ui",0700)<0&&errno!=EEXIST){status(w,"Cannot create Wi-Fi workspace");w->view=WV_MESSAGE;return false;}
    snprintf(w->result,sizeof w->result,"/run/casting-wifi-ui/job-result");
    int out=open(w->result,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0600);
    if(out<0){status(w,"Cannot open Wi-Fi result file");w->view=WV_MESSAGE;return false;}
    int fds[2];
    if(pipe2(fds,O_CLOEXEC)<0){close(out);status(w,"Cannot start Wi-Fi operation");w->view=WV_MESSAGE;return false;}
    pid_t pid=fork();
    if(pid==0){
        sigset_t mask;sigemptyset(&mask);sigprocmask(SIG_SETMASK,&mask,NULL);
        close(fds[1]);dup2(fds[0],0);close(fds[0]);dup2(out,1);dup2(out,2);close(out);
        if(job==WJ_SCAN)execl("/bin/wifi","wifi","networks",w->iface,(char*)NULL);
        else if(job==WJ_RESCAN)execl("/bin/wifi","wifi","rescan",(char*)NULL);
        else if(job==WJ_CONNECT)execl("/bin/wifi","wifi","connect-stdin",w->iface,w->ssid,security_arg(w->security),(char*)NULL);
        else if(job==WJ_DISCONNECT)execl("/bin/wifi","wifi","disconnect",w->iface,(char*)NULL);
        _exit(127);
    }
    close(out);close(fds[0]);
    if(pid<0){close(fds[1]);status(w,"Cannot start Wi-Fi operation");w->view=WV_MESSAGE;return false;}
    if(job==WJ_CONNECT){
        struct sigaction ignore={.sa_handler=SIG_IGN},old;sigaction(SIGPIPE,&ignore,&old);
        if(w->input_len)(void)write(fds[1],w->input,w->input_len);
        (void)write(fds[1],"\n",1);sigaction(SIGPIPE,&old,NULL);
    }
    close(fds[1]);clear_input(w);
    w->pid=pid;w->job=job;
    if(job==WJ_SCAN||job==WJ_RESCAN){w->view=WV_SCANNING;status(w,job==WJ_RESCAN?"Detecting Wi-Fi adapters...":"Scanning nearby networks...");}
    else if(job==WJ_CONNECT){w->view=WV_CONNECTING;w->configured=false;status(w,"Starting connection...");}
    else{w->view=WV_DISCONNECTING;status(w,"Disconnecting Wi-Fi...");}
    return true;
}
static void choose_adapter(WifiUI *w){
    if(w->adapter_count==0){w->view=WV_ADAPTER;w->selected=0;return;}
    if(w->selected<0||w->selected>=w->adapter_count)w->selected=0;
    strcpy(w->iface,w->adapters[w->selected]);w->network_count=0;w->configured=false;
    launch(w,WJ_SCAN);
}
void wifi_ui_open(WifiUI *w){
    if(w->pid>0)return;
    adapters(w);
    if(w->configured&&iface_present(w)){w->view=WV_CONNECTED;refresh_address(w);return;}
    w->view=WV_ADAPTER;w->selected=0;clear_input(w);
    if(w->adapter_count==1)choose_adapter(w);
}
void wifi_ui_leave(WifiUI *w){clear_input(w);if(w->view==WV_PASSWORD||w->view==WV_HIDDEN||w->view==WV_SECURITY)w->view=WV_NETWORKS;}
static void choose_network(WifiUI *w){
    if(w->selected<0||w->selected>=w->network_count)return;
    WifiNetwork *v=&w->nets[w->selected];strcpy(w->ssid,v->ssid);w->security=v->security;w->hidden=false;clear_input(w);
    if(v->security==WSEC_UNSUPPORTED){w->view=WV_MESSAGE;status(w,"This Wi-Fi security type is not supported.");}
    else if(v->security==WSEC_OPEN)launch(w,WJ_CONNECT);
    else w->view=WV_PASSWORD;
}
static char keychar(unsigned key,bool shift,bool caps){
    static const struct {unsigned key;char normal,upper;} keys[]={
        {KEY_A,'a','A'},{KEY_B,'b','B'},{KEY_C,'c','C'},{KEY_D,'d','D'},{KEY_E,'e','E'},{KEY_F,'f','F'},{KEY_G,'g','G'},{KEY_H,'h','H'},{KEY_I,'i','I'},{KEY_J,'j','J'},{KEY_K,'k','K'},{KEY_L,'l','L'},{KEY_M,'m','M'},{KEY_N,'n','N'},{KEY_O,'o','O'},{KEY_P,'p','P'},{KEY_Q,'q','Q'},{KEY_R,'r','R'},{KEY_S,'s','S'},{KEY_T,'t','T'},{KEY_U,'u','U'},{KEY_V,'v','V'},{KEY_W,'w','W'},{KEY_X,'x','X'},{KEY_Y,'y','Y'},{KEY_Z,'z','Z'},
        {KEY_1,'1','!'},{KEY_2,'2','@'},{KEY_3,'3','#'},{KEY_4,'4','$'},{KEY_5,'5','%'},{KEY_6,'6','^'},{KEY_7,'7','&'},{KEY_8,'8','*'},{KEY_9,'9','('},{KEY_0,'0',')'},
        {KEY_MINUS,'-','_'},{KEY_EQUAL,'=','+'},{KEY_LEFTBRACE,'[','{'},{KEY_RIGHTBRACE,']','}'},{KEY_BACKSLASH,'\\','|'},{KEY_SEMICOLON,';',':'},{KEY_APOSTROPHE,'\'','"'},{KEY_GRAVE,'`','~'},{KEY_COMMA,',','<'},{KEY_DOT,'.','>'},{KEY_SLASH,'/','?'},{KEY_SPACE,' ',' '},
        {KEY_KP0,'0','0'},{KEY_KP1,'1','1'},{KEY_KP2,'2','2'},{KEY_KP3,'3','3'},{KEY_KP4,'4','4'},{KEY_KP5,'5','5'},{KEY_KP6,'6','6'},{KEY_KP7,'7','7'},{KEY_KP8,'8','8'},{KEY_KP9,'9','9'},{KEY_KPDOT,'.','.'},{KEY_KPPLUS,'+','+'},{KEY_KPMINUS,'-','-'},{KEY_KPSLASH,'/','/'},{KEY_KPASTERISK,'*','*'}
    };
    for(size_t i=0;i<sizeof keys/sizeof keys[0];i++)if(keys[i].key==key){bool letter=keys[i].normal>='a'&&keys[i].normal<='z';return (shift^(letter&&caps))?keys[i].upper:keys[i].normal;}
    return 0;
}
int wifi_ui_key(WifiUI *w,unsigned key,bool shifted,bool caps){
    bool enter=key==KEY_ENTER||key==KEY_KPENTER;
    if(key==KEY_ESC){
        if(w->view==WV_PASSWORD||w->view==WV_HIDDEN||w->view==WV_SECURITY){clear_input(w);w->view=WV_NETWORKS;return 1;}
        return -1;
    }
    if(w->pid>0)return 0;
    if(key==KEY_F3){w->view=WV_ADAPTER;w->selected=0;return 1;}
    if(w->view==WV_PASSWORD||w->view==WV_HIDDEN){
        if(enter){
            if(w->view==WV_HIDDEN){
                if(!w->input_len)return 0;
                memcpy(w->ssid,w->input,w->input_len+1);clear_input(w);w->hidden=true;w->security_index=0;w->view=WV_SECURITY;return 1;
            }
            if(w->input_len<8){status(w,"Enter at least eight characters.");return 1;}
            launch(w,WJ_CONNECT);return 1;
        }
        if(key==KEY_BACKSPACE){if(w->input_len)w->input[--w->input_len]=0;return 1;}
        char c=keychar(key,shifted,caps);size_t limit=w->view==WV_HIDDEN?32:64;
        if(c&&w->input_len<limit){w->input[w->input_len++]=c;w->input[w->input_len]=0;return 1;}
        return 0;
    }
    if(w->view==WV_SECURITY){
        if(key==KEY_UP||key==KEY_DOWN){w->security_index=(w->security_index+(key==KEY_UP?3:1))%4;return 1;}
        if(enter){w->security=(enum WifiSecurity[]){WSEC_PSK,WSEC_SAE,WSEC_TRANSITION,WSEC_OPEN}[w->security_index];if(w->security==WSEC_OPEN)launch(w,WJ_CONNECT);else{w->view=WV_PASSWORD;status(w,"");}return 1;}
        return 0;
    }
    if(key==KEY_F5){
        if(w->view==WV_ADAPTER||!iface_present(w))launch(w,WJ_RESCAN);
        else launch(w,WJ_SCAN);
        return 1;
    }
    if(w->view==WV_ADAPTER){
        if(key==KEY_UP||key==KEY_DOWN){if(w->adapter_count)w->selected=(w->selected+w->adapter_count+(key==KEY_UP?-1:1))%w->adapter_count;return 1;}
        if(enter){if(w->adapter_count)choose_adapter(w);else launch(w,WJ_RESCAN);return 1;}
    }else if(w->view==WV_NETWORKS){
        if(key==KEY_F2){clear_input(w);w->view=WV_HIDDEN;return 1;}
        if(key==KEY_UP||key==KEY_DOWN){
            if(w->network_count){w->selected=(w->selected+w->network_count+(key==KEY_UP?-1:1))%w->network_count;if(w->selected<w->scroll)w->scroll=w->selected;if(w->selected>=w->scroll+WIFI_ROWS)w->scroll=w->selected-WIFI_ROWS+1;}return 1;
        }
        if(enter){choose_network(w);return 1;}
    }else if(w->view==WV_CONNECTED){
        if(key==KEY_DELETE||key==KEY_BACKSPACE){launch(w,WJ_DISCONNECT);return 1;}
        if(enter){launch(w,WJ_SCAN);return 1;}
    }else if(w->view==WV_MESSAGE&&enter){if(iface_present(w))launch(w,WJ_SCAN);else launch(w,WJ_RESCAN);return 1;}
    return 0;
}
bool wifi_ui_tick(WifiUI *w,bool on_page){
    bool changed=false;
    if(on_page){
        bool detected=adapters(w);changed|=detected;
        if(detected&&w->view==WV_ADAPTER&&w->adapter_count==1&&w->pid<=0)choose_adapter(w);
        if(w->view==WV_CONNECTED){changed|=refresh_address(w);if(!iface_present(w)){w->configured=false;w->view=WV_ADAPTER;w->selected=0;changed=true;}}
    }
    if(w->pid>0){
        int code=0;pid_t done=waitpid(w->pid,&code,WNOHANG);
        char line[160];
        if(w->job==WJ_CONNECT&&last_line(w,line,sizeof line)&&strcmp(w->message,line)){status(w,line);changed=true;}
        if(done==w->pid||done<0){
            int rc=done>0&&WIFEXITED(code)?WEXITSTATUS(code):1;enum WifiJob job=w->job;w->pid=0;w->job=WJ_NONE;
            if(job==WJ_RESCAN){adapters(w);w->view=WV_ADAPTER;w->selected=0;if(w->adapter_count==1)choose_adapter(w);}
            else if(job==WJ_SCAN&&rc==0){read_networks(w);w->view=WV_NETWORKS;status(w,"");}
            else if(job==WJ_CONNECT&&(rc==0||rc==2)){w->configured=true;w->view=WV_CONNECTED;refresh_address(w);if(rc==2)status(w,"Associated; waiting for DHCP.");else status(w,"");}
            else if(job==WJ_DISCONNECT&&rc==0){w->configured=false;w->address[0]=0;launch(w,WJ_SCAN);}
            else {w->view=WV_MESSAGE;if(last_line(w,line,sizeof line))status(w,line);else status(w,"Wi-Fi operation failed. Try again or check wifi logs.");}
            changed=true;
        }
    }
    return changed;
}
int wifi_ui_test(void){
    WifiUI w={0};WifiNetwork v;
    char a[]="01:02:03:04:05:06\t2412\t-42\t[WPA2-PSK-CCMP][ESS]\tTest\\x20LAN";
    char b[]="01:02:03:04:05:07\t2412\t-65\t[WPA2-PSK-CCMP][ESS]\tTest LAN";
    char c[]="01:02:03:04:05:08\t5180\t-50\t[WPA2-SAE-CCMP][ESS]\tSAE";
    char d[]="01:02:03:04:05:09\t2412\t-20\t[ESS]\tOpen";
    if(!parse_row(a,&v)||strcmp(v.ssid,"Test LAN")||v.security!=WSEC_PSK)return 1;
    insert_network(&w,&v);if(!parse_row(b,&v))return 2;insert_network(&w,&v);
    if(w.network_count!=1||w.nets[0].signal!=-42)return 3;
    if(!parse_row(c,&v)||v.security!=WSEC_SAE)return 4;
    if(!parse_row(d,&v)||v.security!=WSEC_OPEN)return 5;
    if(keychar(KEY_A,false,false)!='a'||keychar(KEY_A,true,false)!='A'||keychar(KEY_1,true,false)!='!')return 6;
    w.view=WV_PASSWORD;wifi_ui_key(&w,KEY_A,false,false);wifi_ui_key(&w,KEY_BACKSPACE,false,false);
    if(w.input_len!=0||w.input[0]!=0)return 7;
    puts("7 Wi-Fi model, scan parser, and input checks passed.");return 0;
}
