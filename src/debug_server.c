/* One-shot local-network SSH debugging. Never listens at boot.
 * A local screen reveals the password only after a client connects. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <crypt.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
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
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define DIR "/run/ssh-debug"
#define KEY DIR "/host_key"
#define CFG DIR "/sshd_config"
#define LOG DIR "/sshd.log"
static volatile sig_atomic_t stop;
static char user[16], code[13], address[16], fingerprint[80], peer_ip[16];
static int listener=-1, client=-1;
static pid_t child=-1, broker=-1;
static bool account=false;
static void sigstop(int sig){(void)sig;stop=1;}
static long long ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000LL+t.tv_nsec/1000000;}
static bool rng(void *p,size_t n){size_t done=0;while(done<n){ssize_t r=getrandom((char*)p+done,n-done,0);if(r<0&&errno==EINTR)continue;if(r<=0)return false;done+=(size_t)r;}return true;}
static bool digits(char *out,size_t n){for(size_t i=0;i<n;){unsigned char r;if(!rng(&r,1))return false;if(r<250)out[i++]=(char)('0'+r%10);}out[n]=0;return true;}
static bool publish(const char *phase,int remaining){
    FILE *f=fopen(DIR "/state.tmp","w");if(!f)return false;
    fprintf(f,"%s\n%s\n%s\n%s\n%s\n%d\n%s\n",phase,user,address,code,fingerprint,remaining,peer_ip);
    if(fclose(f))return false;
    return rename(DIR "/state.tmp",DIR "/state")==0;
}
static bool run(char *const args[]){
    pid_t p=fork();if(p==0){prctl(PR_SET_PDEATHSIG,SIGTERM);int fd=open(LOG,O_WRONLY|O_CREAT|O_APPEND,0600);if(fd>=0){dup2(fd,1);dup2(fd,2);close(fd);}execv(args[0],args);_exit(127);}
    if(p<0)return false;
    for(;;){int st;pid_t q=waitpid(p,&st,WNOHANG);if(q==p)return WIFEXITED(st)&&WEXITSTATUS(st)==0;if(q<0)return false;if(stop){kill(p,SIGKILL);waitpid(p,NULL,0);return false;}usleep(20000);}
}
static bool keys(void){
    if(access(KEY,R_OK)!=0){char *a[]={"/usr/bin/ssh-keygen","-q","-t","ed25519","-N","","-f",KEY,NULL};if(!run(a))return false;}
    FILE *f=popen("/usr/bin/ssh-keygen -lf " KEY ".pub 2>/dev/null","r");
    if(!f)return false;
    int n=fscanf(f,"%*u %79s",fingerprint);int status=pclose(f);
    return n==1&&status==0;
}
static bool write_account(void){
    char salt[24]="$6$";if(!digits(salt+3,16))return false;
    strcat(salt,"$");char *hash=crypt(code,salt);if(!hash||hash[0]=='*')return false;
    FILE *f=fopen("/etc/passwd","a");if(!f)return false;
    int n=fprintf(f,"%s:x:1500:1500:One-time Debug:/:/bin/sh\n",user);int c=fclose(f);if(n<0||c)return false;
    account=true;
    f=fopen("/etc/shadow","a");if(!f)return false;
    n=fprintf(f,"%s:%s:20000:0:99999:7:::\n",user,hash);c=fclose(f);
    return n>0&&c==0;
}
static void remove_account(const char *path){
    char tmp[100];snprintf(tmp,sizeof tmp,"%s.debugtmp",path);
    FILE *in=fopen(path,"r");if(!in)return;
    FILE *out=fopen(tmp,"w");if(!out){fclose(in);return;}
    fchmod(fileno(out),strstr(path,"shadow")?0600:0644);
    char *line=NULL;size_t cap=0;size_t n=strlen(user);
    while(getline(&line,&cap,in)>0)if(strncmp(line,user,n)||line[n]!=':')fputs(line,out);
    free(line);fclose(in);if(!fclose(out))rename(tmp,path);else unlink(tmp);
}
static bool config(void){
    FILE *f=fopen(CFG,"w");if(!f)return false;
    fprintf(f,"HostKey " KEY "\nPidFile " DIR "/unused.pid\n"
        "AllowUsers %s\nPermitRootLogin no\nPasswordAuthentication yes\n"
        "AuthenticationMethods password\nKbdInteractiveAuthentication no\nPubkeyAuthentication no\n"
        "UsePAM no\nPermitEmptyPasswords no\nMaxAuthTries 3\nLoginGraceTime 60\n"
        "DisableForwarding yes\nAllowAgentForwarding no\nAllowTcpForwarding no\n"
        "PermitTunnel no\nX11Forwarding no\nPermitUserRC no\nPermitUserEnvironment no\n"
        "PermitTTY yes\nMaxSessions 1\nUseDNS no\nForceCommand /bin/debug-shell\n"
        "PrintMotd no\nPrintLastLog no\nLogLevel INFO\n",user);
    if(fclose(f))return false;
    char *a[]={"/usr/sbin/sshd","-t","-f",CFG,NULL};return run(a);
}
static bool network(struct in_addr ip,struct in_addr *mask,char name[IFNAMSIZ]){
    struct ifaddrs *list=NULL;bool ok=false;if(getifaddrs(&list))return false;
    for(struct ifaddrs *i=list;i;i=i->ifa_next){
        if(!i->ifa_addr||!i->ifa_netmask||i->ifa_addr->sa_family!=AF_INET||!(i->ifa_flags&IFF_UP)||(i->ifa_flags&IFF_LOOPBACK))continue;
        if(((struct sockaddr_in*)i->ifa_addr)->sin_addr.s_addr==ip.s_addr){
            *mask=((struct sockaddr_in*)i->ifa_netmask)->sin_addr;
            snprintf(name,IFNAMSIZ,"%s",i->ifa_name);ok=mask->s_addr!=0;break;
        }
    }freeifaddrs(list);return ok;
}
static void close_child(void){
    if(client>=0){shutdown(client,SHUT_RDWR);close(client);client=-1;}
    if(child>0){
        for(int i=0;i<20;i++){if(waitpid(child,NULL,WNOHANG)!=0){child=-1;break;}usleep(25000);}
        if(child>0){kill(-child,SIGTERM);kill(child,SIGTERM);for(int i=0;i<20;i++){if(waitpid(child,NULL,WNOHANG)!=0){child=-1;break;}usleep(25000);}}
        if(child>0){kill(-child,SIGKILL);kill(child,SIGKILL);waitpid(child,NULL,0);}
    }
}
static void session_cleanup(void){
    close_child();child=-1;
    if(broker>0){kill(broker,SIGTERM);for(int i=0;i<40;i++){if(waitpid(broker,NULL,WNOHANG)!=0){broker=-1;break;}usleep(25000);}if(broker>0){kill(broker,SIGKILL);waitpid(broker,NULL,0);broker=-1;}}
    if(account){remove_account("/etc/passwd");remove_account("/etc/shadow");account=false;}
    unlink(DIR "/active");unlink(DIR "/approval");unlink(DIR "/deny");unlink(CFG);
    unlink("/run/debug-control/command");memset(code,0,sizeof code);peer_ip[0]=0;
}
int main(int argc,char **argv){
    if(argc!=2||geteuid()!=0)return 2;
    struct in_addr ip,mask;char iface[IFNAMSIZ];
    if(inet_pton(AF_INET,argv[1],&ip)!=1||!network(ip,&mask,iface))return 2;
    snprintf(address,sizeof address,"%s",argv[1]);
    umask(077);mkdir(DIR,0700);mkdir("/run/sshd",0755);chmod("/run/sshd",0755);
    unlink(DIR "/state");unlink(DIR "/active");unlink(LOG);
    signal(SIGTERM,sigstop);signal(SIGINT,sigstop);prctl(PR_SET_PDEATHSIG,SIGTERM);if(getppid()==1)return 2;
    if(!keys()||stop)goto fail;
    struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(22),.sin_addr=ip};
    while(!stop){
        listener=socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0);if(listener<0)goto fail;
        int one=1;setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
        if(setsockopt(listener,SOL_SOCKET,SO_BINDTODEVICE,iface,(socklen_t)strlen(iface)+1)||bind(listener,(struct sockaddr*)&local,sizeof local)||listen(listener,1))goto fail;
        long long end=0,check=0;int old=-1;
        while(!stop){
            long long t=ms();
            if(t>=check){struct in_addr newmask;char name[IFNAMSIZ];if(!network(ip,&newmask,name)||strcmp(name,iface))goto fail;mask=newmask;check=t+1000;}
            if(t>=end||access(DIR "/refresh",F_OK)==0){unlink(DIR "/refresh");if(!digits(user+1,8))goto fail;user[0]='d';end=t+25000;old=-1;}
            int remain=(int)((end-t+999)/1000);
            if(remain!=old){if(!publish("ready",remain))goto fail;old=remain;}
            struct pollfd p={listener,POLLIN,0};if(poll(&p,1,100)<=0)continue;
            struct sockaddr_in peer;socklen_t len=sizeof peer;
            int fd=accept4(listener,(struct sockaddr*)&peer,&len,SOCK_CLOEXEC);if(fd<0)continue;
            if((peer.sin_addr.s_addr&mask.s_addr)!=(ip.s_addr&mask.s_addr)){close(fd);continue;}
            client=fd;inet_ntop(AF_INET,&peer.sin_addr,peer_ip,sizeof peer_ip);break;
        }
        close(listener);listener=-1;
        if(client<0||stop)break;
        if(!digits(code,12)||!write_account()||!config()||!publish("connecting",60))goto fail;
        broker=fork();
        if(broker==0){execl("/bin/debug-command","debug-command","--broker",(char*)NULL);_exit(127);}
        if(broker<0)goto fail;
        for(int i=0;i<30&&access("/run/debug-control/command",F_OK)!=0;i++)usleep(50000);
        if(access("/run/debug-control/command",F_OK)!=0||stop)goto fail;
        child=fork();
        if(child==0){
            setpgid(0,0);prctl(PR_SET_PDEATHSIG,SIGTERM);
            dup2(client,0);dup2(client,1);close(client);
            int fd=open(LOG,O_WRONLY|O_CREAT|O_APPEND,0600);if(fd>=0){dup2(fd,2);close(fd);}
            execl("/usr/sbin/sshd","/usr/sbin/sshd","-i","-e","-f",CFG,(char*)NULL);_exit(127);
        }
        if(child<0)goto fail;
        setpgid(child,child);
        end=ms()+65000;old=-1;bool active=false;
        while(!stop){
            int status;pid_t q=waitpid(child,&status,WNOHANG);
            if(q==child||q<0){child=-1;break;}
            if(!active&&access(DIR "/active",F_OK)==0){active=true;memset(code,0,sizeof code);publish("active",0);unlink(DIR "/active");}
            if(!active){int remain=(int)((end-ms()+999)/1000);if(remain<=0)break;if(remain!=old){publish("connecting",remain);old=remain;}}
            usleep(100000);
        }
        session_cleanup();
        if(active||stop)break;
        /* Failed or expired authentication cannot retain credentials. Resume with
           a fresh account and a short cooldown to reduce repeated attempts. */
        for(int i=0;i<20&&!stop;i++)usleep(100000);
    }
    session_cleanup();publish("done",0);return 0;
fail:
    if(listener>=0)close(listener);
    session_cleanup();publish(stop?"done":"error",0);return 0;
}
