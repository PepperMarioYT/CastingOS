/* The decoder receives only a regular file descriptor, never a filesystem path. */
static bool photo_read(int fd,void *out,size_t size,long long deadline){
    uint8_t *p=out;
    while(size){long long left=deadline-kvc_now();if(left<=0)return false;
        struct pollfd f={.fd=fd,.events=POLLIN};int r=poll(&f,1,(int)left);if(r<0&&errno==EINTR)continue;if(r<=0)return false;
        ssize_t n=read(fd,p,size);if(n<0&&errno==EINTR)continue;if(n<=0)return false;p+=n;size-=(size_t)n;}
    return true;
}
static bool local_photo(Kvc *k,const char *path){
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);struct stat st;
    if(fd<0)return false;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size>16*1024*1024){close(fd);return false;}
    int p[2];if(pipe2(p,O_CLOEXEC)){close(fd);return false;}
    pid_t child=fork();
    if(!child){if(dup2(fd,0)<0||dup2(p[1],1)<0)_exit(126);close(p[0]);close(p[1]);close(fd);close_range(3,~0U,0);
        const char *helper=getenv("CASTING_PHOTO_HELPER");if(!helper)helper="/bin/casting-photo";execl(helper,helper,"view",(char*)NULL);_exit(127);}
    close(fd);close(p[1]);if(child<0){close(p[0]);return false;}
    uint32_t dim[2];long long deadline=kvc_now()+12000;uint8_t *rgb=NULL;size_t bytes=0;
    bool ok=photo_read(p[0],dim,sizeof dim,deadline)&&dim[0]&&dim[0]<=1280&&dim[1]&&dim[1]<=1024;
    if(ok){bytes=(size_t)dim[0]*dim[1]*3;rgb=malloc(bytes);ok=rgb&&photo_read(p[0],rgb,bytes,deadline);}
    close(p[0]);int status=0;pid_t r;
    while((r=waitpid(child,&status,WNOHANG))==0&&kvc_now()<deadline&&ok)usleep(10000);
    if(r==0){kill(child,SIGKILL);waitpid(child,NULL,0);ok=false;}
    if(!ok||r!=child||!WIFEXITED(status)||WEXITSTATUS(status)){free(rgb);return false;}
    kvc_disconnect(k);k->rgb=rgb;k->rgb_capacity=bytes;k->width=dim[0];k->height=dim[1];return true;
}
