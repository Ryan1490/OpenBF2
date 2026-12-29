// [CHOSEN, not recovered] DX11 renderer: pipeline cache. No graphics API here.
#include "RhiPipelineCache.h"
#include "RhiReflect.h"
#include "../../../Core/DepthMode.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bf2rhi {

struct PipelineCache::Entry {
    enum State : uint8_t { Waiting, Making, Made };
    std::string key;                    // contentKey()
    State state = Waiting;
    bool used = false;                  // in this session
    uint16_t unused = 0;                // sessions since its last use
    PipelineRef pipeline;
};

namespace {

constexpr char Magic[8] = { 'B', 'F', '2', 'P', 'I', 'P', 'E', '1' };
constexpr uint16_t Forget = 30;         // sessions without a use, then an entry leaves the file
constexpr size_t Most = 8192;           // entries

struct Writer {
    std::string& out;
    template<class T> void operator()(const T& value) { out.append(reinterpret_cast<const char*>(&value), sizeof value); }
    void elements(const std::vector<VertexElement>& all)
    {
        (*this)(static_cast<uint32_t>(all.size()));
        for (const VertexElement& e : all) {
            out += e.semantic;
            out += '\0';
            (*this)(e.semanticIndex);
            (*this)(e.stream);
            (*this)(e.offset);
            (*this)(e.format);
            (*this)(e.instanceStep);
        }
    }
};

struct Reader {
    const char* at;
    const char* end;
    bool ok = true;
    std::vector<std::string> names;     // of the elements: VertexElement only points to them
    template<class T> void operator()(T& value)
    {
        if (!ok || static_cast<size_t>(end - at) < sizeof value) { ok = false; return; }
        std::memcpy(&value, at, sizeof value);
        at += sizeof value;
    }
    void elements(std::vector<VertexElement>& all)
    {
        uint32_t count = 0;
        (*this)(count);
        if (count > 64) ok = false;
        for (uint32_t i = 0; ok && i < count; ++i) {
            const void* const zero = std::memchr(at, 0, static_cast<size_t>(end - at));
            if (!zero) { ok = false; return; }
            names.emplace_back(at, static_cast<const char*>(zero));
            at = static_cast<const char*>(zero) + 1;
            VertexElement e = {};
            (*this)(e.semanticIndex);
            (*this)(e.stream);
            (*this)(e.offset);
            (*this)(e.format);
            (*this)(e.instanceStep);
            all.push_back(e);
        }
    }
};

// Every field of a description but its shaders, in one place: for the keys, and for the way back from the archive. Single values only: whole structs would
// put their padding into the key.
template<class Stream, class Face> void face(Stream& s, Face& f)
{
    s(f.fail);
    s(f.depthFail);
    s(f.pass);
    s(f.compare);
}

template<class Stream, class Desc> void fields(Stream& s, Desc& d)
{
    s(d.topology);
    s.elements(d.elements);
    s(d.raster.cull);
    s(d.raster.fill);
    s(d.raster.scissor);
    s(d.raster.pixelCentre);
    s(d.raster.depthBias);
    s(d.raster.slopeBias);
    s(d.depth.test);
    s(d.depth.write);
    s(d.depth.compare);
    s(d.depth.stencil);
    s(d.depth.readMask);
    s(d.depth.writeMask);
    face(s, d.depth.front);
    face(s, d.depth.back);
    s(d.blend.enable);
    s(d.blend.src);
    s(d.blend.dst);
    s(d.blend.srcAlpha);
    s(d.blend.dstAlpha);
    s(d.blend.op);
    s(d.blend.opAlpha);
    s(d.blend.writeMask);
    s(d.colorFormats);
    s(d.depthFormat);
    s(d.samples);
    s(d.sampleMask);
    s(d.blend.alphaToCoverage);
}

// The key of a pipeline in the archive: the shaders by their content, which is the same in every session. False without it.
bool contentKey(std::string& key, const PipelineDesc& d)
{
    if (!d.vertex || d.vertex->code.empty() || (d.pixel && d.pixel->code.empty())) return false;
    key.clear();
    key.reserve(256);
    Writer s{ key };
    const uint64_t none[2] = { 0, 0 };
    s(d.vertex->content);
    if (d.pixel) s(d.pixel->content);
    else s(none);
    fields(s, d);
    return true;
}

} // namespace

