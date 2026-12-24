// [CHOSEN, not recovered] DX11 renderer: one immutable pipeline per distinct PipelineDesc (a D3D12 PSO each).
#pragma once
#include "Rhi.h"
#include <array>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

namespace bf2rhi {

// A number for byte code that is the same in every session: two FNV-1a runs with different offsets.
void contentOf(const void* bytes, size_t size, uint64_t (&out)[2]);

// Safe to call from several recording threads.
class PipelineCache {
public:
    PipelineCache();
    ~PipelineCache();

    // Empty if the device refuses the description (Device::lastError says why); that is not cached.
    PipelineRef get(Device& device, const PipelineDesc& desc);
    size_t size() const;
    void clear();

    // The bytes that identify a description: every field, objects by id.
    static std::string key(const PipelineDesc& desc);

    // Direct3D 12 compiles a pipeline for the card when it is made, and that is at the first draw that needs it: the game stops for 5 to 150 ms. The archive
    // is a file with the pipelines of earlier sessions: open() starts threads that make them ahead, get() then only takes them. close() writes the file; it
    // has to come before the device goes. `say` gets the lines for the log.
    void open(Device& device, const std::string& path, void (*say)(const char*));
    void close();
    // The pipelines of earlier sessions that this one has not used leave the file.
    void forget();
    // Two shaders that a draw may put together later, on any thread. The driver of the card keeps what it has compiled of them, 5 to 150 ms a pair, whatever
    // else belongs to the pipeline: the threads of the archive make one, with nothing else to do, and let it go. Those of the draws take a third of a
    // millisecond then, instead of a stop at the first shot, blast or vehicle of the first match. Nothing without open().
    using Code = std::shared_ptr<const std::vector<uint8_t>>;
    void warm(const Code& vertex, const Code& pixel);

private:
    using Content = std::array<uint64_t, 2>;
    using Pair = std::array<uint64_t, 4>;               // the contents of two shaders
    struct Blob { Stage stage = Stage::Vertex; Code code; ShaderRef shader; };
    struct Entry;                                       // a pipeline of the archive

    static void build(std::string& key, const PipelineDesc& desc);
    void archivist(Device& device);                     // the thread that reads the file, makes its pipelines with a few others, and saves new ones now and then
    size_t make(Device& device);
    void warmUp(Device& device);
    void read();
    void write(std::unique_lock<std::mutex>& lock);
    void keep(const Shader* shader);

    mutable std::mutex lock_;
    std::unordered_map<std::string, PipelineRef> pipelines_;

    std::thread archivist_;
    std::condition_variable changed_;                   // an entry was made, or stop_
    std::string path_;
    void (*say_)(const char*) = nullptr;
    bool open_ = false, stop_ = false;
    std::vector<std::unique_ptr<Entry>> entries_;       // in the order of their first use
    std::unordered_map<std::string, Entry*> archive_;   // the same ones, shaders by content
    std::map<Content, Blob> blobs_;                     // their shaders

    size_t next_ = 0;                                   // the first of entries_ that no thread has looked at
    size_t added_ = 0, written_ = 0;                    // entries that this session added, and those of them in the file

    std::deque<std::pair<Code, Code>> cold_;            // what warm() was given
    std::set<Pair> known_;                              // all of that so far, and what the archive has
    size_t warmed_ = 0, told_ = 0, cannot_ = 0;         // pairs made, those of them that the log knows of, and pairs that the card has refused
    double spent_ = 0;                                  // seconds, of all threads
};

} // namespace bf2rhi
