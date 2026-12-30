// [CHOSEN, not recovered] docs/retail-fixes.md, "The moment of a click is measured, and dropped". Arithmetic only: Code/Tests/click_moment.cpp.
#ifndef IO_CLICKMOMENT_H
#define IO_CLICKMOMENT_H

namespace dice {
namespace hfe {
namespace io {

// How many seconds before the next step someone clicked. He saw a picture that lay `share` of the way from the last step but one to the last (0 to 1, a little
// beyond when a frame is late), and `samples` steps have taken their input since.
inline float clickAge(float share, int samples)
{
    const float step = 0.033333335f;
    const float before = share < 0.0f ? 1.0f : share > 1.0f ? 0.0f : 1.0f - share;
    const float steps = before + (samples > 0 ? static_cast<float>(samples) : 0.0f);
    return (steps < 2.0f ? steps : 2.0f) * step;
}

} // namespace io
} // namespace hfe
} // namespace dice

#endif
