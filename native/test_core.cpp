// SPDX-License-Identifier: MIT
#include "kvcore.hpp"
// Exercise the same template used by both desktop senders, including the PIN.
int main(int argc,char** argv){
    if(kv::self_test())return 1;
    if(argc==2){
        try{
            std::atomic<bool> stop{false};
            unsigned frames=0;
            kv::cast("127.0.0.1","01234567",std::stoi(argv[1]),stop,[&]{
                if(frames++)stop=true;
                return kv::Frame{854,480,{0xff,0xd8,0xff,0xd9}};
            },[](const std::string&){});
        }catch(...){return 2;}
    }
    return 0;
}
