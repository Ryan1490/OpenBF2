// [CHOSEN, not recovered] docs/screens.md: what a mod writes of cameras and screens, and the sums of where they look (Game/Cameras/CameraBook).
#include "../BF2/Game/Cameras/CameraBook.h"

#include <cmath>
#include <cstdio>
#include <sstream>

using namespace dice::hfe::cameras;

static int s_checks = 0, s_failed = 0;
static void check(bool right, const char* what)
{
    ++s_checks;
    if (!right)
    {
        ++s_failed;
        std::printf("camera book: %s\n", what);
    }
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.0005f; }

static bool say(CameraBook& book, const char* model, const char* text, std::string* why = 0)
{
    std::istringstream       in(text);
    std::string              line, complaint;
    std::vector<std::string> words;
    in >> line;
    for (std::string one; in >> one;)
        words.push_back(one);
    const bool good = book.says(model, line, words, complaint);
    if (why)
        *why = complaint;
    return good && complaint.empty();
}

int main()
{
    CameraBook book;
    check(book.empty() && !book.of("wall_cam"), "nothing is there before a line");
    std::string why;
    check(!say(book, "wall_cam", "camera.field 70", &why) && why.find("comes first") != std::string::npos, "a camera has to be there first");
    check(say(book, "Wall_Cam", "camera.add Gate") && book.of("wall_cam") && book.of("WALL_CAM")->lenses.size() == 1, "names of objects do not go by large and small letters");
    check(!say(book, "wall_cam", "camera.add gate", &why) && why.find("already") != std::string::npos, "no two of one name on an object");
    check(say(book, "wall_cam", "camera.place 0.1/2/-0.3") && say(book, "wall_cam", "camera.turn 90/-20/0") && say(book, "wall_cam", "camera.field 500"), "its place, its turn, its field");
    const Lens gate = book.of("wall_cam")->lenses[0];
    check(near(gate.place[2], -0.3f) && near(gate.turn[1], -20.0f) && near(gate.field, 150.0f), "a field ends at 150 degrees");
    check(!say(book, "wall_cam", "camera.place 1/2", &why) && !say(book, "wall_cam", "camera.place a/b/c") && !say(book, "wall_cam", "camera.turn 1/2/3/4"), "a place has three numbers");
    check(near(book.of("wall_cam")->lenses[0].place[1], 2.0f), "and a wrong line changes nothing");
    check(say(book, "wall_cam", "camera.sweep 40 8") && !say(book, "wall_cam", "camera.sweep x") && say(book, "wall_cam", "camera.side own") && !say(book, "wall_cam", "camera.side ours"), "its sweep and its side");
    check(say(book, "wall_cam", "camera.vision Thermal") && book.of("wall_cam")->lenses[0].vision == "thermal" && say(book, "wall_cam", "camera.vision day") && book.of("wall_cam")->lenses[0].vision.empty() &&
              !say(book, "wall_cam", "camera.vision sonar"), "what it sees by");
    check(say(book, "wall_cam", "camera.look 0 0.2") && near(book.of("wall_cam")->lenses[0].lens, 0.0f) && near(book.of("wall_cam")->lenses[0].grain, 0.2f) && near(book.of("wall_cam")->lenses[0].grey, 0.25f), "its look, as far as it is said");
    check(!say(book, "wall_cam", "camera.zoom 3", &why) && why.find("no line") != std::string::npos, "an unknown line");

    check(say(book, "monitor", "screen.add Main") && say(book, "monitor", "screen.size 0.8/0.45") && say(book, "monitor", "screen.cameras Gate Yard Roof") && say(book, "monitor", "screen.every 5"), "a screen");
    check(!say(book, "monitor", "screen.size 0/1") && !say(book, "monitor", "screen.dots 100") && say(book, "monitor", "screen.dots 4000 20"), "its sizes");
    const Display main = book.of("monitor")->displays[0];
    check(main.cameras.size() == 3 && main.wide == 1024 && main.high == 64 && near(main.every, 5.0f), "are kept within what a card can do");
    check(book.modelsWith(true).size() == 1 && book.modelsWith(true)[0] == "monitor" && book.modelsWith(false).size() == 1 && book.modelsWith(false)[0] == "wall_cam", "who has which");
    check(CameraBook::lines().size() == 20, "all lines are known to the console");

    // An object that stands at 10/5/20 and looks along +x: its right is -z.
    const float object[16] = { 0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 10, 5, 20, 1 };
    float       eye[16];
    Lens        lens;
    eyeOf(lens, object, 0.0, eye);
    check(near(eye[8], 1.0f) && near(eye[2], -1.0f) && near(eye[5], 1.0f) && near(eye[12], 10.0f) && near(eye[15], 1.0f), "untouched it looks where the object does");
    lens.place[0] = 1.0f;
    lens.place[1] = 2.0f;
    lens.place[2] = 3.0f;
    eyeOf(lens, object, 0.0, eye);
    check(near(eye[12], 13.0f) && near(eye[13], 7.0f) && near(eye[14], 19.0f), "its place goes with the object");
    lens.turn[0] = 90.0f;
    eyeOf(lens, object, 0.0, eye);
    check(near(eye[8], 0.0f) && near(eye[10], -1.0f) && near(eye[0], -1.0f), "90 to the right of +x is -z");
    lens.turn[0] = 0.0f;
    lens.turn[1] = 90.0f;
    eyeOf(lens, object, 0.0, eye);
    check(near(eye[9], 1.0f) && near(eye[4], -1.0f), "90 up is up");
    lens.turn[1] = -30.0f;
    lens.turn[2] = 20.0f;
    lens.turn[0] = 47.0f;
    eyeOf(lens, object, 3.0, eye);
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b)
            check(near(eye[a * 4] * eye[b * 4] + eye[a * 4 + 1] * eye[b * 4 + 1] + eye[a * 4 + 2] * eye[b * 4 + 2], a == b ? 1.0f : 0.0f), "its three axes stay square to each other");
    const float cross = eye[5] * eye[10] - eye[6] * eye[9];
    check(near(cross, eye[0]), "and right-handed as the engine's");

    Lens turning;
    turning.sweep = 45.0f;
    turning.every = 8.0f;
    eyeOf(turning, object, 0.0, eye);
    check(near(eye[8], 1.0f), "a sweep begins in the middle");
    eyeOf(turning, object, 2.0, eye);
    check(near(eye[8], std::cos(0.785398f)) && eye[10] < -0.7f, "is at its right end after a quarter");
    eyeOf(turning, object, 6.0, eye);
    check(eye[10] > 0.7f, "at its left end after three");
    eyeOf(turning, object, 8.0, eye);
    check(near(eye[8], 1.0f), "and back after all of it");

    // A screen on that object faces +x too: who looks at it from +x has +z on his left hand... and the picture's left top there.
    Display display;
    display.width = 2.0f;
    display.height = 1.0f;
    float corners[4][3];
    cornersOf(display, object, corners);
    check(near(corners[0][0], 10.0f) && near(corners[0][1], 5.5f) && near(corners[0][2], 19.0f) && near(corners[1][2], 21.0f) && near(corners[3][1], 4.5f), "the corners of a screen, as one sees it");
    const float before[3] = { 13.0f, 5.0f, 20.0f }, behind[3] = { 7.0f, 5.0f, 20.0f };
    check(isBefore(corners, before) != isBefore(corners, behind), "one stands before it or behind it");
    {
        const float to[3] = { -1.0f, 0.0f, 0.0f }, off[3] = { -0.9f, 0.0f, 0.436f }, away[3] = { 1.0f, 0.0f, 0.0f }, beside[3] = { 0.0f, 0.0f, 1.0f }, edge[3] = { -3.0f, 0.0f, 1.1f };
        check(looksAt(corners, before, to, 0.0f), "who looks at the middle of it looks at it");
        check(!looksAt(corners, before, off, 0.0f), "who looks past its side does not");
        check(!looksAt(corners, before, away, 0.0f), "who turns his back to it does not");
        check(!looksAt(corners, before, beside, 0.0f), "who looks along it does not");
        check(!looksAt(corners, before, edge, 0.0f) && looksAt(corners, before, edge, 0.1f), "a little beside it is near enough when one says so");
    }
    const float level[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 4, 2, 6, 1 };
    float       plain[4][3];
    cornersOf(Display(), level, plain);
    const float ahead[3] = { 4.0f, 2.0f, 9.0f }, back[3] = { 4.0f, 2.0f, 3.0f };
    check(isBefore(plain, ahead) && !isBefore(plain, back), "it is seen from where its object looks to");

    check(shownAt(1, 5.0f, 100.0) == 0 && shownAt(3, 5.0f, 0.0) == 0 && shownAt(3, 5.0f, 5.1) == 1 && shownAt(3, 5.0f, 14.9) == 2 && shownAt(3, 5.0f, 15.0) == 0 && shownAt(3, 0.0f, 9.0) == 0 && shownAt(3, 5.0f, -4.0) == 0, "one camera after the other");
    check(near(upFrom(90.0f, 1.0f), 1.570796f) && upFrom(90.0f, 16.0f / 9.0f) < 1.05f, "the field from top to foot");

    // What can be destroyed is not the object that the level has placed: the game puts one of its own there.
    Kept        kept;
    Kept::One   first, second;
    first.model = "Wall_Camera";
    first.name = "Gate";
    first.at[0] = 100.0f;
    second.model = "wall_camera";
    second.name = "Yard";
    second.at[0] = 100.8f;
    second.shows.push_back("Gate");
    kept.keep(first);
    kept.keep(second);
    const float there[3] = { 100.1f, 0.0f, 0.0f }, beside[3] = { 100.7f, 0.0f, 0.0f }, away[3] = { 103.0f, 0.0f, 0.0f };
    check(kept.find("wall_camera", there) && kept.find("wall_camera", there)->name == "Gate", "the name of a level goes to what the game puts in its place");
    check(kept.find("WALL_CAMERA", beside) && kept.find("WALL_CAMERA", beside)->name == "Yard" && kept.find("wall_camera", beside)->shows.size() == 1, "to the nearest, with what it shows");
    check(!kept.find("wall_camera", away) && !kept.find("lamp", there), "not to one farther than a metre or of another kind");
    first.name = "Door";
    kept.keep(first);
    check(kept.find("wall_camera", there)->name == "Door", "the last word counts");
    kept.clear();
    check(!kept.find("wall_camera", there), "and nothing of the level before");

    std::printf("camera book: %d checks, %d failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
