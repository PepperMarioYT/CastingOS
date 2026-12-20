// SPDX-License-Identifier: MIT
#include "kvcore.hpp"
int main(int argc,char** argv){
    if(kv::self_test())return 1;
    if(argc==2){try{kv::Client c("127.0.0.1","01234567",std::stoi(argv[1]));c.send_frame({854,480,{0xff,0xd8,0xff,0xd9}});}catch(...){return 2;}}
    return 0;
}
