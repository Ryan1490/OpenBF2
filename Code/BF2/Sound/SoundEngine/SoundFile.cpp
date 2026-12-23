
// BF2Audio.dll only. Without BF2_IMAGE_BF2AUDIO this file compiles to nothing: the recursive
// sweeps that build BF2.exe and bf2_w32ded.exe (CMake's bf2_client_objects glob, build.cmd's
// all-TU census) must not carry the DLL's engine: its DllMain, its two exports and its own null
// Sound/SoundTemplate pair would collide with the host's, which loads this image at run time.
// Same convention as
// Code/BF2/RendDX9/BF2Render.cpp's BF2_IMAGE_RENDDX9 guard. Build with Code\Build\bf2audio.cmd.
#if defined(BF2_IMAGE_BF2AUDIO)
#include "SoundFile.h"
#include "../../Platform/X87Compat.h"
#include "OpenALSample.h"
#include "BfSoundEngine.h"
#include "SoundMix.h"
#include "SoundTrace.h"

#include "../../../RendDX9Abi/BfMemory.h"

#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {

namespace {
const char* const kFile = "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\Sound\\SoundEngine\\SoundFile.cpp";
const char* const kVendor = "Xiph.Org libVorbis I 20030909";

// BF2Audio.dll 0x1001AF30. [INFERRED] Helper name; copies every factor-th mono frame.
void downsampleMono(short* output, const short* input, int count, int factor)
{
    short* end = output + count;
    while (output < end)
    {
        *output++ = *input;
        input += factor;
    }
}

// BF2Audio.dll 0x1001AF70. [INFERRED] Helper name; keeps the left channel of each selected frame.
void downsampleStereo(short* output, const short* input, int count, int factor)
{
    short* end = output + count;
    while (output < end)
    {
        *output++ = *input;
        input += factor * 2;
    }
}
}

int g_loadedSampleBytes = 0;    // ds:10048E38
int g_alBufferCount     = 0;    // ds:10048E3C
int g_streamedBytes     = 0;    // ds:10048E40
int g_loadedFileCount   = 0;    // ds:10048E44

const int g_qualityRates[4] = { 44100, 22050, 11025, 0 };

const char* ovErrorString(int code)
{
    switch (code)
    {
    case -138: return "OV_ENOSEEK";
    case -137: return "OV_EBADLINK";
    case -136: return "OV_EBADPACKET";
    case -135: return "OV_ENOTAUDIO";
    case -134: return "OV_EVERSION";
    case -133: return "OV_EBADHEADER";
    case -132: return "OV_ENOTVORBIS";
    case -131: return "OV_EINVAL";
    case -130: return "OV_EIMPL";
    case -129: return "OV_EFAULT";
    case -128: return "OV_EREAD";
    case -3:   return "OV_HOLE";
    case -2:   return "OV_EOF";
    case -1:   return "OV_FALSE";
    default:   return "unknown";
    }
}

// BF2Audio.dll 0x1001AA10.
SoundFile::SoundFile(const std::string& name)
    : m_oggLoopInfo(0), m_failCount(0), m_name(name), m_loaded(false), m_refCount(0), m_usageCount(0),
      m_type(0), m_numSamples(0), m_blockAlign(0), m_loopStart(0), m_loopEnd(-1), m_loadedBytes(0),
      m_bufferIntro(0), m_bufferLoop(0), m_bufferOutro(0), m_qualityMask(0), m_flags2(0),
      m_category(soundmix::classify(name)), m_roles(0), m_plainNoted(false), m_loopUser(false), m_bufferSub(0),
      m_subRate(0), m_pcmDecoder(0), m_pcmWhole(false), m_pcmUsed(0)
{
    m_format.formatTag = 0; m_format.data = 0; m_format.dataBytes = 0; m_format.samplesPerSecond = 0;
    m_format.bitsPerSample = 0; m_format.channels = 0; m_format.numSamples = 0; m_format.blockAlign = 0;
    m_format.reserved = 0;
    m_sampleInfo.introSeconds = 0.0f; m_sampleInfo.loopSeconds = 0.0f; m_sampleInfo.outroSeconds = 0.0f;
}

// BF2Audio.dll 0x1001ACE0 (non-deleting destructor).
SoundFile::~SoundFile()
{
    unload();
}

