#include "netplay_session.h"
#include "frame_input.h"
#include "netplay/game_menus.h"
namespace GameMenus {
SelectPlayers SelectPlayersState(){return SelectPlayers::Hidden;}
bool SelectPlayersSettled(){return false;}
int SelectPlayersCursor(){return 0;}
bool FileSelectWaiting(){return false;}
int FileSelectCursor(){return 0;}
uint16_t CurrentScene(){return 0;}
}
namespace DetClock {void Enable() noexcept{} void ResetPacing() noexcept{} }
namespace FrameInput {
Source callback;
int channel,frame;
void SetSource(Source s){callback=s;}
Frame SampleLocal(){
    Frame f{};
    f[0].connected=true;
    f[0].kind=WiiRemoteInput::Kind::Remote;
    f[0].sample.hold=1+channel+(frame%2)*4;
    return f;
}
}