void contentOf(const void* bytes, size_t size, uint64_t (&out)[2])
{
    uint64_t a = 14695981039346656037ull, b = 0x9E3779B97F4A7C15ull;
    const unsigned char* const at = static_cast<const unsigned char*>(bytes);
    for (size_t i = 0; i < size; ++i) {
        a = (a ^ at[i]) * 1099511628211ull;
        b = (b ^ at[i]) * 1099511628211ull;
    }
    out[0] = a;
    out[1] = b;
}

PipelineCache::PipelineCache() = default;

PipelineCache::~PipelineCache()
{
    close();
}

std::string PipelineCache::key(const PipelineDesc& d)
{
    std::string key;
    build(key, d);
    return key;
}

void PipelineCache::build(std::string& key, const PipelineDesc& d)
{
    key.clear();
    key.reserve(256);
    Writer s{ key };
    s(d.vertex ? d.vertex->id : uint64_t(0));
    s(d.pixel ? d.pixel->id : uint64_t(0));
    fields(s, d);
}

PipelineRef PipelineCache::get(Device& device, const PipelineDesc& desc)
{
    // [CHOSEN, not recovered] Per thread: the key buffer is reused (no allocation per call). No pipeline is remembered by a thread: it would hold the
    // device until this library is unloaded, where the driver waits for its own threads for ever. The draws remember theirs (Device::pipelineSlots_).
    static thread_local std::string text, content;
    build(text, desc);
    std::unique_lock<std::mutex> lock(lock_);
    const auto found = pipelines_.find(text);
    if (found != pipelines_.end()) return found->second;
    PipelineRef out;
    Entry* entry = nullptr;
    if (open_ && contentKey(content, desc)) {
        const auto at = archive_.find(content);
        if (at != archive_.end()) {
            entry = at->second;
            changed_.wait(lock, [&] { return entry->state != Entry::Making; });
            out = entry->pipeline;                      // empty: no thread has come to it yet, or the card has refused it
        } else if (entries_.size() < Most) {
            entries_.emplace_back(new Entry);
            entry = entries_.back().get();
            entry->key = content;
            archive_.emplace(content, entry);
            keep(desc.vertex.get());
            keep(desc.pixel.get());
            Pair pair;
            std::memcpy(pair.data(), content.data(), sizeof pair);
            known_.insert(pair);
            ++added_;
        }
        if (entry) {
            entry->used = true;
            if (entry->unused > Forget) { entry->unused = 0; ++added_; }    // forget() had dropped it
            if (!out) entry->state = Entry::Making;
        }
    }
    if (!out) {
        lock.unlock();
        out = device.createPipelineSoon(desc);
        lock.lock();
        if (entry) {
            entry->pipeline = out;
            entry->state = Entry::Made;
            changed_.notify_all();
        }
    }
    return out ? pipelines_.emplace(text, out).first->second : out;
}

size_t PipelineCache::size() const
{
    std::lock_guard<std::mutex> lock(lock_);
    return pipelines_.size();
}

void PipelineCache::clear()
{
    std::lock_guard<std::mutex> lock(lock_);
    pipelines_.clear();
}

// The archive.

void PipelineCache::open(Device& device, const std::string& path, void (*say)(const char*))
{
    if (archivist_.joinable() || path.empty()) return;
    path_ = path;
    say_ = say;
    open_ = true;
    archivist_ = std::thread([this, &device] { archivist(device); });
}

