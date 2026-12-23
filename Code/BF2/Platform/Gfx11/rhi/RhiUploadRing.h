// [CHOSEN, not recovered] DX11 renderer: places transient data in one big upload buffer. No graphics API here.
#pragma once
#include "Rhi.h"

namespace bf2rhi {

// Offsets into a ring. A frame's data stays untouched until beginFrame reaches the same frame slot again, which the
// caller does when the GPU is done with it (a D3D12 backend waits for the fence first). D3D11 lets the driver rename
// the buffer instead: reset() and discard.
class UploadRing {
public:
    void init(uint32_t capacity, uint32_t alignment)
    {
        capacity_ = capacity;
        alignment_ = alignment;
        reset();
    }
    void reset()
    {
        head_ = used_ = slot_ = 0;
        for (uint32_t& f : frame_) f = 0;
    }
    // Starts the data of frame `number` and releases what frame number - FramesInFlight took.
    void beginFrame(uint64_t number)
    {
        slot_ = static_cast<uint32_t>(number % FramesInFlight);
        used_ -= frame_[slot_];
        frame_[slot_] = 0;
    }
    // False if the ring has no room. The bytes skipped at the end of the ring count for the current frame.
    bool allocate(uint32_t size, uint32_t& offset)
    {
        const uint32_t rounded = (size + alignment_ - 1) / alignment_ * alignment_;
        if (rounded > capacity_) return false;
        const bool wrap = head_ + rounded > capacity_;
        const uint32_t skipped = wrap ? capacity_ - head_ : 0;
        if (used_ + skipped + rounded > capacity_) return false;
        offset = wrap ? 0 : head_;
        head_ = offset + rounded;
        used_ += skipped + rounded;
        frame_[slot_] += skipped + rounded;
        return true;
    }
    uint32_t capacity() const { return capacity_; }

private:
    uint32_t capacity_ = 0, alignment_ = 1, head_ = 0, used_ = 0, slot_ = 0;
    uint32_t frame_[FramesInFlight] = {};
};

} // namespace bf2rhi
