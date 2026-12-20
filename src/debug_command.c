/* Restricted SSH command console. No command line is interpreted by a shell.
 * Privileges stay in a separate validated, fixed-operation broker. */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define UID_DEBUG 1500
#define SOCK "/run/debug-control/command"
#define DIR "/run/ssh-debug"
static volatile sig_atomic_t done;
static void stop(int sig){(void)sig;done=1;}
static long long now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000LL+t.tv_nsec/1000000;}
static bool sendall(int fd,const char *text){size_t n=strlen(text);while(n){ssize_t s=send(fd,text,n,MSG_NOSIGNAL);if(s<=0)return false;n-=(size_t)s;text+=s;}return true;}
static int readline(int fd,char *b,size_t cap,long long deadline){
    size_t n=0;while(n+1<cap&&!done){
        long long left=deadline-now();if(left<=0)return -1;
        struct pollfd p={fd,POLLIN,0};int r=poll(&p,1,left>200?200:(int)left);
        if(r<0&&errno==EINTR)continue;
        if(r<0)return -1;
        if(geteuid()==0&&access(DIR "/deny",F_OK)==0)return -1;
        if(!r)continue;
        char c;if(read(fd,&c,1)!=1)return -1;if(c=='\n'){b[n]=0;return (int)n;}if(c!='\r')b[n++]=c;
    }return -1;
}
static bool token(const char *p){return *p&&strlen(p)<=120&&strspn(p,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-./:")==strlen(p);}
static bool iface(const char *p){return *p&&*p!='-'&&strlen(p)<16&&strcmp(p,".")&&strcmp(p,"..")&&strspn(p,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==strlen(p);}
static bool logpath(const char *p){
    static const char *paths[]={"/run/wfd/radio.log","/run/wfd/supplicant.log","/run/wfd/status","/run/wfd/experimental.log","/run/wfd/experimental.status","/run/casting-audio.status","/run/wifi/drivers.log","/run/time-sync.log","/proc/meminfo","/proc/cpuinfo","/proc/uptime","/proc/modules","/proc/asound/pcm","/run/ssh-debug/sshd.log",NULL};
    for(int i=0;paths[i];i++)if(!strcmp(p,paths[i]))return true;
    if(strncmp(p,"/run/wifi/",10))return false;
    char name[16];const char *end=strchr(p+10,'/');if(!end||end-p-10>=16)return false;
    size_t n=(size_t)(end-p-10);memcpy(name,p+10,n);name[n]=0;
    if(!iface(name))return false;
    return !strcmp(end,"/supplicant.log")||!strcmp(end,"/dhcp.log")||!strcmp(end,"/events.log")||!strcmp(end,"/start.log");
}
static bool listpath(const char *p){return !strcmp(p,"/run/wfd")||!strcmp(p,"/run/wifi")||!strcmp(p,"/sys/class/net")||!strcmp(p,"/dev/snd")||!strcmp(p,"/run/media")||!strcmp(p,"/proc/asound");}
typedef struct {const char *exe;bool protect;const char *action;} Policy;
static Policy policy(char **a,int n){
    const Policy no={0};if(!n)return no;
    for(int i=0;i<n;i++)if(!token(a[i]))return no;
    if(!strcmp(a[0],"miracast")&&n==2){
        if(!strcmp(a[1],"status"))return (Policy){NULL,false,"status"};
        if(!strcmp(a[1],"start")||!strcmp(a[1],"stop")||!strcmp(a[1],"accept")||!strcmp(a[1],"reject"))return (Policy){NULL,true,a[1]};
    }
    if(!strcmp(a[0],"diagnostics")&&n==1)return (Policy){"/bin/diagnostic-export",false,NULL};
    if(!strcmp(a[0],"cat")&&n==2&&logpath(a[1]))return (Policy){"/bin/cat",false,NULL};
    if(!strcmp(a[0],"tail")&&n==4&&!strcmp(a[1],"-n")&&strspn(a[2],"0123456789")==strlen(a[2])&&strlen(a[2])<=3&&atoi(a[2])>0&&atoi(a[2])<=200&&logpath(a[3]))return (Policy){"/bin/tail",false,NULL};
    if(!strcmp(a[0],"ls")&&((n==2&&listpath(a[1]))||(n==3&&!strcmp(a[1],"-l")&&listpath(a[2]))))return (Policy){"/bin/ls",false,NULL};
    if(!strcmp(a[0],"iw")&&n==2&&(!strcmp(a[1],"dev")||!strcmp(a[1],"list")))return (Policy){"/usr/sbin/iw",false,NULL};
    if(!strcmp(a[0],"iw")&&n==4&&!strcmp(a[1],"dev")&&iface(a[2])&&(!strcmp(a[3],"link")||!strcmp(a[3],"info")))return (Policy){"/usr/sbin/iw",false,NULL};
    if(!strcmp(a[0],"wifi")){
        if(n==2&&(!strcmp(a[1],"list")||!strcmp(a[1],"usb")))return (Policy){"/bin/wifi",false,NULL};
        if(n==3&&iface(a[2])&&(!strcmp(a[1],"status")||!strcmp(a[1],"logs")))return (Policy){"/bin/wifi",false,NULL};
        if(n==2&&!strcmp(a[1],"rescan"))return (Policy){"/bin/wifi",true,NULL};
        if(n==3&&iface(a[2])&&!strcmp(a[1],"disconnect"))return (Policy){"/bin/wifi",true,NULL};
    }
    if(!strcmp(a[0],"ip")){
        if(n==2&&(!strcmp(a[1],"addr")||!strcmp(a[1],"link")||!strcmp(a[1],"route")))return (Policy){"/bin/ip",false,NULL};
        if(n==3&&(!strcmp(a[1],"addr")||!strcmp(a[1],"link"))&&!strcmp(a[2],"show"))return (Policy){"/bin/ip",false,NULL};
        if(n==5&&!strcmp(a[1],"link")&&!strcmp(a[2],"set")&&iface(a[3])&&(!strcmp(a[4],"up")||!strcmp(a[4],"down")))return (Policy){"/bin/ip",true,NULL};
    }
    if(n==1){
        if(!strcmp(a[0],"dmesg"))return (Policy){"/bin/dmesg",false,NULL};
        if(!strcmp(a[0],"free"))return (Policy){"/bin/free",false,NULL};
        if(!strcmp(a[0],"ps"))return (Policy){"/bin/ps",false,NULL};
        if(!strcmp(a[0],"lsmod"))return (Policy){"/bin/lsmod",false,NULL};
        
        if(!strcmp(a[0],"reboot"))return (Policy){"/bin/reboot",true,NULL};
        if(!strcmp(a[0],"poweroff"))return (Policy){"/bin/poweroff",true,NULL};
    }
    if(!strcmp(a[0],"uname")&&(n==1||(n==2&&!strcmp(a[1],"-a"))))return (Policy){"/bin/uname",false,NULL};
    return no;
}
static bool random_code(char c[5]){for(int i=0;i<4;){unsigned char r;if(getrandom(&r,1,0)!=1)return false;if(r<250)c[i++]=(char)('0'+r%10);}c[4]=0;return true;}
static bool confirm(int fd,const char *command){
    char code[5],input[32];if(!random_code(code))return false;
    unlink(DIR "/deny");FILE *f=fopen(DIR "/approval.tmp","w");if(!f)return false;
    fprintf(f,"%s\n%s\n",code,command);if(fclose(f)||rename(DIR "/approval.tmp",DIR "/approval"))return false;
    long long end=now()+30000;bool allowed=false;
    for(int i=0;i<3;i++){
        if(!sendall(fd,i?"RETRY\n":"APPROVAL\n")||readline(fd,input,sizeof input,end)<0)break;
        if(!strcmp(input,code)){allowed=access(DIR "/deny",F_OK)!=0;break;}
    }
    unlink(DIR "/approval");unlink(DIR "/deny");return allowed;
}
static void execute(int fd,Policy p,char **args){
    if(p.action){
        if(!strcmp(p.action,"status")){args[0]="/bin/cat";args[1]="/run/wfd/status";args[2]=NULL;p.exe="/bin/cat";}
        else{FILE *f=fopen("/run/wfd-debug-request.tmp","w");if(f){fprintf(f,"%s\n",p.action);fclose(f);rename("/run/wfd-debug-request.tmp","/run/wfd-debug-request");sendall(fd,"Requested; check miracast status shortly.\n");}else sendall(fd,"Could not request operation.\n");return;}
    }

    pid_t q=fork();if(q==0){
        prctl(PR_SET_PDEATHSIG,SIGKILL);if(getppid()==1)_exit(1);
        int null=open("/dev/null",O_RDONLY);if(null>=0){dup2(null,0);close(null);}
        dup2(fd,1);dup2(fd,2);close(fd);execv(p.exe,args);_exit(127);
    }
    if(q<0)return;
    long long end=now()+20000;
    while(!done&&now()<end){if(waitpid(q,NULL,WNOHANG)!=0)return;usleep(50000);}
    kill(q,SIGKILL);waitpid(q,NULL,0);
}
static void serve(int fd){
    struct ucred cred;socklen_t len=sizeof cred;
    if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&cred,&len)||cred.uid!=UID_DEBUG)return;
    char line[256],copy[256];if(readline(fd,line,sizeof line,now()+3000)<0)return;
    if(!strcmp(line,"hello")){int f=open(DIR "/active",O_WRONLY|O_CREAT|O_CLOEXEC,0600);if(f>=0)close(f);sendall(fd,"OUTPUT\n");return;}
    strcpy(copy,line);char *a[10]={0},*save=NULL;int n=0;
    for(char *p=strtok_r(copy," ",&save);p;p=strtok_r(NULL," ",&save)){if(n==9){sendall(fd,"OUTPUT\nToo many arguments.\n");return;}a[n++]=p;}
    Policy p=policy(a,n);
    if(!p.exe&&!p.action){sendall(fd,"OUTPUT\nCommand not supported by the restricted console. Type help.\n");return;}
    if(p.protect&&!confirm(fd,line)){sendall(fd,"OUTPUT\nCommand cancelled.\n");return;}
    if(sendall(fd,"OUTPUT\n"))execute(fd,p,a);
}
static int broker(void){
    if(geteuid()!=0)return 2;
    umask(077);mkdir("/run/debug-control",0750);chown("/run/debug-control",0,UID_DEBUG);chmod("/run/debug-control",0750);
    unlink(SOCK);unlink(DIR "/deny");unlink(DIR "/approval");
    int s=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(s<0)return 2;
    struct sockaddr_un a={.sun_family=AF_UNIX};strcpy(a.sun_path,SOCK);
    if(bind(s,(struct sockaddr*)&a,sizeof a)||chown(SOCK,0,UID_DEBUG)||chmod(SOCK,0660)||listen(s,1)){close(s);return 2;}
    signal(SIGTERM,stop);signal(SIGINT,stop);prctl(PR_SET_PDEATHSIG,SIGTERM);if(getppid()==1)done=1;
    while(!done){struct pollfd p={s,POLLIN,0};if(poll(&p,1,100)<=0)continue;int fd=accept4(s,NULL,NULL,SOCK_CLOEXEC);if(fd>=0){serve(fd);close(fd);}}
    close(s);unlink(SOCK);unlink(DIR "/approval");unlink(DIR "/deny");return 0;
}
static int remote(const char *line){
    int s=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(s<0)return 1;
    struct sockaddr_un a={.sun_family=AF_UNIX};strcpy(a.sun_path,SOCK);
    if(connect(s,(struct sockaddr*)&a,sizeof a)||!sendall(s,line)||!sendall(s,"\n")){close(s);puts("Debug service unavailable");return 1;}
    char answer[128];
    while(readline(s,answer,sizeof answer,now()+35000)>=0){
        if(!strcmp(answer,"APPROVAL")||!strcmp(answer,"RETRY")){
            printf("%sEnter the 4-digit code displayed on Casting OS: ",!strcmp(answer,"RETRY")?"Incorrect code. ":"");fflush(stdout);
            char code[32];if(!fgets(code,sizeof code,stdin)){close(s);return 1;}
            if(!strchr(code,'\n')){int c;while((c=getchar())!='\n'&&c!=EOF){}}
            code[strcspn(code,"\r\n")]=0;
            if(!sendall(s,code)||!sendall(s,"\n"))break;
        }else if(!strcmp(answer,"OUTPUT")){char b[4096];ssize_t n;while((n=read(s,b,sizeof b))>0)fwrite(b,1,(size_t)n,stdout);break;}
        else break;
    }close(s);return 0;
}
static int console(void){
    if(geteuid()!=UID_DEBUG||prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0))return 2;
    if(remote("hello"))return 2;
    puts("Casting OS Debug Mode - restricted diagnostic console. Type help or exit.");
    char b[256];while(1){printf("casting-debug> ");fflush(stdout);if(!fgets(b,sizeof b,stdin))break;
        if(!strchr(b,'\n')){int c;while((c=getchar())!='\n'&&c!=EOF){}puts("Command too long.");continue;}
        b[strcspn(b,"\r\n")]=0;if(!strcmp(b,"exit"))break;if(!*b)continue;
        if(!strcmp(b,"id")){printf("uid=%u gid=%u (restricted remote console)\n",(unsigned)getuid(),(unsigned)getgid());continue;}
        if(!strcmp(b,"help")){puts("Diagnostics: iw dev/list, wifi list/usb/status/logs, ip addr/link/route, dmesg, cat LOG, tail -n N LOG, ls -l /run/wfd, uname -a, free, ps, lsmod, id, diagnostics, miracast status.\nApproval required: miracast start/stop/accept/reject, wifi rescan/disconnect IFACE, ip link set IFACE up/down, reboot, poweroff.\nNo unrestricted shell or disk writes.");continue;}
        remote(b);
    }return 0;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--broker"))return broker();
    if(argc==2&&!strcmp(argv[1],"--client"))return console();
    return 2;
}
