// [CHOSEN, not recovered] docs/bot-snipers.md: the rules, without the engine.
#undef NDEBUG
#include "../BF2/AI/AIDLL/AI/Brain/SniperRules.h"
#include <cassert>
#include <cstdio>
#include <random>

using namespace dice::hfe::ai::brain;
using dice::hfe::Vec3;

namespace {

std::mt19937 dice_(7);
float draw() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(dice_); }

// The share of first shots that hit a man who stands there, or one who runs across at five metres a second.
float hits(float accuracy, float away, float speed)
{
    const SniperHand hand = handAt(accuracy);
    const bool head = goesForHead(hand, away, speed);
    int hit = 0;
    const int shots = 40000;
    for (int i = 0; i < shots; ++i)
    {
        const float x = strays(draw(), draw()) * hand.still * 0.001f * away + strays(draw(), draw()) * hand.lead * speed;
        const float y = strays(draw(), draw()) * hand.still * 0.001f * away + (head ? 1.5f : 1.15f);
        // The capsules a bullet is tested against: the head 7 cm round, the trunk with its arms 19 to each side.
        hit += (y > 0.0f && y < 1.40f && std::fabs(x) < 0.19f) || (y >= 1.40f && y < 1.62f && std::fabs(x) < 0.085f) ? 1 : 0;
    }
    return static_cast<float>(hit) / shots;
}

} // namespace

