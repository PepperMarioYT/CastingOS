// SPDX-License-Identifier: MIT
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using socklen_type=int;
using sock_type=SOCKET;
static constexpr sock_type bad_socket=INVALID_SOCKET;
inline void close_socket(sock_type s){closesocket(s);}
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
using socklen_type=socklen_t;
using sock_type=int;
static constexpr sock_type bad_socket=-1;
inline void close_socket(sock_type s){close(s);}
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <random>
#include <thread>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <utility>

namespace kv {
constexpr unsigned port=47567, discovery_port=47568;
struct Socket {
    sock_type fd=bad_socket;
    explicit Socket(int type):fd(socket(AF_INET,type,0)){if(fd==bad_socket)throw std::runtime_error("Could not create socket");}
    ~Socket(){if(fd!=bad_socket)close_socket(fd);}
    Socket(const Socket&)=delete;
    Socket& operator=(const Socket&)=delete;
};
inline void nonblock(sock_type fd,bool on){
#ifdef _WIN32
    u_long mode=on?1:0;if(ioctlsocket(fd,FIONBIO,&mode))throw std::runtime_error("Socket setup failed");
#else
    int flags=fcntl(fd,F_GETFL,0);if(flags<0||fcntl(fd,F_SETFL,on?flags|O_NONBLOCK:flags&~O_NONBLOCK)<0)throw std::runtime_error("Socket setup failed");
#endif
}
inline void timeout(sock_type fd,int ms){
#ifdef _WIN32
    DWORD t=static_cast<DWORD>(ms);
#else
    timeval t{ms/1000,(ms%1000)*1000};
#endif
    if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&t),sizeof(t))||
       setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,reinterpret_cast<const char*>(&t),sizeof(t)))
        throw std::runtime_error("Socket timeout setup failed");
}
inline sockaddr_in address(const std::string& ip,unsigned p){
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(static_cast<uint16_t>(p));
    if(inet_pton(AF_INET,ip.c_str(),&a.sin_addr)!=1)throw std::runtime_error("Enter the receiver IPv4 address");
    return a;
}
inline void connect_to(Socket& s,const std::string& ip,unsigned p){
    auto a=address(ip,p);nonblock(s.fd,true);
    int result=connect(s.fd,reinterpret_cast<sockaddr*>(&a),sizeof(a));
    if(result!=0){
#ifdef _WIN32
        if(WSAGetLastError()!=WSAEWOULDBLOCK)throw std::runtime_error("Receiver connection failed");
#else
        if(errno!=EINPROGRESS)throw std::runtime_error("Receiver connection failed");
#endif
        fd_set f;FD_ZERO(&f);FD_SET(s.fd,&f);timeval t{5,0};
        int ready=select(static_cast<int>(s.fd+1),nullptr,&f,nullptr,&t);
        int err=0;socklen_type n=sizeof(err);
        if(ready<=0||getsockopt(s.fd,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&err),&n)||err)
            throw std::runtime_error("Receiver connection failed or timed out");
    }
    nonblock(s.fd,false);timeout(s.fd,3000);
}
inline void write(sock_type fd,const void* data,size_t n){
    const char* p=static_cast<const char*>(data);
    while(n){
#ifdef _WIN32
        int m=send(fd,p,static_cast<int>(std::min(n,size_t(65536))),0);
#else
        auto m=send(fd,p,std::min(n,size_t(65536)),MSG_NOSIGNAL);
#endif
        if(m<=0)throw std::runtime_error("Receiver disconnected or timed out");
        p+=m;n-=static_cast<size_t>(m);
    }
}
inline void read(sock_type fd,void* data,size_t n){
    char* p=static_cast<char*>(data);while(n){
        auto m=recv(fd,p,static_cast<int>(n),0);if(m<=0)throw std::runtime_error("Receiver disconnected or timed out");
        p+=m;n-=static_cast<size_t>(m);
    }
}
inline uint32_t be32(const unsigned char* p){return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];}
inline uint16_t be16(const unsigned char* p){return uint16_t((unsigned(p[0])<<8)|p[1]);}
inline std::array<unsigned char,12> header(const char* tag,unsigned w,unsigned h,unsigned n){
    std::array<unsigned char,12> b{};std::memcpy(b.data(),tag,4);
    b[4]=w>>8;b[5]=w;b[6]=h>>8;b[7]=h;b[8]=n>>24;b[9]=n>>16;b[10]=n>>8;b[11]=n;return b;
}
inline bool valid_pin(const std::string& p){return p.size()==8&&std::all_of(p.begin(),p.end(),[](char c){return c>='0'&&c<='9';});}
struct Frame {unsigned w=0,h=0;std::vector<unsigned char> jpeg;};
// The fast preset limits height, not the source aspect ratio. The receiver
// protocol currently limits frames to 1280 x 1024.
enum class Quality { fast, detail };
inline std::pair<unsigned,unsigned> dimensions(unsigned w,unsigned h,unsigned limitw=1280,unsigned limith=480){
    if(!w||!h)throw std::runtime_error("No screen available");
    double scale=std::min({1.0,double(limitw)/w,double(limith)/h});
    return {std::max(1u,unsigned(w*scale)),std::max(1u,unsigned(h*scale))};
}
inline std::pair<unsigned,unsigned> dimensions(unsigned w,unsigned h,Quality quality){return dimensions(w,h,1280,quality==Quality::fast?480:1024);}
class Client{
    Socket s{SOCK_STREAM};bool flow=false;
public:
    Client(const std::string& ip,const std::string& pin,unsigned p=port){
        if(!valid_pin(pin))throw std::runtime_error("Enter the eight-digit pairing code");
        connect_to(s,ip,p);auto msg="KVC2"+pin;write(s.fd,msg.data(),msg.size());
        unsigned char response[8];read(s.fd,response,4);
        if(std::memcmp(response,"OK2!",4))throw std::runtime_error("Pairing rejected; check the code");
        read(s.fd,response,4);auto caps=be32(response);
        if(!(caps&1))throw std::runtime_error("Receiver does not support JPEG casting");
        flow=bool(caps&16);
        if(flow){auto b=header("FLW2",0,0,1);write(s.fd,b.data(),b.size());unsigned char one=1;write(s.fd,&one,1);
            read(s.fd,response,8);if(std::memcmp(response,"FMT2",4))throw std::runtime_error("Receiver negotiation failed");}
    }
    void send_frame(const Frame& f){
        if(!f.w||!f.h||f.w>1280||f.h>1024||f.jpeg.empty()||f.jpeg.size()>4*1024*1024)throw std::runtime_error("Invalid capture frame");
        auto b=header("JPG2",f.w,f.h,static_cast<unsigned>(f.jpeg.size()));
        write(s.fd,b.data(),b.size());write(s.fd,f.jpeg.data(),f.jpeg.size());
        if(flow){unsigned char ack[8];read(s.fd,ack,8);if(std::memcmp(ack,"ACK2",4))throw std::runtime_error("Receiver frame acknowledgement failed");}
    }
};
struct Receiver{std::string ip,name;unsigned port;};
inline std::vector<Receiver> discover(){
    Socket s(SOCK_DGRAM);int yes=1;
    if(setsockopt(s.fd,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<const char*>(&yes),sizeof(yes)))throw std::runtime_error("Discovery unavailable");
    timeout(s.fd,250);
    std::array<unsigned char,12> q{};std::memcpy(q.data(),"KVD2",4);
    std::random_device random;for(size_t i=4;i<q.size();i++)q[i]=static_cast<unsigned char>(random());
    auto a=address("255.255.255.255",discovery_port);
    if(sendto(s.fd,reinterpret_cast<const char*>(q.data()),static_cast<int>(q.size()),0,reinterpret_cast<sockaddr*>(&a),sizeof(a))<0)
        throw std::runtime_error("Discovery broadcast failed; enter an IP instead");
    std::vector<Receiver> out;
    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(std::chrono::steady_clock::now()<end){
        unsigned char b[256]{};sockaddr_in peer{};socklen_type len=sizeof(peer);
        auto n=recvfrom(s.fd,reinterpret_cast<char*>(b),sizeof(b),0,reinterpret_cast<sockaddr*>(&peer),&len);
        if(n<18||std::memcmp(b,"KVR2",4)||std::memcmp(b+4,q.data()+4,8))continue;
        unsigned p=be16(b+12),name_len=b[17];
        if(!p||name_len>64||size_t(n)!=18+name_len||b[16])continue;
        char ip[INET_ADDRSTRLEN];if(!inet_ntop(AF_INET,&peer.sin_addr,ip,sizeof(ip)))continue;
        std::string name(reinterpret_cast<char*>(b+18),name_len);
        for(char& c:name)if(static_cast<unsigned char>(c)<32||static_cast<unsigned char>(c)>126)c='?';
        if(std::none_of(out.begin(),out.end(),[&](const Receiver& r){return r.ip==ip&&r.port==p;}))out.push_back({ip,name,p});
        if(out.size()>=32)break;
    }
    return out;
}
inline bool media_name_valid(const std::string& n){
    if(n.size()<5||n.size()>96||n[0]=='.'||n[0]==' '||n.find("..")!=std::string::npos)return false;
    for(unsigned char c:n)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c==' '||c=='_'||c=='-'||c=='.'))return false;
    auto ext=n.substr(n.find_last_of('.')==std::string::npos?n.size():n.find_last_of('.'));
    for(char& c:ext)if(c>='A'&&c<='Z')c=char(c+32);
    return ext==".jpg"||ext==".jpeg"||ext==".png"||ext==".webp"||ext==".bmp"||ext==".gif"||ext==".wav"||ext==".mp3"||ext==".flac"||ext==".ogg"||ext==".mp4"||ext==".mkv"||ext==".webm";
}
inline unsigned char media_reply(sock_type fd,std::atomic<bool>& stop,int seconds){
    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);
    while(!stop&&std::chrono::steady_clock::now()<end){
        fd_set f;FD_ZERO(&f);FD_SET(fd,&f);timeval t{0,250000};
        int n=select(static_cast<int>(fd+1),&f,nullptr,nullptr,&t);
        if(n<0)throw std::runtime_error("Media connection failed");
        if(n>0){unsigned char reply;read(fd,&reply,1);return reply;}
    }
    throw std::runtime_error(stop?"Cancelled.":"Media transfer timed out.");
}
template<class Status> void share_media(const std::string& host,const std::string& pin,const std::filesystem::path& path,std::atomic<bool>& stop,Status status,unsigned p=47569){
    if(!valid_pin(pin))throw std::runtime_error("Enter the eight-digit pairing code");
    std::string name=path.filename().u8string();
    if(!media_name_valid(name))throw std::runtime_error("Choose a supported media file with a simple filename.");
    std::string ext=path.extension().u8string();for(char& c:ext)if(c>='A'&&c<='Z')c=char(c+32);
    if(!std::filesystem::is_regular_file(path))throw std::runtime_error("Choose a regular media file.");
    uint64_t size=std::filesystem::file_size(path),limit=(ext==".jpg"||ext==".jpeg"||ext==".png"||ext==".webp"||ext==".bmp"||ext==".gif")?16ull*1024*1024:512ull*1024*1024;
    if(size<12||size>limit)throw std::runtime_error("Media file is empty or too large.");
    std::ifstream file(path,std::ios::binary);if(!file)throw std::runtime_error("Could not read media file.");
    Socket socket(SOCK_STREAM);connect_to(socket,host,p);
    std::array<unsigned char,22> b{};std::memcpy(b.data(),"KMS1",4);std::memcpy(b.data()+4,pin.data(),8);
    for(unsigned i=0;i<8;i++)b[12+i]=static_cast<unsigned char>(size>>(56-8*i));
    b[20]=static_cast<unsigned char>(name.size()>>8);b[21]=static_cast<unsigned char>(name.size());
    write(socket.fd,b.data(),b.size());write(socket.fd,name.data(),name.size());
    status("Approve the file on Casting OS...");
    if(media_reply(socket.fd,stop,40)!='A')throw std::runtime_error("Receiver declined the file.");
    std::array<char,65536> chunk{};uint64_t sent=0;unsigned last=101;
    while(sent<size&&!stop){
        auto len=static_cast<size_t>(std::min<uint64_t>(chunk.size(),size-sent));file.read(chunk.data(),static_cast<std::streamsize>(len));
        if(static_cast<size_t>(file.gcount())!=len)throw std::runtime_error("File changed during transfer.");
        write(socket.fd,chunk.data(),len);sent+=len;unsigned pc=static_cast<unsigned>(sent*100/size);
        if(pc!=last){status("Sending "+name+": "+std::to_string(pc)+"%");last=pc;}
    }
    if(stop)throw std::runtime_error("Cancelled.");
    status("Waiting for the receiver to save the file...");
    if(media_reply(socket.fd,stop,25)!='S')throw std::runtime_error("Receiver could not save the file.");
    status("Saved "+name+" to Media Player.");
}
inline int self_test(){
    auto h=header("JPG2",854,480,12345);
    if(be16(h.data()+4)!=854||be16(h.data()+6)!=480||be32(h.data()+8)!=12345||!valid_pin("01234567")||valid_pin("0123456x")||dimensions(1024,768)!=std::make_pair(640u,480u)||
       dimensions(2560,1080)!=std::make_pair(1137u,480u)||
       dimensions(1080,1920)!=std::make_pair(270u,480u)||
       dimensions(1920,1080,Quality::detail)!=std::make_pair(1280u,720u)||
       dimensions(1280,1024,Quality::detail)!=std::make_pair(1280u,1024u)||
       !media_name_valid("photo.png")||media_name_valid("../photo.png")||media_name_valid("test.exe"))return 1;
    return 0;
}
template<class Capture,class Status> void cast(const std::string& ip,const std::string& pin,unsigned p,std::atomic<bool>& stop,Capture capture,Status status){
    Client client(ip,pin,p);status("Casting screen. Press Stop to disconnect.");
    while(!stop){
        auto next=std::chrono::steady_clock::now()+std::chrono::milliseconds(67);
        Frame f=capture();if(stop)break;client.send_frame(f);
        std::this_thread::sleep_until(next);
    }
}
}