void PipelineCache::close()
{
    if (!archivist_.joinable()) return;
    {
        std::lock_guard<std::mutex> lock(lock_);
        stop_ = true;
    }
    changed_.notify_all();
    archivist_.join();
    std::unique_lock<std::mutex> lock(lock_);
    open_ = false;
    size_t used = 0;
    for (const auto& e : entries_) used += e->used;
    bool aged = false;
    if (used >= 64) {                                   // a match was played, not only the menu
        for (const auto& e : entries_) {
            const uint16_t unused = e->used ? uint16_t(0) : static_cast<uint16_t>(e->unused + 1);
            aged = aged || unused != e->unused;
            e->unused = unused;
        }
    }
    if (aged || added_ != written_) write(lock);
    archive_.clear();
    entries_.clear();
    blobs_.clear();
    cold_.clear();
    known_.clear();
}

void PipelineCache::forget()
{
    std::lock_guard<std::mutex> lock(lock_);
    if (!open_) return;
    for (const auto& e : entries_) if (!e->used) e->unused = static_cast<uint16_t>(Forget + 1);
    ++added_;                                           // the file is written again
}

// Under the lock: the code of a shader, for the file.
void PipelineCache::keep(const Shader* shader)
{
    if (!shader) return;
    Blob& blob = blobs_[{ shader->content[0], shader->content[1] }];
    if (blob.code) return;
    blob.stage = shader->stage;
    blob.code = std::make_shared<const std::vector<uint8_t>>(shader->code);
}

void PipelineCache::archivist(Device& device)
{
    // Few threads, and none of a lower priority than the game's: one that Windows lets wait while it has a lock of the driver holds the game up, 35 ms at a time.
    const auto start = std::chrono::steady_clock::now();
    read();
    std::vector<std::thread> others;
    // A map with lamps (docs/lamps.md) has a thousand pairs that cost a tenth of a second each, once: a large processor gives half of itself.
    const unsigned has = std::thread::hardware_concurrency(), count = has >= 12 ? std::min(8u, has / 2) : std::max(1u, has / 4);
    size_t made = 0;                                    // with `left`, under the lock
    unsigned left = count;
    for (unsigned i = 0; i < count; ++i) others.emplace_back([this, &device, &made, &left] {
        const size_t mine = make(device);
        {
            std::lock_guard<std::mutex> guard(lock_);
            made += mine;
            --left;
        }
        changed_.notify_all();
        warmUp(device);
    });
    char line[160];
    std::unique_lock<std::mutex> lock(lock_);
    changed_.wait(lock, [&left] { return left == 0; });
    if (made && say_) {
        std::snprintf(line, sizeof line, "pipelines: %u of earlier sessions made ahead in %.1f s, %u threads", static_cast<unsigned>(made),
                      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), count);
        say_(line);
    }
    while (!stop_) {                                    // a game that does not end well keeps most of what it has added
        changed_.wait_for(lock, std::chrono::seconds(20), [this] { return stop_; });
        if (say_ && told_ != warmed_ && (stop_ || cold_.empty())) {
            std::snprintf(line, sizeof line, "pipelines: the driver has the shaders of %u pairs ahead, %.1f s of %u threads, %u refused, %u left",
                          static_cast<unsigned>(warmed_), spent_, count, static_cast<unsigned>(cannot_), static_cast<unsigned>(cold_.size()));
            told_ = warmed_;
            say_(line);
        }
        if (!stop_ && added_ != written_) write(lock);
    }
    lock.unlock();
    for (std::thread& t : others) t.join();
}

void PipelineCache::warm(const Code& vertex, const Code& pixel)
{
    uint64_t of[2][2];
    contentOf(vertex->data(), vertex->size(), of[0]);
    contentOf(pixel->data(), pixel->size(), of[1]);
    const Pair pair = { of[0][0], of[0][1], of[1][0], of[1][1] };
    {
        std::lock_guard<std::mutex> guard(lock_);
        if (!open_ || stop_ || !known_.insert(pair).second) return;
        cold_.emplace_back(vertex, pixel);
    }
    changed_.notify_all();
}