int SoundFile::addRef()
{
    return ++m_refCount;
}

int SoundFile::release()
{
    const int r = --m_refCount;
    if (r <= 0)
    {
        delete this;
        return 0;
    }
    if (r == 1)
        m_usageCount = 0;
    return r;
}

// "used" is either a usage count or a reference beyond the engine's own.
// BF2Audio.dll 0x1001A440; retail selects the reference-count arm for NaN too.
bool SoundFile::isUsed() const
{
    if (!bf2x87::greater(bf2x87::wide(g_soundProperties->get(SoundProperties::SoundfileUseUsageRefcount)),
                         bf2x87::wide(0.0f)))
        return m_refCount > 1;
    return m_usageCount > 0;
}

// BF2Audio.dll 0x1001A9A0.
bool SoundFile::isWantedAtQuality() const
{
    return (m_qualityMask & (1u << g_soundEngineInstance->getQualityLevel())) != 0;
}

// at least five characters, and the last three match `ext` case-insensitively.
// BF2Audio.dll 0x1001A100; retail sign-extends the character passed to tolower.
bool SoundFile::extensionIs(const char* ext) const
{
    const unsigned int n = (unsigned int) m_name.size();
    if (n < 5)
        return false;
    for (unsigned int i = 0; i < 3; ++i)
        if (ext[i] != std::tolower((unsigned char) m_name[n - 3 + i]))
            return false;
    return true;
}

// BF2Audio.dll 0x1001A9D0.
SoundFile::MemoryFile* SoundFile::createMemoryFile() const
{
    MemoryFile* m = new MemoryFile;
    std::memset(m, 0, sizeof(MemoryFile));
    m->data     = m_format.data;
    m->size     = m_format.dataBytes;
    m->position = 0;
    return m;
}

void SoundFile::destroyMemoryFile(OggVorbis_File* vf)
{
    delete (MemoryFile*) vf;
}

// See the header: quality wanted, used, not yet loaded, then by extension.
// A file whose loop block is shorter than half a second behind a non-zero intro is refused
// with an error and left unloaded - and since that path returns before the fail counter moves,
// the error repeats on every attempt.
bool SoundFile::load(int sampleRate, int bits)
{
    (void) sampleRate; (void) bits;
    bool result = false;
    if (!read(&result))
        return result;
    shape();
    return finish();
}

bool SoundFile::read(bool* result)
{
    *result = false;
    if (!g_soundEngineInstance->isInitialized())
        return false;
    const int quality = g_soundEngineInstance->getQualityLevel();
    if (!((1u << quality) & m_qualityMask))
    {
        m_failCount = 0;
        *result = quality != 0;
        return false;
    }
    const bool unused = g_soundProperties->get(SoundProperties::SoundfileUseUsageRefcount) <= 0.0f
                      ? m_refCount <= 1 : m_usageCount <= 0;
    if (unused || m_loaded)
    {
        m_failCount = 0;
        *result = !unused;
        return false;
    }
    int loopStart = 0;
    int loopEnd   = 0;
    bool ok;
    if (extensionIs("wav"))
        ok = loadWav(&loopStart, &loopEnd);
    else if (extensionIs("ogg"))
        ok = loadOgg(&loopStart, &loopEnd);
    else
        ok = false;
    if (!ok)
    {
        if (!m_failCount)
        {
            ok = m_name != "";
            if (ok)
            {
                g_soundTrace->error(sndFormat("Failed to open/parse %s.", m_name.c_str()), kFile, 316);
                ++m_failCount;
            }
        }
        *result = ok;
        return false;
    }
    m_blockAlign = m_format.blockAlign;
    m_numSamples = m_format.numSamples;
    m_loopStart  = loopStart;
    m_loopEnd    = loopEnd;
    int end = loopEnd;
    if (end < 0)
        end = m_numSamples;
    const float rate = (float) (unsigned int) m_format.samplesPerSecond;
    m_sampleInfo.introSeconds = (float) loopStart / rate;
    m_sampleInfo.loopSeconds  = (float) (end - loopStart) / rate;
    m_sampleInfo.outroSeconds = (float) (m_numSamples - end) / rate;
    if (m_sampleInfo.introSeconds > 0.0f && m_sampleInfo.loopSeconds < 0.5f)
    {
        g_soundTrace->warning(sndFormat("%s has a loop-block which is shorter than %f seconds. This is not allowed if the sample has a start-block (i.e. the first loop-point is > 0).",
                                      m_name.c_str(), 0.5),
                            kFile, 353);
        return false;
    }
    return true;
}

