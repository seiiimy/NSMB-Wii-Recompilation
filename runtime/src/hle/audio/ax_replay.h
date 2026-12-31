#pragma once
#include "ax_internal.h"
#include "ax_voice_tags.h"
#include "netplay/vd_boundary.h"
#include <deque>
#include <memory>
#include <mutex>
namespace AxDspHle {
// Local values only. The worker, mutexes, logged warnings and host mappings
// remain attached to the original instance.
struct AxReplayState {
    struct AuxBlock {
        uint32_t addr = 0;
        std::array<int32_t, kAxSamplesPerFrame> data{};
    };


    MailState m_mailState = MailState::WaitingForCmdListSize;
    bool m_toDspBusy = false;
    uint32_t m_cmdListSize = 0;
    std::array<uint16_t, 512> m_cmdList{};
    std::deque<uint32_t> m_cpuMails;
    uint32_t m_lastCpuMail = 0;
    uint32_t m_compressorPos = 0;
    uint32_t m_deferredResumeCallbacks = 0;
    uint32_t m_ucodeCrc = 0;
    PBLayout m_pbLayout = PBLayout::Unknown;
    AXCommandLayout m_commandLayout = AXCommandLayout::Auto;
    bool m_triedLoadCoeffs = false;
    bool m_hasCoeffs = false;
    std::array<int16_t, 0x800> m_coeffs{};
    // Indexed by AxBus. The wiimote buses live in their own array because they
    // are 18 samples per frame rather than 96.
    std::array<std::array<int, kAxSamplesPerFrame>, kAxRegularBusCount> m_bus{};
    std::array<std::array<int, kAxWiimoteSamplesPerFrame>, kAxWiimoteBusCount> m_wmBus{};
    std::array<float, kAxWiimoteBusCount / 2> m_hostRemoteLast{};  // MixHostRemotes
    uint16_t m_lastMainVolume = 0x8000;
    std::array<uint16_t, 3> m_lastAuxVolumes{};

    // The Music / Sound Effects split of the speaker output (RecordSpeakerFrame).
    struct SpeakerFrame {
        uint32_t addr = 0;
        bool valid = false;
        std::array<uint8_t, kAxSamplesPerFrame * 4> guest{};
        std::array<uint8_t, kAxSamplesPerFrame * 4> speaker{};
    };
    bool m_splitMix = false;
    float m_musicVolume = 1.0f;
    float m_effectsVolume = 1.0f;
    float m_menuVolume = 1.0f;
    std::array<int, kAxSamplesPerFrame> m_musicL{};
    std::array<int, kAxSamplesPerFrame> m_musicR{};
    std::array<int, kAxSamplesPerFrame> m_menuL{};
    std::array<int, kAxSamplesPerFrame> m_menuR{};
    // Set on the guest thread with the mix idle (DispatchCommandList), read by the mix.
    float m_frameMusicVolume = 1.0f, m_frameEffectsVolume = 1.0f, m_frameMenuVolume = 1.0f;
    AxVoiceTags::Tags m_voiceTags{};
    bool m_voiceTagsValid = false;
    uint8_t m_voiceKind = AxVoiceTags::kUnknown;  // the voice ProcessPBList is mixing
    // About 200 ms of AX frames: the AI can play a block well after it was mixed when a frame hitches.
    std::array<SpeakerFrame, 64> m_speakerFrames{};
    size_t m_nextSpeakerFrame = 0;
    std::array<uint8_t, kAxSamplesPerFrame * 4 * 8> m_speakerBlock{};


    AXCommandLayout m_mixLayout = AXCommandLayout::New;
    uint32_t m_mixCmdListSize = 0;

