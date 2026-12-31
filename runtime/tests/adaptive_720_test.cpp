#include "adaptive_720.h"
#include <cassert>
#include <iostream>
int main(){
    DisplaySettings::Adaptive720 d;
    auto frames=[&](int n,double ms){while(n-->0)d.sample(ms);};
    frames(500,16.667);assert(d.current()==1.5f);
    frames(80,23);d.sample(170);assert(d.current()==1.5f);
    frames(180,22);assert(d.current()==1.25f);
    frames(360,25);assert(d.current()==1.f);
    frames(1200,26);assert(d.current()==0.75f);
    frames(3500,16.667);assert(d.current()==1.5f);
    d=DisplaySettings::Adaptive720{};
    frames(120,16.67);
    for(int i=0;i<720;++i){
        DisplaySettings::NoteNetworkWait();
        assert(!d.sample(45.0,DisplaySettings::TakeNetworkWait()));
        assert(!DisplaySettings::TakeNetworkWait());
    }
    assert(d.current()==1.5f);
    frames(180,17.9);assert(d.current()==1.25f);
    frames(1000,16.667);assert(d.current()==1.5f);
    std::cout<<"OK network stalls excluded, sustained 17.9 ms detected, recovered to 720p\n";
    std::cout<<"OK 720 -> 600 -> 480 -> 360 -> 720; ignores short spikes\n";
}