bool SoundFile::finish()
{
    ++g_loadedFileCount;
    const bool ok = upload();
    if (ok)
        m_loaded = true;
    m_failCount = 0;
    return ok;
}

// Parse the RIFF, then decimate to the quality's rate when the file is faster:
// mono keeps every `factor`-th frame; stereo keeps the left channel of every `factor`-th frame,
// so a decimated stereo file comes out mono. 16-bit is assumed throughout.
// BF2Audio.dll 0x1001ABC0; retail also takes a filename argument, supplied here from m_name.
bool SoundFile::loadWav(int* loopStart, int* loopEnd)
{
    m_type = 1;
    const bool ok = parseWavFile(m_name, &m_format, loopStart, loopEnd);
    int targetRate = g_qualityRates[g_soundEngineInstance->getQualityLevel()];
    if (targetRate < 22050 && (m_flags2 & 1))
        targetRate = 22050;
    if (!ok)
        return ok;
    const unsigned int rate = (unsigned int) m_format.samplesPerSecond;
    if (rate <= (unsigned int) targetRate)
        return ok;
    const int factor = (int) (rate / (unsigned int) targetRate);
#if !defined(_WIN32)
    if (std::getenv("BF2_SOUND_TRACE"))                                // [TEMP] BF2_SOUND_TRACE
        std::fprintf(stderr, "[SND] load %s: %d Hz x%d -> %d Hz mono (factor %d, quality %d)\n", m_name.c_str(),
                     m_format.samplesPerSecond, m_format.channels, targetRate, factor,
                     g_soundEngineInstance->getQualityLevel());
#endif
    if (loopStart) *loopStart /= factor;
    if (loopEnd)   *loopEnd   /= factor;
    const int newSamples = (int) ((unsigned int) m_format.numSamples / (unsigned int) factor);
    short* out = (short*) renddx9abi::engineAlloc(2 * newSamples);
    const short* in = (const short*) m_format.data;
    if (m_format.channels == 1)
    {
        for (int i = 0; i < newSamples; ++i)
            out[i] = in[i * factor];
    }
    else if (m_format.channels == 2)
    {
        for (int i = 0; i < newSamples; ++i)
            out[i] = in[i * 2 * factor];
    }
    renddx9abi::engineFree(m_format.data);
    m_format.numSamples       = newSamples;
    m_format.dataBytes        = 2 * newSamples;
    m_format.data             = (char*) out;
    m_format.channels         = 1;
    m_format.samplesPerSecond = targetRate;
    m_format.blockAlign       = 2;
    return ok;
}

namespace {
// the memory-file callbacks (off_1003F370).
// BF2Audio.dll 0x1001A160.
size_t oggRead(void* dst, size_t size, size_t count, void* source)
{
    SoundFile::MemoryFile* m = (SoundFile::MemoryFile*) source;
    unsigned int bytes = (unsigned int) (size * count);
    if (m->position >= m->size)
        return 0;
    if ((int) (m->position + bytes) >= m->size)
        bytes = (unsigned int) (m->size - m->position);
    std::memcpy(dst, m->data + m->position, bytes);
    m->position += (int) bytes;
    return bytes;
}
// BF2Audio.dll 0x1001A1C0.
int oggSeek(void* source, ogg_int64_t offset, int whence)
{
    SoundFile::MemoryFile* m = (SoundFile::MemoryFile*) source;
    const int off = (int) offset;
    if (whence == 0) { if (m->size < off) return -1; m->position = off; return 0; }
    if (whence == 1) { if (m->size < m->position + off) return -1; m->position += off; return 0; }
    if (whence == 2) { m->position = m->size - off; return 0; }
    return 0;
}
// BF2Audio.dll 0x1001A220.
int  oggClose(void* source) { ((SoundFile::MemoryFile*) source)->position = 0; return 0; }
// BF2Audio.dll 0x1001A240.
long oggTell(void* source)  { return ((SoundFile::MemoryFile*) source)->position; }
}

