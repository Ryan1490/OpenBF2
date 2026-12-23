// The career of a player in the matches of his own computer (Game/Career/Career.h). Content-free.
#include "../BF2/Game/Career/Career.h"

#include <cstdio>

using namespace dice::hfe::career;

namespace {

int s_failed = 0;

void check(bool good, const char* what)
{
    if (good)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

Numbers told(long points, long kills, long deaths)
{
    Numbers now;
    now.points = points;
    now.kills = kills;
    now.deaths = deaths;
    return now;
}

void ranks()
{
    const Rules rules;
    check(rankOf(rules, 0) == 0 && rankOf(rules, 149) == 0 && rankOf(rules, 150) == 1 && rankOf(rules, 2499) == 3 && rankOf(rules, 2500) == 4, "the ranks of the original game");
    check(rankOf(rules, 100000000) == 21 && pointsOf(rules, 22) == -1 && pointsOf(rules, 5) == 5000, "the last one, and none after it");
    bool grows = true;
    for (int rank = 1; rank < kRanks; ++rank)
        grows = grows && rules.points[rank] > rules.points[rank - 1];
    check(grows, "each takes more than the one below it");

    Rules own;
    std::vector<std::string> complaints;
    readRules("rem of a mod\r\nCareer.rank 1 10\nCareer.rank 2 5\nCareer.unlocks 1 2\nCareer.points 200\nCareer.rank 40 3\nsomething\n", own, complaints);
    check(own.points[1] == 10 && own.points[2] == 11 && own.unlocks[1] == 2 && own.share == 200, "a mod has its own");
    check(complaints.size() == 2, "and is told what cannot be read");
}

void weapons()
{
    const Rules rules;
    Record record;
    check(toOpen(rules, record) == 0 && !open(rules, record, 0, 1), "a private has nothing to open");
    record.all.points = 800;                // Corporal: two
    check(toOpen(rules, record) == 2, "one for each rank from Lance Corporal on");
    check(open(rules, record, 3, 1) && record.levels[3] == 1 && toOpen(rules, record) == 1, "a class of his choice");
    check(!open(rules, record, 3, 1), "that class has no other");
    check(!open(rules, record, 7, 5) && !open(rules, record, -1, 5), "there is no such class");
    check(open(rules, record, 3, 2) && !open(rules, record, 0, 1), "its second one, and then he has none left");
}

void file()
{
    Record record;
    record.all = told(5120, 900, 500);
    record.all.seconds = 82800.0;
    record.rounds = 41;
    record.won = 22;
    record.best = 260;
    record.levels[6] = 2;
    Record again;
    check(read(write(record), again) && again == record, "what is written is read");
    Record kept = record;
    check(!read("", kept) && !read("OpenBF2 graphics 1\nend\n", kept) && kept == record, "another file changes nothing");
    const std::string half = write(record).substr(0, write(record).size() - 8);
    check(!read(half, kept) && kept == record, "nor does half of one");
    check(read("OpenBF2 career 1\r\npoints 12\r\nfuture 3 4\r\npoints -5\r\nend\r\n", again) && again.all.points == 12, "lines of a later version and wrong ones are skipped");
}

void counting()
{
    Meter meter;
    check(meter.take(told(40, 5, 2), 1.0) == Numbers(), "what was there before he looked is not his");
    Numbers more = meter.take(told(44, 7, 2), 1.0);
    check(more.points == 4 && more.kills == 2 && more.deaths == 0 && more.seconds == 1.0, "what has come since");
    more = meter.take(told(40, 7, 2), 1.0);
    check(more.points == -4 && more.kills == 0, "points can be taken from him");
    check(meter.round().points == 0 && meter.round().kills == 2, "the round, so far");
    more = meter.take(told(2, 1, 0), 1.0);
    check(more.points == 2 && more.kills == 1 && meter.round().points == 2, "another round begins at nothing");
    more = meter.take(told(2, 1, 0), 600.0);
    check(more.seconds == 5.0, "a load is no time in a match");
    meter.begins();
    check(meter.take(told(9, 9, 9), 1.0) == Numbers() && meter.round() == Numbers(), "nor is what another match has left");

    Numbers all = told(3, 1, 1);
    all.add(told(-10, 1, 0));
    check(all.points == 0 && all.kills == 2, "nobody has less than nothing");
}

} // anonymous namespace

int main()
{
    ranks();
    weapons();
    file();
    counting();
    std::printf(s_failed ? "career: %d check(s) failed\n" : "career: all checks passed\n", s_failed);
    return s_failed != 0;
}
