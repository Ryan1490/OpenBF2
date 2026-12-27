// Collects level voice definitions and resolves message IDs to randomized speech ranges.
// Radio samples for each message/voice pair must remain contiguous, and team sample lists
// stay aligned with speech texts. Dedicated servers retain the registry through the null sound engine.

#include "VoiceMessages.h"
#if !DEDICATED
#include "../../Sound/SoundPolicy.h"
#endif
#include "../../Core/GameLogs.h"
#include "../../Core/StringUtil.h"      // getLowerCase - addHelpMessage's key
#include "../../Sound/BfSound.h"        // g_bfSound - engine() (+0x28) for the quality test
#include "../../Sound/NullSound.h"      // ISoundEngine / ISoundTemplate / ISound
#include "../../Math/Vec3.h"            // the listener position - playSoldierVO, getFreeVOSoundIndex
#include "../Objects/Game/Soldier.h"    // Soldier::getTeam (+0x1F0) / say - the local soldier VO
#include <cmath>                        // sqrt - playSoldierVO's range test
#include <cstdarg>                      // RadioEmotes.log
#include <cstdio>
#include <cstdlib>                      // rand - getSpeechId
#include <cstring>                      // memset - the speech table
#include "../../Platform/MsvcRand.h"  // [CHOSEN, not recovered] the client CRT's rand (MSVCR71)

namespace dice {
namespace hfe {

namespace {
// Casts an object known to be a Soldier, retaining native base adjustment.
// [INFERRED] Return type from its callers.
world::Soldier* iobjectToSoldier(world::IObject* object)
{
    return static_cast<world::Soldier*>(object);
}

// [CHOSEN, not recovered] RadioEmotes.log in the working directory: every gesture a mod declares,
// then each one played or refused. Never created for a mod without addEmoteTrigger.
void logEmote(const char* format, ...)
{
    static std::FILE* const file = writesGameLogs() ? std::fopen("RadioEmotes.log", "w") : 0;
    if (!file)
        return;
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(file, format, arguments);
    va_end(arguments);
    std::fputc('\n', file);
    std::fflush(file);
}
} // anonymous namespace

bool g_closedVehicleRadio = false;   // [CHOSEN, not recovered] see VoiceMessages.h

#if !DEDICATED
// [CHOSEN, not recovered] Ryan1490/OpenBF2#15. A radio filter and its speech must share
// the same gain without changing an unrelated phrase already playing on another handle.
struct VoiceMessages::RadioState {
    struct Gain : ISoundEvaluator {
        bool repeated = false;
        float getValue(float volume, int) override {
            return soundpolicy::session().active ? volume * radio_mix::levels().factor(repeated, radio_mix::now()) : volume;
        }
    } gains[2];
    ISound* slots[2][3] = {}; // per class: team 1, team 2, filter
    radio_mix::History history;
    unsigned sessionId = 0;
    unsigned revision = 0;
    bool spotted[256] = {};

    RadioState() { gains[1].repeated = true; }
    ~RadioState() {
        for (auto& row : slots)
            for (ISound* s : row)
                if (s) s->release();
    }

    void index(const std::map<std::string,int>& messages) {
        std::memset(spotted, 0, sizeof(spotted));
        for (const auto& pair : messages)
            if (static_cast<unsigned>(pair.second) < 256)
                spotted[pair.second] = radio_mix::spotKey(pair.first);
        revision = radio_mix::definitions().revision;
    }

    // -1 is the original volume and original handle. The server never allocates this state.
    int route(const std::map<std::string,int>& messages, int message, radio_mix::Source src,
              bool record = true) {
        const auto& policy = soundpolicy::session();
        if (!policy.active) return -1;
        if (sessionId != policy.revision) {
            history = radio_mix::History();
            sessionId = policy.revision;
        }
        history.syncTeam(src.listener);
        if (revision != radio_mix::definitions().revision) index(messages);
        if (static_cast<unsigned>(message) >= 256 || !spotted[message]) return -1;
        // Even a report started at 100% must follow a slider dragged during the call.
        return history.duplicate(src, message, radio_mix::now(), record) ? 1 : 0;
    }