// Read the whole file into memory, open it once to validate the vendor and
// read the stream parameters, close the decoder again; the bytes stay for the streaming samples.
// The vendor-mismatch and no-comment paths leave the temporary decoder unclosed, as shipped.
bool SoundFile::loadOgg(int* loopStart, int* loopEnd)
{
    bool  ok   = false;
    char* data = 0;
    void* handle = g_soundFileIO->open(m_name.c_str());
    if (handle)
    {
        const int size = g_soundFileIO->seek(handle, 0, 2);
        g_soundFileIO->seek(handle, 0, 0);
        if (size)
        {
            data = (char*) renddx9abi::engineAlloc(size);
            if (g_soundFileIO->read(handle, data, size) == size)
            {
                MemoryFile mem;
                std::memset(&mem, 0, sizeof(mem));
                mem.data = data; mem.size = size; mem.position = 0;
                ov_callbacks callbacks = { oggRead, oggSeek, oggClose, oggTell };
                const int err = ov_open_callbacks(&mem, &mem.vf, 0, 0, callbacks);
                if (err)
                {
                    g_soundTrace->warning(sndFormat("Failed to open vorbis file: %s", ovErrorString(err)), kFile, 462);
                }
                else
                {
                    vorbis_comment* comment = ov_comment(&mem.vf, -1);
                    if (comment)
                    {
                        if (!std::strcmp(comment->vendor, kVendor))
                        {
                            vorbis_info* info = ov_info(&mem.vf, -1);
                            m_format.formatTag        = 0;
                            m_format.samplesPerSecond = (int) info->rate;
                            m_format.bitsPerSample    = 16;
                            m_format.data             = data;
                            m_format.channels         = info->channels;
                            m_format.dataBytes        = size;
                            m_format.blockAlign       = 16 * info->channels / 8;
                            m_format.numSamples       = (int) ov_pcm_total(&mem.vf, -1);
                            m_format.reserved         = 0;
                            data = 0;
                            ov_clear(&mem.vf);
                            *loopStart = 0;
                            *loopEnd   = m_format.numSamples;
                            m_type = 2;
                            g_streamedBytes += m_format.dataBytes;
                            ok = true;
                        }
                        else
                        {
                            g_soundTrace->error(sndFormat("Invalid ogg-file vendor: %s for file %s. Must be: %s",
                                                          comment->vendor, m_name.c_str(), kVendor), kFile, 478);
                        }
                    }
                    else
                    {
                        g_soundTrace->warning(sndFormat("Failed to get vorbis file comment: %s", ovErrorString(0)), kFile, 469);
                    }
                }
            }
        }
    }
    renddx9abi::engineFree(data);
    if (handle)
        g_soundFileIO->close(handle);
    return ok;
}

void SoundFile::shape()
{
    if (m_type == 2)
    {
        // The low layer of a streamed explosion: decode its first second once.
        if (plays(soundmix::Explosion) && soundmix::bass(soundmix::Explosion) > 0.0f)
        {
            MemoryFile* mem = createMemoryFile();
            ov_callbacks callbacks = { oggRead, oggSeek, oggClose, oggTell };
            if (ov_open_callbacks(mem, &mem->vf, 0, 0, callbacks) == 0)
            {
                const int channels = m_format.channels;
                const int wanted   = (int) (m_format.samplesPerSecond * 1.1f);
                std::vector<short> pcm((size_t) (wanted * channels));
                int got = 0, bitstream = 0;
                const int bytes = (int) (pcm.size() * sizeof(short));
                while (got < bytes)
                {
                    const long r = ov_read(&mem->vf, reinterpret_cast<char*>(&pcm[0]) + got, bytes - got,
                                           0, 2, 1, &bitstream);
                    if (r <= 0)
                        break;
                    got += (int) r;
                }
                ov_clear(&mem->vf);
                buildSubLayer(&pcm[0], got / (2 * channels));
            }
            destroyMemoryFile(&mem->vf);
        }
        return;
    }
    // The low end of the heavy categories. A recording made to be heard from far away keeps its own, as
    // for the explosions' low layer (buildSubLayer).
    const int   bpf  = m_blockAlign;
    const int   rate = m_format.samplesPerSecond;
    char* const data = m_format.data;
    if (bpf != 2 && bpf != 4)
        return;
    float bass = 0.0f;
    std::string lower = m_name;
    for (std::string::size_type i = 0; i < lower.size(); ++i)
        lower[i] = (char) std::tolower((unsigned char) lower[i]);
    const bool distant = soundmix::has(lower, "distant") || soundmix::has(lower, "_far");
    for (int c = 0; c < soundmix::CategoryCount && !distant; ++c)
        if (c != soundmix::Explosion && plays(c) && soundmix::bass(c) > bass)
            bass = soundmix::bass(c);
    if (bass > 0.0f)
    {
        const int  loopEnd = bpf * m_loopEnd;
        const bool whole   = m_loopStart == 0 && m_loopUser;
        const int  first   = whole ? m_loopEnd : m_format.dataBytes / bpf;
        soundmix::addBass(reinterpret_cast<short*>(data), first, bpf / 2, rate, bass, whole);
        if (whole && loopEnd < m_format.dataBytes)
            soundmix::addBass(reinterpret_cast<short*>(data + loopEnd), (m_format.dataBytes - loopEnd) / bpf,
                              bpf / 2, rate, bass, false);
    }
    if (plays(soundmix::Explosion) && soundmix::bass(soundmix::Explosion) > 0.0f)
        buildSubLayer(reinterpret_cast<const short*>(data), m_format.numSamples);
}

