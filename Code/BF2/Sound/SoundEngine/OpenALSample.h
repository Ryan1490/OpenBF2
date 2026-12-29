
// OpenAL sample voices and their streaming implementations.


#ifndef SOUND_SOUNDENGINE_OPENALSAMPLE_H
#define SOUND_SOUNDENGINE_OPENALSAMPLE_H

#include "Sample.h"
#include "BfOpenAL.h"

#include <list>
#include <vector>

struct OggVorbis_File;

namespace dice {
namespace hfe {

class SoundFile;

class OpenALSample : public Sample
{
public:
    explicit OpenALSample(const Vec3* position);
    virtual ~OpenALSample();

    virtual void  releaseSource();
    virtual int   getState();
    virtual const Vec3* getPosition(Vec3* out);
    virtual const Vec3* getPositionRef() { return &m_position; }
    virtual int   start(int startSample, int loops);
    virtual void  update(int steps);
    virtual bool  stop(bool force);
    virtual bool  isStopped() { return m_stopped; }

    virtual int   getCurrentBlockStart() = 0;               // +0x28
    virtual bool  startBuffers(int startSample, int loops) = 0;   // +0x2C
    virtual int   updateBuffers() = 0;                      // +0x30
    virtual bool  endLoop() = 0;                            // +0x34
    virtual bool  isLoopingDone() = 0;                      // +0x38
    virtual int   releaseBuffers();                         // +0x3C unqueue processed

    void  setObstruction(float obstruction);
    void  setOcclusion(float occlusion);
    // Update the stored EAX fields only while EAX is available. [INFERRED] Names.
    void  setAirAbsorption(float factor);
    void  setRoomLevel(float gain);
    void  applyDistanceAndCone();
    float computeObstructionGain();

    // [CHOSEN, not recovered] Sound rework (docs/retail-fixes.md).
    virtual void  refreshPlacement();
    virtual bool  variesPerShot() const { return false; }
    void  placeSource(float* distance);
    void  placeAtSide();                            // [CHOSEN, not recovered]
    float m_sideNow = 0.0f;
    std::int32_t m_shutRoom = 0;            // [CHOSEN, not recovered] docs/stun.md: of lRoomHF, what who lies there does not hear
    void  startSub();
    void  updateSub(float gain);
    void  releaseSub();
    float mixGain(int category) const;

    bool                m_streaming;        // +0x20 StreamingSample's constructor sets it
    Vec3                m_position;         // +0x24 the offset play*At was given, or zero
    ALuint              m_source;           // +0x30 0 while no voice is held
    bool                m_stopped;          // +0x34 stop() was called
    float               m_obstruction;      // +0x38 slew-limited evaluator answer
    float               m_screened = 0.0f;  // [CHOSEN, not recovered] #16, before weather
    EAXBUFFERPROPERTIES m_eax;              // +0x3C sent whole every update when EAX is up
    EAXBUFFERPROPERTIES m_eaxSent;          // [CHOSEN, not recovered] ... unless the source has it
    bool                m_eaxKnown;
    ALuint              m_subSource;        // [CHOSEN, not recovered] the low layer's own voice
    float               m_edgeGain = 0.0f; // [CHOSEN, not recovered] #16, aperture smoothing
};

class StaticSample : public OpenALSample
{
public:
    explicit StaticSample(const Vec3* position);
    virtual ~StaticSample();

    virtual int   getCurrentBlockStart();
    virtual bool  startBuffers(int startSample, int loops);
    virtual int   updateBuffers();
    virtual bool  endLoop();
    virtual bool  isLoopingDone() { return !m_perShot || m_stopped; }
    virtual int   releaseBuffers();
    virtual bool  variesPerShot() const { return m_perShot; }

    bool m_loopPending;                                     // +0x84 loop block queued behind an intro