    // Aux marshalling. m_deferredAux is written by the guest thread before the
    // worker is signalled and read by whichever thread runs the mix.
    bool m_deferredAux = false;
    uint32_t m_auxOutCount = 0;
    uint32_t m_auxInCount = 0;
    std::array<AuxBlock, 24> m_auxOut{};
    std::array<AuxBlock, 24> m_auxIn{};
    void exchange(AxReplayState& saved) noexcept {
        using std::swap;
        swap(m_mailState,saved.m_mailState);
        swap(m_toDspBusy,saved.m_toDspBusy);
        swap(m_cmdListSize,saved.m_cmdListSize);
        swap(m_cmdList,saved.m_cmdList);
        swap(m_cpuMails,saved.m_cpuMails);
        swap(m_lastCpuMail,saved.m_lastCpuMail);
        swap(m_compressorPos,saved.m_compressorPos);
        swap(m_deferredResumeCallbacks,saved.m_deferredResumeCallbacks);
        swap(m_ucodeCrc,saved.m_ucodeCrc);
        swap(m_pbLayout,saved.m_pbLayout);
        swap(m_commandLayout,saved.m_commandLayout);
        swap(m_triedLoadCoeffs,saved.m_triedLoadCoeffs);
        swap(m_hasCoeffs,saved.m_hasCoeffs);
        swap(m_coeffs,saved.m_coeffs);
        swap(m_bus,saved.m_bus);
        swap(m_wmBus,saved.m_wmBus);
        swap(m_hostRemoteLast,saved.m_hostRemoteLast);
        swap(m_lastMainVolume,saved.m_lastMainVolume);
        swap(m_lastAuxVolumes,saved.m_lastAuxVolumes);
        swap(m_splitMix,saved.m_splitMix);
        swap(m_musicVolume,saved.m_musicVolume);
        swap(m_effectsVolume,saved.m_effectsVolume);
        swap(m_menuVolume,saved.m_menuVolume);
        swap(m_musicL,saved.m_musicL);
        swap(m_musicR,saved.m_musicR);
        swap(m_menuL,saved.m_menuL);
        swap(m_menuR,saved.m_menuR);
        swap(m_frameMusicVolume,saved.m_frameMusicVolume);
        swap(m_frameEffectsVolume,saved.m_frameEffectsVolume);
        swap(m_frameMenuVolume,saved.m_frameMenuVolume);
        swap(m_voiceTags,saved.m_voiceTags);
        swap(m_voiceTagsValid,saved.m_voiceTagsValid);
        swap(m_voiceKind,saved.m_voiceKind);
        swap(m_speakerFrames,saved.m_speakerFrames);
        swap(m_nextSpeakerFrame,saved.m_nextSpeakerFrame);
        swap(m_speakerBlock,saved.m_speakerBlock);
        swap(m_mixLayout,saved.m_mixLayout);
        swap(m_mixCmdListSize,saved.m_mixCmdListSize);
        swap(m_deferredAux,saved.m_deferredAux);
        swap(m_auxOutCount,saved.m_auxOutCount);
        swap(m_auxInCount,saved.m_auxInCount);
        swap(m_auxOut,saved.m_auxOut);
        swap(m_auxIn,saved.m_auxIn);
    }
};
struct AxReplayGate {
    std::mutex& control;
    std::mutex& mix;
    const bool& busy;
    const bool& pending;
    const bool& stopping;
    const bool& enabled;
    bool quiet() const noexcept {return !busy && !pending && !stopping;}
};
template<class Snapshot> inline void captureMixer(Snapshot& b,AxReplayState& state,AxReplayGate gate){
    std::scoped_lock guard(gate.control,gate.mix);
    if(!gate.quiet() || state.m_cpuMails.size()>4096){b.reject();return;}
    const auto generation=g_aramWindowGeneration.load();
    const bool enabled=gate.enabled;
    auto saved=std::make_shared<AxReplayState>(state);
    b.add([gate,generation,enabled] {
        std::scoped_lock guard(gate.control,gate.mix);
        return gate.quiet() && gate.enabled==enabled && generation==g_aramWindowGeneration.load();
    },[&state,gate,saved]() noexcept {
        std::scoped_lock guard(gate.control,gate.mix);
        state.exchange(*saved);
    });
    b.remember(g_axTaskPtr);
}
}