void PipelineCache::warmUp(Device& device)
{
    std::unique_lock<std::mutex> lock(lock_);
    for (;;) {
        changed_.wait(lock, [this] { return stop_ || !cold_.empty(); });
        if (stop_) return;
        const std::pair<Code, Code> pair = std::move(cold_.front());
        cold_.pop_front();
        lock.unlock();
        const auto start = std::chrono::steady_clock::now();
        std::vector<std::string> names;
        PipelineDesc desc;
        desc.vertex = device.createShader(Stage::Vertex, pair.first->data(), pair.first->size());
        desc.pixel = device.createShader(Stage::Pixel, pair.second->data(), pair.second->size());
        desc.elements = reflectInputs(pair.first->data(), pair.first->size(), names);
        desc.colorFormats[0] = Format::BGRA8;           // as nearly every draw, for a driver that looks at more than the shaders
        desc.depthFormat = bf2depth::reversed() ? Format::ReversedDepth : Format::D24S8;
        const bool made = desc.vertex && desc.pixel && device.createPipeline(desc);
        lock.lock();
        ++(made ? warmed_ : cannot_);
        spent_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }
}

// Makes entries until there is none left. Several threads.
size_t PipelineCache::make(Device& device)
{
    size_t made = 0;
    std::unique_lock<std::mutex> lock(lock_);
    while (!stop_ && next_ < entries_.size()) {
        Entry& entry = *entries_[next_++];
        if (entry.state != Entry::Waiting) continue;    // a draw was first
        entry.state = Entry::Making;
        Content of[2];
        std::memcpy(of, entry.key.data(), sizeof of);
        Blob blob[2];
        bool known = true;
        for (int i = 0; i < 2; ++i) {
            if (of[i] == Content{}) { known = known && i == 1; continue; }  // no pixel shader
            const auto at = blobs_.find(of[i]);
            if (at == blobs_.end()) known = false;
            else blob[i] = at->second;
        }
        lock.unlock();
        PipelineDesc desc;
        Reader s{ entry.key.data() + sizeof of, entry.key.data() + entry.key.size() };
        fields(s, desc);
        known = known && s.ok && s.at == s.end;
        for (size_t i = 0; known && i < desc.elements.size(); ++i) desc.elements[i].semantic = s.names[i].c_str();
        for (int i = 0; known && i < 2; ++i) {
            if (blob[i].code && !blob[i].shader) blob[i].shader = device.createShader(blob[i].stage, blob[i].code->data(), blob[i].code->size());
            if (blob[i].code && !blob[i].shader) known = false;
        }
        desc.vertex = blob[0].shader;
        desc.pixel = blob[1].shader;
        PipelineRef out = known ? device.createPipeline(desc) : nullptr;
        lock.lock();
        for (int i = 0; i < 2; ++i) if (blob[i].shader) blobs_[of[i]].shader = blob[i].shader;
        made += out != nullptr;
        entry.pipeline = std::move(out);
        entry.state = Entry::Made;
        changed_.notify_all();
    }
    return made;
}

