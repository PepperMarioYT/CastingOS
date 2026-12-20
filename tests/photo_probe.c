#include "../src/kvmcast.h"
#include <assert.h>
#include <stdio.h>
int main(int argc,char **argv){
    if(argc!=2)return 2;
    Kvc image;kvc_init(&image);bool ok=kvc_local_jpeg(&image,argv[1]);
    if(ok)printf("%u %u %u %u %u\n",image.width,image.height,image.rgb[0],image.rgb[1],image.rgb[2]);
    kvc_stop(&image);return ok?0:1;
}