int main()
{
    std::setvbuf(stdout, 0, _IONBF, 0);
    int checks = 0;
#define CHECK(x) do { assert(x); ++checks; } while (0)

    // What Ryan was promised: the first shot at a man who stands 150 m away, and at one who crosses 100 m away.
    const float levels[] = {0.20f, 0.60f, 0.80f, 0.93f, 1.00f}, stands[] = {0.30f, 0.45f, 0.65f, 0.80f, 0.95f}, runs[] = {0.10f, 0.20f, 0.35f, 0.55f, 0.75f};
    for (int i = 0; i < 5; ++i)
    {
        const float still = hits(levels[i], 150.0f, 0.0f), crossing = hits(levels[i], 100.0f, 5.0f);
        std::printf("accuracy %.2f: stands %.0f%% of %.0f, crosses %.0f%% of %.0f, aims %.1f s\n", levels[i], still * 100, stands[i] * 100, crossing * 100,
                    runs[i] * 100, handAt(levels[i]).aims);
        CHECK(std::fabs(still - stands[i]) < 0.06f);
        CHECK(std::fabs(crossing - runs[i]) < 0.07f);
        CHECK(i == 0 || (handAt(levels[i]).aims < handAt(levels[i - 1]).aims && handAt(levels[i]).still < handAt(levels[i - 1]).still));
    }
    CHECK(handAt(-1.0f).aims == 4.0f && handAt(5.0f).aims == 0.9f);
    CHECK(goesForHead(handAt(1.0f), 160.0f, 0.0f) && !goesForHead(handAt(0.8f), 150.0f, 0.0f) && goesForHead(handAt(0.8f), 25.0f, 0.0f));
    CHECK(!goesForHead(handAt(1.0f), 100.0f, 5.0f));
    CHECK(aimsFor(handAt(1.0f), 150.0f, 0) < 1.0f && aimsFor(handAt(1.0f), 150.0f, 1) < aimsFor(handAt(1.0f), 150.0f, 0));
    CHECK(aimsFor(handAt(0.6f), 40.0f, 0) < aimsFor(handAt(0.6f), 150.0f, 0));
    CHECK(corrects(1) < corrects(0) && corrects(5) < corrects(1));

    // Ahead of him, and above him.
    const Vec3 from = {0.0f, 10.0f, 0.0f}, to = {0.0f, 1.0f, 200.0f}, still = {0.0f, 0.0f, 0.0f}, across = {5.0f, 0.0f, 0.0f};
    const Aimed one = aimsAhead(from, to, still, 800.0f, 9.8f, 0.0f, 0.0f), other = aimsAhead(from, to, across, 800.0f, 9.8f, 0.05f, 0.0f);
    CHECK(std::fabs(one.seconds - 0.25f) < 0.01f && std::fabs(one.at.y - 1.0f - 0.306f) < 0.02f && one.at.x == 0.0f);
    CHECK(std::fabs(other.at.x - 5.0f * 0.30f) < 0.02f);
    CHECK(aimsAhead(from, to, across, 0.0f, 9.8f, 0.0f, 0.0f).at.x == 0.0f);

    // A window that looks onto the flag, before a bare roof, before a hill; nothing without a view.
    NestFacts window;
    window.away = 110.0f;
    window.high = 7.0f;
    window.seen = 0.8f;
    window.open = 0.2f;
    window.roof = window.low = true;
    NestFacts roof = window;
    roof.open = 0.9f;
    roof.roof = roof.low = false;
    NestFacts hill = roof;
    hill.high = 1.5f;
    CHECK(nestWorth(window, 60, 200) > nestWorth(roof, 60, 200) && nestWorth(roof, 60, 200) > nestWorth(hill, 60, 200) && nestWorth(hill, 60, 200) > 0.0f);
    roof.seen = 0.1f;
    CHECK(nestWorth(roof, 60, 200) == 0.0f);
    window.away = 40.0f;
    CHECK(nestWorth(window, 60, 200) == 0.0f);
    // On his way he stops for nobody who can shoot back: only for one far off, while nobody fires at him.
    CHECK(aimsOnTheWay(120.0f, 0.0f) && !aimsOnTheWay(40.0f, 0.0f) && !aimsOnTheWay(120.0f, 0.3f) && aimsOnTheWay(-1.0f, 0.0f));
    // The way there: half of them were shot on it. A nest that is a little worse, behind a wall all the way, is the better one.
    CHECK(routeWorth(0.0f) == 1.0f && routeWorth(6.0f) == 1.0f && routeWorth(60.0f) < 0.35f && routeWorth(200.0f) > 0.2f);
    CHECK(0.5f * routeWorth(5.0f) > 0.8f * routeWorth(45.0f) && 0.8f * routeWorth(15.0f) > 0.5f * routeWorth(0.0f));
    CHECK(nestFor(0.8f, 60.0f, 1.0f) > nestFor(0.8f, 200.0f, 1.0f) && nestFor(0.8f, 60.0f, 1.0f) > nestFor(0.8f, 60.0f, -1.0f));

    // On flat ground only behind something, and rather up on a roof.
    NestFacts lair;
    lair.away = 110.0f;
    lair.high = 0.0f;
    lair.seen = 0.6f;
    lair.open = 0.5f;
    lair.lair = true;
    CHECK(nestWorth(lair, 60, 200) == 0.0f);
    lair.low = true;
    CHECK(nestWorth(lair, 60, 200) > 0.2f && nestWorth(lair, 60, 200) < 0.45f);

    // Where his squad goes, before a flag of theirs, before one of ours where nobody is; many of them make a place worth it.
    GroundFacts order, theirs, ours;
    order.order = true;
    ours.ours = true;
    // The higher the better, up to a tower's height; and a roof over a flag of ours only from a height that is worth the climb.
    NestFacts low;
    low.seen = 0.6f;
    low.away = 110.0f;
    low.open = 0.3f;
    low.low = true;
    NestFacts tall = low;
    low.high = 6.0f;
    tall.high = 15.0f;
    CHECK(nestWorth(tall, 60, 200) > nestWorth(low, 60, 200) + 0.02f);
    CHECK(towerWorth(3.0f) == 0.0f && towerWorth(8.0f) > 0.3f && towerWorth(20.0f) > towerWorth(8.0f));
    CHECK(groundWorth(order) > groundWorth(theirs) && groundWorth(theirs) > groundWorth(ours));
    ours.enemies = 3;
    CHECK(groundWorth(ours) > groundWorth(theirs));

    // He stays under a few rounds, and as long as somebody shows himself; he goes when they have found him for good.
    NestStay stay;
    stay.shots = 2;
    stay.hot = 2.0;
    CHECK(nestEnds(stay) == NestStays);
    stay.hot = 6.0;
    CHECK(nestEnds(stay) == NestFound);
    stay.hot = 0.0;
    stay.lost = 0.5f;
    CHECK(nestEnds(stay) == NestFound);
    stay.lost = 0.0f;
    stay.shots = 5;
    CHECK(nestEnds(stay) == NestStays);                 // nobody has noticed
    stay.sinceHot = 4.0;
    CHECK(nestEnds(stay) == NestEnough);
    stay = NestStay();
    stay.quiet = 45.0;
    CHECK(nestEnds(stay) == NestStays);
    stay.elsewhere = true;
    CHECK(nestEnds(stay) == NestQuiet);

    // Nobody follows a car at 300 metres with his scope; whom he has in it he keeps, as long as he can hit him.
    CHECK(canFollow(true, 5.0f) && !canFollow(true, 12.0f) && canFollow(false, 1.0f) && !canFollow(false, 6.0f));
    CHECK(keepsMark(0.2, 0.1) && !keepsMark(1.0, 0.1) && !keepsMark(0.2, 1.5));

    // The head is small, the chest is not.
    CHECK(pressesWithin(true, 100.0f) < 0.07f && pressesWithin(false, 100.0f) > 0.1f && pressesWithin(false, 100.0f) < 0.15f);

    // Every cell once, and no corner of the map left for the end.
    {
        const int all = 51 * 51, stride = strideOf(all);
        std::vector<int> seen(all, 0);
        int half = 0;
        for (int i = 0; i < all; ++i)
        {
            const int cell = scattered(i, stride, all);
            ++seen[cell];
            half += i < all / 4 && cell < all / 2 ? 1 : 0;
        }
        CHECK(*std::min_element(seen.begin(), seen.end()) == 1 && *std::max_element(seen.begin(), seen.end()) == 1);
        CHECK(half > all / 10 && half < all * 3 / 20);
    }

    CHECK(snipersWanted(3, 32) == 3 && snipersWanted(3, 16) == 2 && snipersWanted(3, 8) == 1 && snipersWanted(3, 2) == 0 && snipersWanted(0, 32) == 0);
    CHECK(snipersWanted(6, 32) == 6 && snipersWanted(3, 64) == 3);

    // Whoever shoots before whoever stands there, another sniper before all; the one he has in his scope unless there is a good reason.
    MarkFacts man, sniper, gunner;
    sniper.sniper = sniper.shoots = true;
    gunner.gunner = gunner.shoots = true;
    CHECK(markWorth(sniper) > markWorth(gunner) && markWorth(gunner) > markWorth(man));
    MarkFacts same = man;
    same.same = true;
    CHECK(markWorth(same) > markWorth(man) && markWorth(sniper) > markWorth(same));
    MarkFacts runner = man;
    runner.speed = 6.0f;
    CHECK(markWorth(runner) < markWorth(man));

    // Onto a man who stands, then along with one who runs, whatever part of it the game turns in a frame.
    const float parts[] = {0.027f, 0.1f, 0.2f, 0.4f};
    for (int k = 0; k < 4; ++k)
    {
        Turning turning;
        turning.begin(0.1f);
        float off = 0.12f, worst = 0.0f;
        for (int frame = 0; frame < 150; ++frame)
        {
            const float moves = frame < 60 ? 0.0f : 0.0017f;        // five metres a second, a hundred metres away
            off += moves - turning.asks(off, moves, 1.0f) * parts[k];
            if ((frame > 35 && frame < 60) || frame > 85)
                worst = std::max(worst, std::fabs(off));
        }
        std::printf("turns %.3f a frame: at most %.2f thousandths off, takes it for %.3f\n", parts[k], worst * 1000.0f, turning.rate);
        CHECK(worst < 0.0012f);
    }

    // The rifle follows what he asks for one to three frames late, and turns by a part of it that he has to find out: no shaking for all that.
    int most = 0;
    float furthest = 0.0f;
    for (int late = 1; late <= 3; ++late)
        for (int k = 0; k < 5; ++k)
            for (int guess = 0; guess < 2; ++guess)
            {
                const float part[] = {0.03f, 0.06f, 0.1f, 0.17f, 0.25f};
                Turning turning;
                turning.begin(guess ? 0.2f : 0.1f);
                float off = 0.5f, asked[4] = {0.0f, 0.0f, 0.0f, 0.0f}, before = 0.0f;
                int back = 0;
                for (int frame = 0; frame < 180; ++frame)
                {
                    for (int i = 3; i > 0; --i)
                        asked[i] = asked[i - 1];
                    asked[0] = turning.asks(off, 0.0f, 1.0f);
                    const float turned = asked[late - 1] * part[k];
                    off -= turned;
                    if (std::fabs(turned) > 0.0015f)
                    {
                        back += turned * before < 0.0f ? 1 : 0;
                        before = turned;
                    }
                    if (frame > 90)
                        furthest = std::max(furthest, std::fabs(off));
                }
                most = std::max(most, back);
            }
    std::printf("late: to and fro %d times at most, %.2f thousandths off after three seconds\n", most, furthest * 1000.0f);
    CHECK(most <= 2 && furthest < 0.002f);

    // The rifles of the original game, of AIX, and what is none.
    CHECK(isHisRifle(false, true, 125.0f, 5) && isHisRifle(false, true, 125.0f, 10) && isHisRifle(true, false, 60.0f, 30) && isHisRifle(false, false, 200.0f, 5));
    CHECK(!isHisRifle(false, true, 80.0f, 30) && !isHisRifle(false, true, 125.0f, 100) && !isHisRifle(false, false, 125.0f, 10));

    std::printf("bot_sniper: %d checks\n", checks);
    return 0;
}
