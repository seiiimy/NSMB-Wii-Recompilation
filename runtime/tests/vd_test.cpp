#include "netplay/vd_online.h"
#include "netplay_lobby.h"
#include <iostream>
#include <fstream>
#include <thread>
#include <chrono>
using namespace std::chrono_literals;
using namespace NetplayLobby;
std::string readCode(const char* path) {
    for(int i=0;i<800;i++){
        std::string s;
        if(std::ifstream(path)>>s) return s;
        std::this_thread::sleep_for(10ms);
    }
    return {};
}
int run(bool host) {
    if(host) {
        if(!VDOnline::Open()) return 1;
        Host(2,0);
        std::ofstream("invite.tmp")<<VDOnline::Card(1);
        if(!VDOnline::Accept(readCode("answer.tmp"))) return 2;
    } else {
        auto code=readCode("invite.tmp");
        if(code.empty() || !VDOnline::Open(code)) return 3;
        Browse();
        std::ofstream("answer.tmp")<<VDOnline::Card(0);
        if(!ConnectDirect("127.0.0.1:52131")) return 4;
    }
    Plan plan;
    for(int i=0;i<1000 && !TakePlan(plan);i++){
        if(host && Get().members.size()==2 && Get().phase==Phase::Hosting) Start();
        std::this_thread::sleep_for(10ms);
    }
    if(!plan.sessionId || plan.nandFiles["test.bin"].size()!=33000) return 5;
    if(!VDOnline::Prepare(plan.sessionId)) return 6;
    Stop();
    VDOnline::Close();
    if(!VDOnline::Resume(plan.sessionId,host)) return 7;
    Netplay::UdpSocket game;
    if(!game.Open(host?52130:0)) return 8;
    Netplay::Address dest,from;
    if(!host && !Netplay::ParseAddress(plan.host,52130,dest)) return 9;
    unsigned char data[1400]={},rx[1400];
    data[0]=host?1:2;
    bool received=false;
    for(int i=0;i<1800;i++) {
        if(dest.Valid()) game.SendTo(dest,data,sizeof data);
        if(game.ReceiveFrom(from,rx,sizeof rx,3)==sizeof rx && rx[0]!=data[0]){
            received=true;
            dest=from;
            if(!host) break;
            for(int j=0;j<10;j++) game.SendTo(dest,data,sizeof data);
            break;
        }
    }
    return received?0:10;
}
int main(int argc,char**) {
    int result=run(argc>1);
    Stop();
    VDOnline::Close();
    std::cerr<<"result="<<result<<"\n";
    return result;
}
