// [CHOSEN, not recovered] docs/hud-extended.md. All variables of the HUD over some seconds of a match, kept in a file, so that a HUD can be made and tried without
// playing: hudBuilder.record and replay, and the editor. No engine here: Code/Tests/hud_record.cpp.
#ifndef MENU_HUDEXTENDED_HUDRECORD_H
#define MENU_HUDEXTENDED_HUDRECORD_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

struct Record
{
    struct Track { std::string name; char type = 'f'; };                // b, i, f, s, w
    struct Change { int track = 0; std::string value; };
    struct Moment
    {
        double                   time = 0.0;                            // seconds since it began
        std::vector<Change>      changes;                               // only what is another than before
        std::vector<std::string> events;
    };
    std::vector<Track>  tracks;
    std::vector<Moment> moments;

    double seconds() const { return moments.empty() ? 0.0 : moments.back().time; }
    // One more moment, with a value for each track.
    void add(double time, const std::vector<std::string>& values, const std::vector<std::string>& events);
    // The values at that time, from the ones before: `at` is the moment that they are of, -1 to begin. Events on the way are added.
    void play(double time, int& at, std::vector<std::string>& values, std::vector<std::string>& events) const;

    std::string text() const;
    bool        read(const std::string& text, std::string& error);

private:
    std::vector<std::string> m_last;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDRECORD_H