// A streaming file has nothing to upload. Otherwise the loop block always gets
// a buffer; the intro and outro blocks get theirs unless the quality level is LOW and the file has
// an intro, in which case only a file whose loop runs to the end keeps them (the intro/outro of a
// three-block file are dropped at low quality). The PCM is freed once OpenAL has it.
// [CHOSEN, not recovered] #16. Upload and teardown run on the audio owner.
// Bound the entire onset cache, even on maps with thousands of sound files.
static unsigned s_returnFrames=0;
bool SoundFile::upload()
{
    if (m_type == 2)
    {
        uploadSubLayer();
        return true;
    }
    const int   rate     = m_format.samplesPerSecond;
    char* const data     = m_format.data;
    const int   bpf      = m_blockAlign;
    const int   introEnd = bpf * m_loopStart;
    const int   loopEnd  = bpf * m_loopEnd;
    bool splitAll = true;
    if (g_soundEngineInstance->getQualityLevel() == 2 && introEnd > 0)
        splitAll = loopEnd == m_format.dataBytes;
    genBuffersAutomatic(1, &m_bufferLoop);
    ++g_alBufferCount;
    if (splitAll)
    {
        if (introEnd > 0)
        {
            genBuffersAutomatic(1, &m_bufferIntro);
            ++g_alBufferCount;
        }
        if (loopEnd != m_format.dataBytes)
        {
            genBuffersAutomatic(1, &m_bufferOutro);
            ++g_alBufferCount;
        }
    }
    m_loadedBytes = 0;
    const ALenum format = (bpf == 2) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
    if (m_bufferIntro)
    {
        al_BufferData(m_bufferIntro, format, data, introEnd, rate);
        if (!checkOpenALError(m_name.c_str()))
            return false;
        m_loadedBytes += introEnd;
    }
    if (m_bufferLoop)
    {
        al_BufferData(m_bufferLoop, format, data + introEnd, loopEnd - introEnd, rate);
        if (!checkOpenALError(m_name.c_str()))
            return false;
        m_loadedBytes += loopEnd - introEnd;
    }
    if (m_bufferOutro)
    {
        const int outroBytes = m_format.dataBytes - loopEnd;
        al_BufferData(m_bufferOutro, format, data + loopEnd, outroBytes, rate);
        if (!checkOpenALError(m_name.c_str()))
            return false;
        m_loadedBytes += outroBytes;
    }
    g_loadedSampleBytes += m_loadedBytes;
    if (soundmix::enabled(soundmix::Reflections) && bpf==2 && data && m_format.channels==1 &&
        rate>=8000 && rate<=48000 && m_loopStart==0 && !m_loopUser && m_returnPcm.empty() &&
        m_format.dataBytes>=rate/2 && m_format.dataBytes<=6*rate &&
        (plays(soundmix::Explosion) || plays(soundmix::Cannon) || plays(soundmix::Heavy) || plays(soundmix::Weapon))) {
        const unsigned frames=unsigned(rate/20);
        if (s_returnFrames+frames<=384000) {
            m_returnPcm.resize(frames);
            s_returnFrames+=frames;
            acoustics::soften(reinterpret_cast<const short*>(data),m_returnPcm.data(),int(frames),rate);
        }
    }
    // [CHOSEN, not recovered] Sound rework: a short loop without an intro keeps its PCM.
    if (m_loopUser && introEnd == 0 && m_loopEnd > 64 && (double) m_loopEnd / rate <= 2.6
        && (bpf == 2 || bpf == 4))
        m_loopPcm.assign(reinterpret_cast<const short*>(data),
                         reinterpret_cast<const short*>(data) + m_loopEnd * (bpf / 2));
    uploadSubLayer();
    renddx9abi::engineFree(m_format.data);
    m_format.data = 0;
    return true;
}