    static bool silent(int row) {
        const auto& levels = radio_mix::levels();
        return row >= 0 && (!levels.spotted.percent || (row && !levels.repeat.percent));
    }

    ISound* select(int row, int slot, ISound* original, const float* parent) {
        if (row < 0 || !original) return original;
        ISound*& s = slots[row][slot];
        if (!s && original->getTemplate()) {
            s = original->getTemplate()->createSound();
            if (s) s->setVolumeEvaluator(&gains[row], parent);
        }
        return s ? s : original;
    }
};
#endif

// BF2.exe 0x004F7560; ELF 0x081231B0. Tests the existing sound without changing ownership.
bool VoiceMessages::isHelpVOPlaying() const
{
    return m_helpSound && m_helpSound->isPlaying();
}

// Normalizes all supplied paths with trailing slashes, clears the speech table to
// 1, and initializes sound state with a 15 m voice range.
// BF2.exe 0x004F9770.
VoiceMessages::VoiceMessages(const std::string& team1RadioPath, const std::string& team2RadioPath,
                             const std::string& voPath)
    : m_voVolume(1.0f),                                      // +0x0C
      m_radioVolume(1.0f),                                   // +0x10
      m_filterSound(0),                                      // dword 2081
      m_helpSound(0),                                        // dword 2084
      m_voRange(15.0f)                                       // dword 2097 = 0x41700000
{
    m_radioSound[0] = 0;                                     // dwords 2082, 2083
    m_radioSound[1] = 0;
    for (int team = 0; team < 2; ++team)                     // dwords 2091..2094
        for (int k = 0; k < 2; ++k)
            m_localVOSound[team][k] = 0;

    m_radioPath[0] = team1RadioPath;                         // std::string::assign(this, a2)
    m_radioPath[1] = team2RadioPath;                         // assign(this + 4, a3)
    appendSlash(m_radioPath[0]);                             // the two-iteration appendSlash loop
    appendSlash(m_radioPath[1]);
    m_voPath = voPath;                                       // assign(this + 8, a4)
    appendSlash(m_voPath);
#if !DEDICATED
    m_mix = new RadioState;
#endif

    std::memset(m_speech, 0xFF, sizeof(m_speech));           // memset(this + 132, 255, 0x2000):
                                                             // every range starts {-1, -1}
}

// Releases each team's radio and local voice sounds, then filter and help sounds,
// before member-owned weak references and containers are destroyed.
VoiceMessages::~VoiceMessages()
{
    for (int team = 0; team < 2; ++team)
    {
        if (m_radioSound[team])
            m_radioSound[team]->release();                   // slot +0x04
        for (int k = 0; k < 2; ++k)
            if (m_localVOSound[team][k])
                m_localVOSound[team][k]->release();
    }
    if (m_filterSound)
        m_filterSound->release();
#if !DEDICATED
    delete m_mix;
#endif
    if (m_helpSound)
        m_helpSound->release();
}

// appendSlash - ELF 0x8123580, 108 B. A non-empty path gets a trailing '/' unless it has one.
// (The _M_leak_hard in the decompilation is the COW string un-sharing before the last-char read.)
void VoiceMessages::appendSlash(std::string& path)
{
    if (!path.empty() && path[path.size() - 1] != '/')
        path.append(1, '/');
}

// setVolumes - ELF 0x8121580, 72 B. Both clamped to [0, 1] with the x87 compare-and-select the
// decompiler shows; VoiceMessages.con sets 1.0 1.0.
// BF2.exe 0x004F7530.
void VoiceMessages::setVolumes(float voVolume, float radioVolume)
{
    float vo;
    if (voVolume < 0.0f)
        vo = 0.0f;
    else
        vo = (voVolume <= 1.0f) ? voVolume : 1.0f;
    m_voVolume = vo;                                         // +0x0C

    float radio;
    if (0.0f > radioVolume)
        radio = 0.0f;
    else
        radio = (radioVolume > 1.0f) ? 1.0f : radioVolume;
    m_radioVolume = radio;                                   // +0x10
}

// addMessage - ELF 0x81215D0, 391 B. The new id is the current count; the 257th message is refused
// (`cmp count, 0FFh; ja` - unsigned). A name already present is reassigned the new id: the
// lower_bound / insert_unique pair is followed by an unconditional store into the node's value.
// BF2.exe 0x004F8860.
int VoiceMessages::addMessage(const std::string& name)
{
    const unsigned int id = static_cast<unsigned int>(m_messages.size());   // dword 7
    if (id > 0xFF)
        return -1;
    m_messages[name] = static_cast<int>(id);
#if !DEDICATED
    m_mix->revision = 0;
#endif
    return static_cast<int>(id);
}

// Adds a speech sample to the last message's voice range and returns its id. Requires
// an existing message, room in the voice table, and contiguous samples per pair.
// Sound quality 2 keeps only the first sample. Both radio and local-VO paths use
// the radio root; empty samples retain their slots.
int VoiceMessages::addRadioVoice(const std::string& voice, const std::string& radioSample,
                                 const std::string& text, const std::string& localVOSample,
                                 int voFlags)
{
    if (m_voices.size() > 7 || m_messages.empty())
        return -1;

    std::map<std::string, int>::iterator v = m_voices.find(voice);
    if (v == m_voices.end())
    {
        const int voiceIndex = static_cast<int>(m_voices.size());     // the count before the insert
        m_voices[voice] = voiceIndex;
        v = m_voices.find(voice);
    }

    const int speechId = static_cast<int>(m_speechTexts.size());
    SpeechRange& cell = m_speech[messageVoiceIndex(static_cast<int>(m_messages.size()) - 1,
                                                   v->second)];       // lea ebx, [this + idx*4]; +84h
    if (cell.first < 0)                                               // cmp word ptr [ebx+84h], 0; js
    {
        cell.first = static_cast<short>(speechId);
        cell.count = 0;
    }
    else
    {
        if (g_bfSound->engine()->getQualityLevel() == 2)
            return -1;
        if (speechId != cell.first + cell.count)
            return -1;
    }

    for (int team = 0; team < 2; ++team)
    {
        if (!radioSample.empty())
            m_radioSamples[team].push_back(m_radioPath[team] + radioSample);
        else
            m_radioSamples[team].push_back(std::string());

        if (!localVOSample.empty())
            m_localVO[team].push_back(std::make_pair(m_radioPath[team] + localVOSample, voFlags));
        else
            m_localVO[team].push_back(std::make_pair(std::string(), 1));
    }

    m_speechTexts.push_back(text);
    ++cell.count;                                                     // movzx / inc / mov [edx+2], ax
    return speechId;
}

// addRadioFilter - ELF 0x8121EB0, 533 B. Index = the current sample count; the name is inserted if
// absent and its value stored unconditionally (a repeated name is re-pointed at the new sample);
// the sample path is stored exactly as given - VoiceMessages.con passes "common/sound/..." in full.
int VoiceMessages::addRadioFilter(const std::string& name, const std::string& sample)
{
    const int index = static_cast<int>(m_filterSamples.size());       // dwords 27/28
    m_radioFilters[name] = index;                                     // the tree at +0x30
    m_filterSamples.push_back(sample);                                // _M_insert_aux(this + 108)
    return index;
}

// addHelpMessage - ELF 0x81220D0, 846 B. The key is lowercased (dice::hfe::getLowerCase); the
// sample is rooted at m_voPath, or stored empty when empty. Same insert-or-repoint as the others.
int VoiceMessages::addHelpMessage(const std::string& name, const std::string& sample)
{
    const int index = static_cast<int>(m_helpSamples.size());         // dwords 30/31
    m_helpMessages[getLowerCase(name)] = index;                       // the tree at +0x3C
    if (!sample.empty())
        m_helpSamples.push_back(m_voPath + sample);                   // operator+(this + 8, a3)
    else
        m_helpSamples.push_back(std::string());
    return index;
}

// [CHOSEN, not recovered] Battlefield 2142 has the command (BF2142.exe 0x4D83E0), Battlefield 2 does
// not. The gesture is kept by message id, so every voice and variant of the message shares it.
void VoiceMessages::addEmoteTrigger(const std::string& emote)
{
    if (m_messages.empty())
    {
        logEmote("addEmoteTrigger %s ignored: no message yet", emote.c_str());
        return;
    }
    const int message = static_cast<int>(m_messages.size()) - 1;
    m_emotes[message] = emote;

    const char* name = "?";
    for (std::map<std::string, int>::const_iterator it = m_messages.begin(); it != m_messages.end(); ++it)
        if (it->second == message)
            name = it->first.c_str();
    logEmote("message %d %s: gesture %s", message, name, emote.c_str());
}

// [CHOSEN, not recovered] See the header.
void VoiceMessages::playEmote(int message, world::IObject* soldier, int playerId)
{
    const std::map<int, std::string>::const_iterator emote = m_emotes.find(message);
    if (emote == m_emotes.end())
        return;
    const char* const refusal = iobjectToSoldier(soldier)->playEmote(emote->second);
    logEmote("player %d, message %d, gesture %s: %s", playerId, message, emote->second.c_str(),
             refusal ? refusal : "played");
}

// Builds radio, filter, local-voice and help sounds from the collected samples.
// Local voice is skipped at quality level 2. Empty names become null except in the filter list.
// Radio/local sounds borrow their volume evaluators; help uses its own volume group.
// Clears consumed sample lists and returns true.
bool VoiceMessages::finalize(ISoundEngine* engine)
{
#if !DEDICATED
    m_mix->index(m_messages);
#endif
    std::vector<const char*> names;
    names.reserve(m_radioSamples[0].size());

    // 1. the radio filter
    for (unsigned int i = 0; i < m_filterSamples.size(); ++i)
        names.push_back(m_filterSamples[i].c_str());
    {
        ISoundTemplate* t = engine->createTemplate();                         // ISoundEngine +0x10
        t->setLoopCount(1);                                                   // +0x18
        t->setIs3dSound(false);                                               // +0x68
#if !DEDICATED
        t->setVolumeGroup(2); // [CHOSEN, not recovered] #15. Filter follows game voices.
#endif
        t->setFilenames(names.empty() ? 0 : &names[0], static_cast<int>(names.size()));   // +0x10
        t->setReverbLevel(0.0f);                                              // +0x78
        t->setGlobalEffectLevel(1.0f);                                        // +0xB0
        m_filterSound = t->createSound();                                     // +0xD0 -> dword 2081
        m_filterSound->setVolumeEvaluator(&m_volumeEvaluator, &m_radioVolume);   // ISound +0x44
        t->setIsUsed();                                                       // +0xB8
        t->release();                                                         // +0x04
    }

    // 2. the radio voices, per team
    for (int team = 0; team < 2; ++team)
    {
        names.clear();
        for (unsigned int i = 0; i < m_radioSamples[team].size(); ++i)
        {
            const std::string& s = m_radioSamples[team][i];
            names.push_back(s.empty() ? 0 : s.c_str());
        }
        ISoundTemplate* t = engine->createTemplate();
        t->setLoopCount(1);
        t->setIs3dSound(false);
#if !DEDICATED
        t->setVolumeGroup(2); // Radio speech. The mod's own m_radioVolume still applies.
#endif
        t->setFilenames(names.empty() ? 0 : &names[0], static_cast<int>(names.size()));
        t->setReverbLevel(0.0f);
        t->setIsUsed();                                                       // before the effect level
        t->setGlobalEffectLevel(1.0f);
        m_radioSound[team] = t->createSound();                                // dwords 2082/2083
        m_radioSound[team]->setVolumeEvaluator(&m_volumeEvaluator, &m_radioVolume);
        t->release();
    }

    // 3. the local (3D) voice-overs, per team - skipped at quality level 2
    if (g_bfSound->engine()->getQualityLevel() != 2)                          //  +0x28, +0x0C
    {
        for (int team = 0; team < 2; ++team)
        {
            names.clear();
            for (unsigned int i = 0; i < m_localVO[team].size(); ++i)
            {
                const std::string& s = m_localVO[team][i].first;
                names.push_back(s.empty() ? 0 : s.c_str());
            }
            ISoundTemplate* t = engine->createTemplate();
            t->setLoopCount(1);
            t->setIs3dSound(true);
#if !DEDICATED
            t->setVolumeGroup(2); // The local take of the same call uses m_voVolume.
#endif
            t->setFilenames(names.empty() ? 0 : &names[0], static_cast<int>(names.size()));
            t->setReverbLevel(1.0f);
            t->setGlobalEffectLevel(1.0f);
            t->setMinDistance(3.0f);                                          // +0x58
            t->setStopType(0);                                                // +0x70
            t->setIsUsed();
            for (int k = 0; k < 2; ++k)                                       // dwords 2091 + 2*team + k
            {
                m_localVOSound[team][k] = t->createSound();
                m_localVOSound[team][k]->setVolumeEvaluator(&m_volumeEvaluator, &m_voVolume);
            }
            t->release();
        }
    }

    // 4. the help voice-overs
    names.clear();
    for (unsigned int i = 0; i < m_helpSamples.size(); ++i)
    {
        const std::string& s = m_helpSamples[i];
        names.push_back(s.empty() ? 0 : s.c_str());
    }
    {
        ISoundTemplate* t = engine->createTemplate();
        t->setLoopCount(1);
        t->setIs3dSound(false);
        t->setFilenames(names.empty() ? 0 : &names[0], static_cast<int>(names.size()));
        t->setReverbLevel(0.0f);
        t->setGlobalEffectLevel(0.0f);
        t->setStopType(0);
        t->setVolumeGroup(2);                                                 // +0x48
        t->setIsUsed();
        m_helpSound = t->createSound();                                       // dword 2084
        t->release();
    }

    // the sample lists are consumed
    m_radioSamples[0].clear();
    m_radioSamples[1].clear();
    m_filterSamples.clear();
    m_helpSamples.clear();
    return true;
}

// namesToIds - ELF 0x8122B40, 283 B / PE 0x46FF10. Three independent lookups, each only when its
// out-pointer is given: -1 for a miss; the filter additionally answers -2 for an empty name
// without looking. True when nothing requested is -1 (so a -2 filter still passes).
bool VoiceMessages::namesToIds(int* messageId, int* voiceId, int* filterId,
                               const std::string& message, const std::string& voice,
                               const std::string& filter)
{
    if (messageId)
    {
        std::map<std::string, int>::iterator it = m_messages.find(message);
        *messageId = (it == m_messages.end()) ? -1 : it->second;
    }
    if (voiceId)
    {
        std::map<std::string, int>::iterator it = m_voices.find(voice);
        *voiceId = (it == m_voices.end()) ? -1 : it->second;
    }
    if (filterId)
    {
        if (!filter.empty())
        {
            std::map<std::string, int>::iterator it = m_radioFilters.find(filter);
            *filterId = (it == m_radioFilters.end()) ? -1 : it->second;
        }
        else
        {
            *filterId = -2;
        }
    }
    return (!messageId || *messageId != -1)
        && (!voiceId   || *voiceId   != -1)
        && (!filterId  || *filterId  != -1);
}

// getDefaultFilter - ELF 0x8122C60, 26 B: `2 * (filters.count != 0) - 2` - 0 once any filter is
// registered, -2 before (the same "no filter" value namesToIds answers for an empty name).
int VoiceMessages::getDefaultFilter() const
{
    return m_radioFilters.empty() ? -2 : 0;
}

// Selects and plays a speech sample, looping any requested filter to cover it.
// Preserve the truncation-plus-one loop count. The name overload returns -1
// without playing if any name is unknown.
int VoiceMessages::playRadioMessage(int team, int message, int voice, int filter)
{
    return playRadioMessage(team, message, voice, filter, radio_mix::Source());
}

int VoiceMessages::playRadioMessage(int team, int message, int voice, int filter, radio_mix::Source src)
{
    const int teamIndex = teamToIndex(team);
    if (teamIndex < 0)
        return -1;

    const int speechId = getSpeechId(message, voice);
    if (speechId < 0) return -1;
    ISound* speech = m_radioSound[teamIndex];
    ISound* noise = m_filterSound;
    if (!speech) return -1;
    if (!noise) filter = -2;
#if !DEDICATED
    const int route = m_mix->route(m_messages, message, src);
    if (RadioState::silent(route)) return speechId;
    speech = m_mix->select(route, teamIndex, speech, &m_radioVolume);
    if (filter >= 0) noise = m_mix->select(route, 2, noise, &m_radioVolume);
#endif
    if (speech->playSample(speechId, 1) && filter >= 0)
    {
        const float* const radioInfo =
            static_cast<const float*>(speech->getSampleInfo(speechId));
        const float* const filterInfo =
            static_cast<const float*>(noise->getSampleInfo(filter));
        if (!radioInfo || !filterInfo)
            return -1;

        int loopCount = 1;
        if (filterInfo[1] > 0.0f)
        {
            loopCount = static_cast<int>((radioInfo[1] - filterInfo[0]) / filterInfo[1]) + 1;
            if (loopCount <= 0)
                loopCount = 1;
        }
        noise->playSample(filter, loopCount);
    }
    return speechId;
}

int VoiceMessages::playRadioMessage(int team, const std::string& message,
                                    const std::string& voice, const std::string& filter)
{
    int messageId;
    int voiceId;
    int filterId;
    if (!namesToIds(&messageId, &voiceId, &filterId, message, voice, filter))
        return -1;
    return playRadioMessage(team, messageId, voiceId, filterId);
}

// BF2.exe 0x4F8110; dedicated PE 0x4701A0; ELF 0x81230B0. Shared help playback:
// resolve the lower-case key, then stop/start only when the volume exceeds 0.05.
int VoiceMessages::playHelpMessage(const std::string& key)
{
    const auto message = m_helpMessages.find(getLowerCase(key));
    if (message == m_helpMessages.end())
        return -1;
    const int id = message->second;
    ISoundTemplate* soundTemplate = m_helpSound->getTemplate();
    if (g_bfSound->getVolumeForGroup(soundTemplate->getVolumeGroup()) > 0.05f)
    {
        m_helpSound->stop();
        m_helpSound->playSample(id, 1);
    }
    return id;
}

// Returns speech text, or an empty string for an out-of-range ID.
std::string VoiceMessages::getSpeech(int speechId)
{
    if (speechId >= 0 && static_cast<unsigned int>(speechId) < m_speechTexts.size())
        return m_speechTexts[speechId];
    return std::string();
}

int VoiceMessages::getSpeechId(int message, int voice)
{
    if (static_cast<unsigned>(message) >= 256 || static_cast<unsigned>(voice) >= 8) return -1;
    const SpeechRange& cell = m_speech[messageVoiceIndex(message, voice)];
    if (cell.first < 0 || cell.count <= 0)
        return -1;
    if (cell.count > 1)
        return cell.first + bf2crt::rand() % cell.count;
    return cell.first;
}

int VoiceMessages::messageVoiceIndex(int message, int voice)
{
    return voice | (8 * message);
}

int VoiceMessages::teamToIndex(int team)
{
    if (static_cast<unsigned int>(team - 1) < 2)
        return team - 1;
    return -1;
}

// Plays nearby soldier speech, returning negative when the caller should fall back to radio.
// Requires a soldier on team 1 or 2. Flags come from the first team's list and control
// team/range restrictions; NaN distance does not reject playback. A voice slot may evict a farther speaker.
int VoiceMessages::playSoldierVO(int team, int message, int voice, const Vec3& listener,
                                 world::Soldier* soldier)
{
    return playSoldierVO(team, message, voice, listener, soldier, radio_mix::Source());
}

int VoiceMessages::playSoldierVO(int team, int message, int voice, const Vec3& listener,
                                 world::Soldier* soldier, radio_mix::Source src)
{
    const int speechId = getSpeechId(message, voice);
    if (speechId < 0)
        return -1;

    const int teamIndex = teamToIndex(soldier->getTeam());                // Soldier +0x1F0
    if (teamIndex < 0 || !m_localVOSound[teamIndex][0]) return -1;
    int fileCount = 0;
    const char** const files =
        m_localVOSound[teamIndex][0]->getTemplate()->getFilenames(&fileCount);   // +0x70, +0x14
    if (!files || speechId >= fileCount || static_cast<std::size_t>(speechId) >= m_localVO[0].size())
        return -1;
    if (!files[speechId])
        return -1;

    const int flags = m_localVO[0][speechId].second;
    if (!(flags & 1) && soldier->getTeam() != team)                        // Soldier +0x1F0 again
        return -1;
    if (!(flags & 2))
    {
        const Vec3& position = soldier->getAbsolutePosition();            // +0x6C
        const float dx = position.x - listener.x;
        const float dy = position.y - listener.y;
        const float dz = position.z - listener.z;
        if (std::sqrt(dz * dz + (dy * dy + dx * dx)) > m_voRange)          // +0x20C4
            return -1;
    }

#if !DEDICATED
    // A muted report must not stop another speaker. A refused slot falls back to radio,
    // so probe without consuming the window until the local take actually wins.
    if (RadioState::silent(m_mix->route(m_messages, message, src, false))) {
        m_mix->route(m_messages, message, src);
        return speechId;
    }
#endif
    soldier->say(0, 0);
    const int slot = getFreeVOSoundIndex(listener, soldier);
    if (slot < 0)
        return -1;
    m_voSpeaker[slot] = soldier->getWeakPtr();                             // +0x1C, by value
#if !DEDICATED
    const int route = m_mix->route(m_messages, message, src);
    ISoundEvaluator* gain = &m_volumeEvaluator;
    if (route >= 0) gain = &m_mix->gains[route];
    m_localVOSound[teamIndex][slot]->setVolumeEvaluator(gain, &m_voVolume);
#endif
    soldier->say(m_localVOSound[teamIndex][slot], speechId);
    return speechId;
}

// Selects one of two voice slots. Reclaims silent/dead speakers first; otherwise
// evicts only a speaker farther from the listener than the requester. Ties return
// 1. Both team sounds are tested, and eviction does not stop them immediately.
// BF2.exe 0x004F7820.
int VoiceMessages::getFreeVOSoundIndex(const Vec3& listener, world::Soldier* soldier)
{
    for (int slot = 0; slot <= 1; ++slot)
    {
        bool playing = false;
        for (int team = 0; team <= 1; ++team)
            playing |= m_localVOSound[team][slot]->isPlaying();          // +0x38
        if (!playing)
            m_voSpeaker[slot] = WeakPtr<world::IObject>();
    }

    for (int slot = 0; slot <= 1; ++slot)
    {
        if (!m_voSpeaker[slot].get())
        {
            for (int team = 0; team <= 1; ++team)
                m_localVOSound[team][slot]->stop();                       // +0x30
            return slot;
        }
    }

    float farthest = -1.0f;                                               // flt_888B590
    int farthestSlot = -1;
    for (int slot = 0; slot <= 1; ++slot)
    {
        const Vec3& position =
            iobjectToSoldier(m_voSpeaker[slot].get())->getAbsolutePosition();   // +0x6C
        const float dx = position.x - listener.x;
        const float dy = position.y - listener.y;
        const float dz = position.z - listener.z;
        const float distanceSq = dz * dz + (dy * dy + dx * dx);
        if (distanceSq > farthest)
        {
            farthest = distanceSq;
            farthestSlot = slot;
        }
    }

    const Vec3& position = soldier->getAbsolutePosition();                // +0x6C
    const float dx = listener.x - position.x;
    const float dy = listener.y - position.y;
    const float dz = listener.z - position.z;
    const float distanceSq = dz * dz + (dy * dy + dx * dx);
    if (!(farthest > distanceSq))
        return -1;

    iobjectToSoldier(m_voSpeaker[farthestSlot].get())->say(0, 0);
    m_voSpeaker[farthestSlot] = WeakPtr<world::IObject>();
    return farthestSlot;
}

} // namespace hfe
} // namespace dice
