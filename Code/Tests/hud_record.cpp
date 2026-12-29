// The records of the HUD's variables, without the engine (Menu/HudExtended/HudRecord.h): docs/hud-extended.md.
#include "../BF2/Menu/HudExtended/HudRecord.h"

#include <cstdio>

using namespace dice::hfe::hud::extended;

namespace {

int s_failed = 0;

void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("hud record: %s\n", what);
}

typedef std::vector<std::string> Words;

} // anonymous namespace

int main()
{
    Record record;
    record.tracks.resize(3);
    record.tracks[0].name = "PlayerHealth";
    record.tracks[1].name = "PlayerAlive";
    record.tracks[1].type = 'b';
    record.tracks[2].name = "WeaponName";
    record.tracks[2].type = 's';
    record.add(0.0, Words{ "1", "1", "M16 \\ \"A2\"\nnew" }, Words());
    record.add(0.1, Words{ "1", "1", "M16 \\ \"A2\"\nnew" }, Words());
    record.add(0.2, Words{ "0.5", "1", "M16 \\ \"A2\"\nnew" }, Words{ "Hurt" });
    record.add(0.3, Words{ "0", "0", "" }, Words{ "Hurt", "Died" });
    check(record.moments.size() == 3, "a moment in which nothing changes takes no room");
    check(record.moments[1].changes.size() == 1 && record.moments[2].changes.size() == 3, "only what changes is kept");

    Record      again;
    std::string error;
    check(again.read(record.text(), error) && again.text() == record.text() && again.tracks[2].type == 's', "read as it was written");

    int   at = -1;
    Words values, events;
    again.play(0.05, at, values, events);
    check(at == 0 && values[0] == "1" && values[2] == "M16 \\ \"A2\"\nnew" && events.empty(), "at its beginning");
    again.play(0.25, at, values, events);
    check(at == 1 && values[0] == "0.5" && values[1] == "1" && events == Words{ "Hurt" }, "a value and an event on the way");
    events.clear();
    again.play(9.0, at, values, events);
    check(at == 2 && values[0] == "0" && values[2].empty() && events.size() == 2, "to its end");
    events.clear();
    again.play(9.0, at, values, events);
    check(events.empty(), "nothing happens twice");
    again.play(0.25, at, values, events);
    check(at == 1 && values[0] == "0.5" && values[2] == "M16 \\ \"A2\"\nnew" && events == Words{ "Hurt" }, "and back again");

    const char* const bad[] = { "", "something else", "OpenBF2 HUD record 1\n", "OpenBF2 HUD record 1\nf A\n", "OpenBF2 HUD record 1\nx A\n@0\n", "OpenBF2 HUD record 1\nf A\n@0\n1 2\n",
        "OpenBF2 HUD record 1\nf A\n@0\n-1 2\n", "OpenBF2 HUD record 1\nf A\n@1\n@0.5\n", "OpenBF2 HUD record 1\nf A\n@x\n", "OpenBF2 HUD record 1\nf A\n@0\n0x 2\n" };
    for (const char* const text : bad)
    {
        Record wrong;
        error.clear();
        check(!wrong.read(text, error) && !error.empty(), "a file that is none is told");
    }
    Record windows;
    check(windows.read("OpenBF2 HUD record 1\r\nf A\r\n@0\r\n0 2\r\n", error) && windows.moments[0].changes[0].value == "2", "the ends of the lines of Windows");

    if (!s_failed)
        std::printf("hud record: all right\n");
    return s_failed != 0;
}