// The file: Magic, the shaders (content, stage, size, code), the entries (unused, size, key), then the content of all that.
void PipelineCache::read()
{
    std::ifstream file(path_, std::ios::binary | std::ios::ate);
    if (!file) return;
    const std::streamoff size = file.tellg();
    if (size < static_cast<std::streamoff>(sizeof Magic + 24) || size > (256 << 20)) return;
    std::string all(static_cast<size_t>(size), '\0');
    file.seekg(0);
    if (!file.read(&all[0], size)) return;
    uint64_t sum[2], said[2];
    contentOf(all.data(), all.size() - sizeof said, sum);
    std::memcpy(said, all.data() + all.size() - sizeof said, sizeof said);
    if (std::memcmp(all.data(), Magic, sizeof Magic) || std::memcmp(sum, said, sizeof sum)) {
        if (say_) say_("pipelines: the archive of earlier sessions is damaged or of another version, it starts anew");
        return;
    }
    Reader s{ all.data() + sizeof Magic, all.data() + all.size() - sizeof said };
    std::map<Content, Blob> blobs;
    uint32_t count = 0;
    s(count);
    for (uint32_t i = 0; s.ok && i < count; ++i) {
        Content content;
        Blob blob;
        uint32_t bytes = 0;
        s(content);
        s(blob.stage);
        s(bytes);
        if (!s.ok || static_cast<size_t>(s.end - s.at) < bytes) return;
        const uint8_t* const code = reinterpret_cast<const uint8_t*>(s.at);
        blob.code = std::make_shared<const std::vector<uint8_t>>(code, code + bytes);
        s.at += bytes;
        blobs.emplace(content, std::move(blob));
    }
    count = 0;
    s(count);
    std::lock_guard<std::mutex> lock(lock_);
    for (uint32_t i = 0; s.ok && i < count && entries_.size() < Most; ++i) {
        uint16_t unused = 0;
        uint32_t bytes = 0;
        s(unused);
        s(bytes);
        if (!s.ok || bytes < 2 * sizeof(Content) || static_cast<size_t>(s.end - s.at) < bytes) return;
        std::string key(s.at, bytes);
        s.at += bytes;
        if (archive_.count(key)) continue;              // a draw has asked for it already
        Pair pair;
        std::memcpy(pair.data(), key.data(), sizeof pair);
        known_.insert(pair);
        for (int k = 0; k < 2; ++k) {
            Content of;
            std::memcpy(&of, key.data() + k * sizeof of, sizeof of);
            const auto at = blobs.find(of);
            if (at != blobs.end()) blobs_.emplace(of, at->second);
        }
        entries_.emplace_back(new Entry);
        entries_.back()->key = key;
        entries_.back()->unused = unused;
        archive_.emplace(std::move(key), entries_.back().get());
    }
}

void PipelineCache::write(std::unique_lock<std::mutex>& lock)
{
    std::vector<std::pair<uint16_t, std::string>> lines;
    std::map<Content, Blob> blobs;
    for (const auto& e : entries_) {
        const bool refused = e->state == Entry::Made && (!e->pipeline || e->pipeline->refused.load(std::memory_order_relaxed));
        if (refused || e->unused > Forget) continue;    // or forgotten
        lines.emplace_back(e->unused, e->key);
        for (int k = 0; k < 2; ++k) {
            Content of;
            std::memcpy(&of, e->key.data() + k * sizeof of, sizeof of);
            const auto at = blobs_.find(of);
            if (at != blobs_.end()) blobs.emplace(of, Blob{ at->second.stage, at->second.code, nullptr });
        }
    }
    written_ = added_;
    lock.unlock();                                      // the draws may go on
    std::string all(Magic, sizeof Magic);
    Writer s{ all };
    s(static_cast<uint32_t>(blobs.size()));
    for (const auto& b : blobs) {
        s(b.first);
        s(b.second.stage);
        s(static_cast<uint32_t>(b.second.code->size()));
        all.append(reinterpret_cast<const char*>(b.second.code->data()), b.second.code->size());
    }
    s(static_cast<uint32_t>(lines.size()));
    for (const auto& l : lines) {
        s(l.first);
        s(static_cast<uint32_t>(l.second.size()));
        all += l.second;
    }
    uint64_t sum[2];
    contentOf(all.data(), all.size(), sum);
    s(sum);
    const std::string fresh = path_ + ".new";           // whole or not at all
    bool done = false;
    {
        std::ofstream file(fresh, std::ios::binary | std::ios::trunc);
        done = file && file.write(all.data(), static_cast<std::streamsize>(all.size())) && file.flush();
    }
#ifdef _WIN32
    if (done) MoveFileExA(fresh.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING);
#else
    if (done) std::rename(fresh.c_str(), path_.c_str());
#endif
    lock.lock();
}

} // namespace bf2rhi
