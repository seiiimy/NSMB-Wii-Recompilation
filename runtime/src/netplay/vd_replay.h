// Adapted from VanillaDeluxeGodot core/net/timeline.h and net_types.h.
// MIT, see runtime/third_party/vd/LICENSE. Wii samples never travel as raw structs.
#pragma once
#include "frame_input.h"
#include <vector>
#include <cstring>
namespace VDReplay {
using Step = int32_t;
enum { MAX_PLAYERS = 4, MAX_BACK = 20, RING = 1024 };
struct Input {
    bool connected = false;
    uint8_t kind = 0;
    WiiRemoteInput::KpadSample sample{};
    bool operator==(const Input& other) const {
        if (connected != other.connected || kind != other.kind) return false;
        if (!connected) return true;
        const auto& a = sample;
        const auto& b = other.sample;
        return std::memcmp(&a.hold, &b.hold, sizeof(a.hold)) == 0 &&
               std::memcmp(&a.acc, &b.acc, sizeof(a.acc)) == 0 &&
               std::memcmp(&a.hasNunchuk, &b.hasNunchuk, sizeof(a.hasNunchuk)) == 0 &&
               std::memcmp(&a.stick, &b.stick, sizeof(a.stick)) == 0 &&
               std::memcmp(&a.nunchukAcc, &b.nunchukAcc, sizeof(a.nunchukAcc)) == 0 &&
               std::memcmp(&a.hasClassic, &b.hasClassic, sizeof(a.hasClassic)) == 0 &&
               std::memcmp(&a.clHold, &b.clHold, sizeof(a.clHold)) == 0 &&
               std::memcmp(&a.clLStick, &b.clLStick, sizeof(a.clLStick)) == 0 &&
               std::memcmp(&a.clRStick, &b.clRStick, sizeof(a.clRStick)) == 0 &&
               std::memcmp(&a.clLStickRaw, &b.clLStickRaw, sizeof(a.clLStickRaw)) == 0 &&
               std::memcmp(&a.clRStickRaw, &b.clRStickRaw, sizeof(a.clRStickRaw)) == 0 &&
               std::memcmp(&a.clTriggerL, &b.clTriggerL, sizeof(a.clTriggerL)) == 0 &&
               std::memcmp(&a.clTriggerR, &b.clTriggerR, sizeof(a.clTriggerR)) == 0;
    }
    bool operator!=(const Input& o) const { return !(*this == o); }
};
struct Game {
    virtual ~Game() {}
    virtual void save(Step next) = 0;             // remember the game as it is before step `next`
    virtual bool load(Step next) = 0;             // go back to that moment. false = it is gone
    virtual void forget_before(Step next) = 0;    // nobody will go back behind this
    // Runs one step. again = this step was shown before with other inputs: no sound, no picture needed.
    virtual void run(Step step, const Input in[MAX_PLAYERS], bool again) = 0;
    virtual uint32_t checksum() = 0;              // of the state after the last step, equal on all PCs
    virtual int describe(char *out, int size) { if (size) out[0] = 0; return 0; }  // the same values as text, one per line
    virtual bool rebuild() { return false; }      // start again as at step 0 (the session then runs all inputs again)
};


struct Plan {
    Step from = 0, to = -1;          // runs these steps, both included. to < from: nothing to do
    bool back = false;               // goes back to `from` first
    Step shown = -1;                 // steps up to here have been shown before
    Input in[MAX_BACK + 12][MAX_PLAYERS];
    uint32_t sum[MAX_BACK + 12]{};     // filled by run
    bool failed = false;
    int count() const { return to - from + 1; }
};

struct TimelineStats {
    uint32_t steps = 0;              // new steps shown
    uint32_t again = 0;              // steps that ran again
    uint32_t back = 0;               // times it went back
    uint32_t back_for[MAX_PLAYERS] = {};  // because of this player's input
    uint32_t depth[MAX_BACK + 12] = {};   // how many times it went back that many steps
    uint32_t promises = 0, promises_kept = 0, promises_broken = 0;
};

// For a scheduler outside (core/platform/ahead.h): every input as it becomes known.
struct Event {
    Step step;
    uint8_t player;
    bool real;                       // false = early: the step may still get more
    Input in;
};

class Timeline {
public:
    // true: somebody else runs the game. plan, run and done are not used, inputs come out as events and the other one
    // tells with ran_outside and final_outside how far it is.
    bool outside = false;
    std::vector<Event> events;
    void ran_outside(Step s) { ran_ = s; }
    void final_outside(Step s, uint32_t sum) {
        sum_[s & (RING - 1)] = sum;
        solid_ = s;
    }
    bool redo_wanted() const { return redo_ >= 0; }
    Step take_redo() { const Step r = redo_; redo_ = -1; return r; }

    void begin(int players, int local);
    int playerCount()const{return players_;}
    int localSlot()const{return local_;}

    // ---- inputs
    // The real input of the step after known(player). false = it contradicts one that was given before.
    bool put(int player, Step s, const Input &in);
    void promise(int player, Step s, const Input &in);
    Step known(int player) const { return track_[player].known; }
    Step known_all() const;
    // The player is gone: nothing pressed from this step on.
    void leave(int player, Step from);
    bool left(int player) const { return track_[player].gone >= 0; }
    Step gone(int player) const { return track_[player].gone; }
    Step promised(int player) const { return track_[player].promised; }

    // ---- the game
    Step ran() const { return ran_; }           // newest step of the game
    Step solid() const { return solid_; }       // up to here every step ran with everybody's real inputs
    // What to do so that the game is at `target` with the best known inputs.
    bool plan(Step target, Plan *out);
    static void run(Game &game, Plan *plan);    // without the lock
    void done(const Plan &plan);
    const Input &used(int player, Step s) const { return used_[s & 63][player]; }   // of the last 64 steps
    uint32_t sum(Step s) const { return sum_[s & (RING - 1)]; }
    // The next plan starts again at this step (repair after a difference between two PCs).
    void redo(Step from);
    void restart();                             // the game was started again: everything runs again from step 0
    // Moves solid() on. Also part of plan().
    void settle();

    TimelineStats stats;
    // Every real input since the start, for sending, replays, spectators and a restart.
    const std::vector<Input> &log(int player) const { return track_[player].log; }

private:
    struct Track {
        std::vector<Input> log;      // every real input since step 0
        Step known = -1;
        Step gone = -1;              // first step without this player, -1 = still here
        Step promised = -1;          // step of the newest promise, -1 = none
        Input promise;
    };
    Step first_wrong(int *player) const;
    Track track_[MAX_PLAYERS];
    Input used_[64][MAX_PLAYERS];
    uint32_t sum_[RING];
    int players_ = 0, local_ = 0;
    Step ran_ = -1, solid_ = -1, shown_ = -1, redo_ = -1;
};

}  // namespace VDReplay
