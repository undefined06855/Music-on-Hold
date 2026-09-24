#include "PlayLayer.hpp"

MusicInfo MusicInfo::save(FMOD::Channel* channel) {
    MusicInfo ret;
    channel->getPosition(&ret.offset, FMOD_TIMEUNIT_MS);
    channel->getLoopCount(&ret.loopCount);
    channel->getNumDSPs(&ret.dspCount);
    return ret;
}

void MusicInfo::load(FMOD::Channel* channel) {
    channel->setLoopCount(this->loopCount);

    // don't need to set position for looping songs, assume they don't need to sync
    if (this->loopCount != -1) {
        channel->setPosition(this->offset, FMOD_TIMEUNIT_MS);
    }
}

void HookedPlayLayer::pauseGame(bool unfocused) {
    auto fields = m_fields.self();
    auto engine = FMODAudioEngine::get();

    float cutoff = geode::Mod::get()->getSettingValue<uint64_t>("low-pass-cutoff");
    int gain = geode::Mod::get()->getSettingValue<uint64_t>("fader-gain");

    for (auto& [ id, music ] : engine->m_fmodMusic) {
        auto channel = engine->channelForChannelID(music.m_channelID);
        if (!channel) continue;

        fields->m_musicInfo[id] = MusicInfo::save(channel);

        channel->setLoopCount(-1);

        FMOD::DSP* dsp;
        engine->m_system->createDSPByType(FMOD_DSP_TYPE_LOWPASS, &dsp);
        dsp->setParameterFloat(FMOD_DSP_LOWPASS_RESONANCE, 0.f);
        dsp->setParameterFloat(FMOD_DSP_LOWPASS_CUTOFF, cutoff);
        channel->addDSP(FMOD_CHANNELCONTROL_DSP_HEAD, dsp);

        engine->m_system->createDSPByType(FMOD_DSP_TYPE_FADER, &dsp);
        dsp->setParameterFloat(FMOD_DSP_FADER_GAIN, gain);
        channel->addDSP(FMOD_CHANNELCONTROL_DSP_HEAD, dsp);
    }

    PlayLayer::pauseGame(unfocused);

    if (!m_playerDied) this->resumeAudio();
}

void HookedPlayLayer::resume() {
    auto fields = m_fields.self();
    auto engine = FMODAudioEngine::get();

    for (auto& [ id, music ] : engine->m_fmodMusic) {
        if (!fields->m_musicInfo.contains(id)) continue;

        auto channel = engine->channelForChannelID(music.m_channelID);
        if (!channel) continue;

        auto info = fields->m_musicInfo.at(id);
        info.load(channel);

        FMOD::DSP* dsp;
        channel->getDSP(FMOD_CHANNELCONTROL_DSP_HEAD, &dsp);
        channel->removeDSP(dsp);
        dsp->release();

        channel->getDSP(FMOD_CHANNELCONTROL_DSP_HEAD, &dsp);
        channel->removeDSP(dsp);
        dsp->release();

        int numDSPs;
        auto res = channel->getNumDSPs(&numDSPs);
        if (info.dspCount != numDSPs && res == FMOD_OK) {
            geode::log::warn("Failed to remove all DSPs from channel {}! Force removing the remaining {} DSPs", id, numDSPs - info.dspCount);
            for (int i = 0; i < numDSPs - info.dspCount; i++) {
                FMOD::DSP* dsp;
                channel->getDSP(FMOD_CHANNELCONTROL_DSP_HEAD, &dsp);

                char name[32];
                dsp->getInfo(name, nullptr, nullptr, nullptr, nullptr);
                geode::log::warn("Removing DSP {}!", name);

                channel->removeDSP(dsp);
                dsp->release();
            }
        }
    }

    fields->m_musicInfo.clear();

    PlayLayer::resume();
}