// [CHOSEN, not recovered] Sound rework. A layer recorded to be heard from far away gets no thump.
void SoundFile::buildSubLayer(const short* pcm, int frames)
{
    if (m_bufferSub || frames <= 0 || soundmix::has(m_name, "distant") || soundmix::has(m_name, "_far"))
        return;
    soundmix::buildSub(pcm, frames, m_format.channels, m_format.samplesPerSecond, m_subPcm, m_subRate);
}

void SoundFile::uploadSubLayer()
{
    if (m_subPcm.empty())
        return;
    genBuffersAutomatic(1, &m_bufferSub);
    ++g_alBufferCount;
    al_BufferData(m_bufferSub, AL_FORMAT_MONO16, &m_subPcm[0], (ALsizei) (m_subPcm.size() * sizeof(short)),
                  m_subRate);
    checkOpenALError(m_name.c_str());
    std::vector<short>().swap(m_subPcm);
}

// [CHOSEN, not recovered] docs/retail-fixes.md: streamed recordings are decoded once.
namespace {
size_t s_pcmBytes = 0;
const size_t kPcmBudget = 128u << 20;
}

bool SoundFile::sharesPcm()
{
    if (!soundmix::enabled(soundmix::SharedStreams) || m_type != 2 || !m_format.data || m_blockAlign <= 0
        || m_numSamples <= 0 || m_numSamples > 30 * m_format.samplesPerSecond)
        return false;
    const int now = g_soundEngineInstance->m_frame;
    if (m_pcm.capacity())
    {
        m_pcmUsed = now;
        return true;
    }
    const size_t wanted = (size_t) m_numSamples * (size_t) m_blockAlign;
    while (s_pcmBytes + wanted > kPcmBudget)
    {
        // The one left alone for longest; a voice reads its file several times a second.
        SoundFile* oldest = 0;
        std::vector<SoundFile*>& files = g_soundEngineInstance->m_soundFiles;
        for (size_t i = 0; i < files.size(); ++i)
            if (files[i] && files[i]->m_pcm.capacity() && now - files[i]->m_pcmUsed > 5 * g_framesPerSecond
                && (!oldest || files[i]->m_pcmUsed < oldest->m_pcmUsed))
                oldest = files[i];
        if (!oldest)
            return false;
        oldest->dropPcm();
    }
    m_pcm.reserve(wanted);
    s_pcmBytes += m_pcm.capacity();
    m_pcmUsed = now;
    return true;
}

long SoundFile::readPcm(char* out, int bytes, int* frame)
{
    m_pcmUsed = g_soundEngineInstance->m_frame;
    const size_t from = (size_t) *frame * (size_t) m_blockAlign;
    while (!m_pcmWhole && m_pcm.size() < from + (size_t) bytes)
    {
        if (!m_pcmDecoder)
        {
            m_pcmDecoder = createMemoryFile();
            ov_callbacks callbacks = { oggRead, oggSeek, oggClose, oggTell };
            const int err = ov_open_callbacks(m_pcmDecoder, &m_pcmDecoder->vf, 0, 0, callbacks);
            if (err)
            {
                destroyMemoryFile(&m_pcmDecoder->vf);
                m_pcmDecoder = 0;
                return err;
            }
        }
        char block[4096];
        int bitstream = 0;
        const long r = ov_read(&m_pcmDecoder->vf, block, sizeof(block), 0, 2, 1, &bitstream);
        if (r < 0)
            return r;
        const size_t before = m_pcm.capacity();
        m_pcm.insert(m_pcm.end(), block, block + r);
        s_pcmBytes += m_pcm.capacity() - before;
        if (r == 0)
        {
            m_pcmWhole = true;
            ov_clear(&m_pcmDecoder->vf);
            destroyMemoryFile(&m_pcmDecoder->vf);
            m_pcmDecoder = 0;
        }
    }
    if (from >= m_pcm.size())
        return 0;
    const size_t left = m_pcm.size() - from;
    const int got = left < (size_t) bytes ? (int) left : bytes;
    std::memcpy(out, &m_pcm[from], (size_t) got);
    *frame += got / m_blockAlign;
    return got;
}