    // [CHOSEN, not recovered] Sound rework: an endless loop with a random envelope is queued pass by
    // pass, each pass rendered with its own pitch and volume, instead of looping one buffer.
    struct Pass { ALuint buffer; int frames; };
    bool  canVaryPerShot();
    void  renderPass();
    void  fillPasses();
    void  recyclePasses();
    bool  endPasses();
    bool             m_perShot;
    std::list<Pass>  m_passes;                              // queued, oldest first
    double           m_passPosition;                        // where in the loop the next pass starts
    float            m_passGain;                            // gain the last pass ended on, -1 before it
    float            m_passLast[2];                         // its last frame, to join two recordings
    SoundFile*       m_passFile;
};

class StreamingSample : public OpenALSample
{
public:
    explicit StreamingSample(const Vec3* position);
    virtual ~StreamingSample();

    virtual int   getCurrentBlockStart() { return 0; }
    virtual bool  startBuffers(int startSample, int loops);
    virtual int   updateBuffers();
    virtual bool  endLoop() { return false; }
    virtual bool  isLoopingDone() { return m_loopsLeft <= 0; }
    virtual int   releaseBuffers();

    OggVorbis_File* m_vorbisFile;   // +0x84 the memory-backed decoder, 0 until startBuffers
    enum { RetailBuffers = 4, MostBuffers = 16 };
    ALuint          m_buffers[MostBuffers];     // +0x88 from the streaming pool; retail has four
    int             m_loopsLeft;    // +0x98 INT_MAX when the loop count is 0
    int             m_bufferIndex;  // +0x9C how many of the four have been queued so far
    // [CHOSEN, not recovered] docs/retail-fixes.md: streamed recordings are decoded once.
    bool            m_shared;       // reads the file's PCM at m_frame, without a decoder of its own
    int             m_frame;
    // [CHOSEN, not recovered] Sound rework: a long recording that goes round for ever holds most of a
    // second ahead, where retail holds a fifth of one.
    int             buffersFor(int loops);
    int             refill();
    int                 m_bufferCount;
    std::vector<ALuint> m_idle;     // those of a long recording that wait to be filled again
};

// The TU's free functions and pools

// linear gain (0..1) to EAX millibels: -10000 at or below 1e-4, 0 at or above
// 0.9999, else 2000 * log10(gain). NaN reaches the integer-indefinite conversion.
int  linearToMillibel(float gain);

// OpenAL source pool.
ALuint acquireSource();
void   releaseSourceToPool(ALuint source);
void   purgeSourcePool();
// Streaming-buffer pool.
ALuint allocateStreamingBuffer();
// Returns a buffer to the front of the pool without deleting it. [INFERRED] Name.
void   releaseStreamingBufferToPool(ALuint buffer);
void   purgeStreamingBufferPool();
// Ogg seek-table cache.
void   purgeLoopInfoCache();

// The streaming helpers, shared with Music.cpp's thread. See the .cpp for the argument contract.
bool streamStart(OggVorbis_File** vf, SoundFile* file, char* buffer, int* loopsLeft,
                 int seekSample, ALuint source, ALuint alBuffer, bool report);
// [CHOSEN, not recovered] With `frame`, the file's shared PCM is read there instead of `vf`.
bool bufferData(OggVorbis_File* vf, SoundFile* file, char* buffer, int* loopsLeft,
                ALuint alBuffer, bool report, int* frame = 0);
bool updateSourceBuffers(OggVorbis_File* vf, SoundFile* file, char* buffer, int* loopsLeft,
                         ALuint source, ALuint newBuffer, bool report, int* frame = 0);

// Pool statistics and the configured voice limit.
extern int g_streamingBufferBytes;
extern int g_streamingBufferCount;
extern int g_sourceCount;
extern int g_maxSources;
// Sets the voice limit used by acquireSource. [INFERRED] Name.
void setMaxSources(int count);

} // namespace hfe
} // namespace dice

#endif // SOUND_SOUNDENGINE_OPENALSAMPLE_H
