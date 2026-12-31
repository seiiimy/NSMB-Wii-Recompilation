"""Emit a small offline C++ test unit from the same component definitions used by the build.
No executable from the game is linked. No guest code, network, files from the disc or GPU.
Run with the repository root as cwd. The only argument is an output .cpp path.
"""
from pathlib import Path
import sys
base=Path('runtime/src')
def read(name):
    return (base/name).read_text(encoding='utf8')
def part(s,start,end):
    i=s.index(start)
    return s[i:s.index(end,i)]
def function(s,start):
    return part(s,start,"\n}")+"\n}\n"
def struct(s,name):
    return part(s,'struct '+name+' {','\n};')+'\n};\n'
def capture(name):
    return function(read(name),'void VDReplay::Capture')
unit=r'''
#include <cassert>
#include <iostream>
#include <chrono>
#include <memory>
#include <unordered_set>
#include <unordered_map>
#include "host_context.h"
#include "fiber_manager.h"
#include "netplay/vd_boundary.h"
#include "netplay/vd_checkpoint.h"
#include "hle/controller_status_contract.h"
#include "frame_input.h"
#include "det_clock.h"
#include "timebase_contract.h"
using namespace std::chrono_literals;
using Clock=std::chrono::steady_clock;
#define RT_LOG(tag) std::cerr
#define RT_LOGF(tag,...) ((void)0)
void ShowRuntimeFatalPopup(std::string_view,std::string_view) noexcept { std::abort(); }
namespace WiiRemoteInput {
Kind EffectiveKind(uint32_t){return Kind::Remote;}
bool ReadKpadSample(uint32_t,KpadSample&){return false;}
}
namespace InputBindings { bool InputBlocked() noexcept{return false;} }
namespace NetplayUi { void FilterGameInput(uint32_t,WiiRemoteInput::KpadSample&){} }
'''
unit+=read("det_clock.cpp").replace('#include "runtime_log.h"','')+'\n'
unit+=read("frame_input.cpp")+'\n'
f=read('fiber_manager.cpp')
unit+=part(f,'namespace Fiber {','void GuestFiberManager::PurgePendingFibers()')
unit+='std::atomic<uint32_t> g_viRetracePendingCount{0};\n'
for sig in ['void GuestFiberManager::Initialize()', 'void GuestFiberManager::Shutdown()',
            'bool GuestFiberManager::RegisterMainThreadAsFiber(', 'GuestFiber* GuestFiberManager::GetFiber(']:
    unit+=function(f,sig)
unit+='}\n'+function(f,'void Fiber::GuestFiberManager::CaptureParked(')
s=read('hle/os/os_sleep.cpp')
unit+='namespace OsHleInternal {\n'+struct(read('hle/os/os_internal.h'),'SleepTimerEntry')
unit+=part(s,'std::mutex gSleepTimerMutex;','void CancelSleepTimer')
unit+=part(s,'std::mutex gOutstandingParkMutex;','std::unordered_set<uint32_t> gOutstandingParks;')
unit+='std::unordered_set<uint32_t> gOutstandingParks;\n}\n'+capture('hle/os/os_sleep.cpp')
unit+='thread_local int g_alarmProcessDepth=0;\n'+capture('hle/os/os_alarm.cpp')
unit+=struct(read('hle/vi.cpp'),'ViState')+'ViState g_vi; std::mutex g_viMutex;\n'+capture('hle/vi.cpp')
unit+='constexpr uint32_t kDefaultSampleRate=32000;\n'+struct(read('hle/audio/audio.cpp'),'AIDmaState')
unit+='AIDmaState g_ai;\n'+capture('hle/audio/audio.cpp')
unit+=struct(read('hle/input/kpad.cpp'),'ChannelState')
unit+='std::array<ChannelState,4> g_channels{}; uint32_t g_passthroughAdded[4]{};\n'+capture('hle/input/kpad.cpp')
w=read('hle/input/wpad.cpp')
unit+=part(w,'constexpr uint32_t kDefaultWorkMemSize','void InvokeWpadCallback')
unit+=part(w,'struct SpeakerChannel {','void SendReport(')+capture('hle/input/wpad.cpp')
unit+=Path('runtime/tests/vd_parked_test.inl').read_text(encoding='utf8')
Path(sys.argv[1]).write_text(unit,encoding='utf8')