void SoundFile::dropPcm()
{
    if (m_pcmDecoder)
    {
        ov_clear(&m_pcmDecoder->vf);
        destroyMemoryFile(&m_pcmDecoder->vf);
        m_pcmDecoder = 0;
    }
    s_pcmBytes -= m_pcm.capacity();
    std::vector<char>().swap(m_pcm);
    m_pcmWhole = false;
}

void SoundFile::releaseBuffers()
{
    if (m_bufferSub) { al_DeleteBuffers(1, &m_bufferSub); --g_alBufferCount; }
    m_bufferSub = 0;
    std::vector<short>().swap(m_loopPcm);
    s_returnFrames-=static_cast<unsigned>(m_returnPcm.size());
    std::vector<short>().swap(m_returnPcm);
    if (m_type == 2)
        return;
    if (m_bufferIntro) { al_DeleteBuffers(1, &m_bufferIntro); --g_alBufferCount; }
    if (m_bufferLoop)  { al_DeleteBuffers(1, &m_bufferLoop);  --g_alBufferCount; }
    if (m_bufferOutro) { al_DeleteBuffers(1, &m_bufferOutro); --g_alBufferCount; }
    m_bufferOutro = 0;
    m_bufferIntro = 0;
    m_bufferLoop  = 0;
    if (m_loaded)
    {
        g_loadedSampleBytes -= m_loadedBytes;
        m_loadedBytes = 0;
    }
}

// everything back to the constructor's state except the name and the counts.
// BF2Audio.dll 0x1001AAA0.
void SoundFile::unload()
{
    dropPcm();                          // [CHOSEN, not recovered] its decoder reads m_format.data
    if (m_format.data && m_type == 2)
        g_streamedBytes -= m_format.dataBytes;
    renddx9abi::engineFree(m_format.data);
    m_format.data = 0;
    releaseBuffers();
    m_loaded      = false;
    m_type        = 0;
    m_numSamples  = 0;
    m_loopStart   = 0;
    m_blockAlign  = 0;
    m_bufferOutro = 0;
    m_bufferLoop  = 0;
    m_bufferIntro = 0;
    m_loadedBytes = 0;
    m_oggLoopInfo = 0;
    m_loopEnd     = -1;
    m_format.formatTag = 0; m_format.data = 0; m_format.dataBytes = 0; m_format.samplesPerSecond = 0;
    m_format.bitsPerSample = 0; m_format.channels = 0; m_format.numSamples = 0; m_format.blockAlign = 0;
    m_format.reserved = 0;
    m_sampleInfo.introSeconds = 0.0f; m_sampleInfo.loopSeconds = 0.0f; m_sampleInfo.outroSeconds = 0.0f;
}

// Unload when the caller says so for this file's kind, or when nobody uses it.
// BF2Audio.dll 0x1001AB60; retail selects the reference-count arm for NaN too.
void SoundFile::unloadIfUnused(bool unloadStatic, bool unloadStreams)
{
    if (!m_loaded)
        return;
    const bool unused = !bf2x87::greater(
        bf2x87::wide(g_soundProperties->get(SoundProperties::SoundfileUseUsageRefcount)), bf2x87::wide(0.0f))
                      ? m_refCount <= 1 : m_usageCount <= 0;
    const bool go = (m_type == 2 ? unloadStreams : unloadStatic) || unused;
    if (go)
    {
        --g_loadedFileCount;
        unload();
    }
}

} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_BF2AUDIO
