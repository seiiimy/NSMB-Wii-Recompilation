// Exercise only pending-session import and normal leave. No game or restart.
#include "netplay/netplay_start.cpp"
#include <cassert>
#include <iostream>
namespace VDOnline {
bool Active(){return false;}
bool Prepare(uint64_t){return false;}
bool Resume(uint64_t,bool){return false;}
void Close(){}
}
static bool ready=true,idle=true;
namespace VDSave {bool nandIdle(){return idle;}}
namespace NetplaySession {bool HostSaveReady(){return ready;}}
int main(int argc,char** argv){
    assert(argc==2);
    namespace fs=std::filesystem;
    fs::path dir;
    assert(VDSave::uniqueDir(fs::absolute(argv[1]),dir));
    fs::current_path(dir);
    using namespace NetplayStart;
    VDSave::File a{true,{'0','1'}},b{true,{'0','2'}},f;
    const auto mine=dir/"test.bin";
    assert(VDSave::stage(mine,a));
    NetplaySession::Config config;
    int file=0;
    auto start=[&](int slot){
        fs::create_directories(SessionNand());
        assert(VDSave::stage(SessionNand()/SaveFile(),a));
        std::ofstream out(SessionFile());
        out<<"created="<<std::time(nullptr)<<"\nid=89\nslot="<<slot<<"\nplayers=2\ndelay=3\nfile=0\nhost=local\n";
        out.close();
        assert(TakePendingSession(config,file));
        assert(RuntimeNandPath::NandRootOverride()==SessionNand());
        assert(VDSave::stage(SessionNand()/SaveFile(),b));
    };
    for(int i=0;i<3;++i){
        start(0);idle=i!=0;ready=i!=1;
        if(i!=2)PrepareToLeave();
        assert(fs::exists(HostMarker()));
        assert(!TakePendingSession(config,file));
        assert(!fs::exists(SessionNand())&&VDSave::read(mine,f)&&f==a);
    }
    start(1);PrepareToLeave();
    assert(VDSave::read(mine,f)&&f==a);
    start(0);PrepareToLeave();
    assert(VDSave::read(mine,f)&&f==b&&!fs::exists(HostMarker()));
    std::cout<<"OK real session import, blocked writes, interrupted host, guest isolation, normal exit\n";
}