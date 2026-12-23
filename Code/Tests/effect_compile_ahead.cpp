// [TEMP] Content-free checks of the effects compiled ahead (RendDX9/Ra/EffectCompileAhead.h): a compiler
// made of rules on the source text, no renderer, shader or D3DX.
#include "../BF2/RendDX9/Ra/EffectCompileAhead.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <set>

using namespace dice::hfe::dx9rend::Ra;
namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}

typedef EffectCompileAhead::Effect Effect;
typedef EffectCompileAhead::Compiler Compiler;

std::string text(int number)
{
    char digits[16];
    std::snprintf(digits, sizeof(digits), "%d", number);
    return digits;
}

std::atomic<int> compilations(0);

// Counts the compilers, and the calls and the end on another thread than the one that made them.
std::atomic<int> compilers(0), strangers(0);
struct Instance
{
    std::thread::id thread;
    Instance() : thread(std::this_thread::get_id()) { ++compilers; }
    ~Instance() { use(); --compilers; }
    void use() const { if (thread != std::this_thread::get_id()) ++strangers; }
};

// The source is a number. Its first `number % 5` profiles are refused, and 4 stands for all four of them.
Compiler makeNumberCompiler()
{
    const std::shared_ptr<Instance> instance = std::make_shared<Instance>();
    return [instance](const std::string& source, const EffectProfile& profile, std::string& bytecode)
    {
        instance->use();
        ++compilations;
        const int number = std::atoi(source.c_str());
        std::this_thread::sleep_for(std::chrono::microseconds(number % 7 * 100));
        if (profile.vs * 2 + profile.ps < number % 5)
            return EffectCompileAhead::Refused;
        bytecode = source + "/" + text(profile.vs) + text(profile.ps);
        return EffectCompileAhead::Accepted;
    };
}

std::vector<EffectProfile> fourProfiles()
{
    const EffectProfile profiles[] = { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } };
    return std::vector<EffectProfile>(profiles, profiles + 4);
}

std::vector<Effect> numbered(int count)
{
    std::vector<Effect> effects;
    for (int i = 0; i < count; ++i)
    {
        const Effect effect = { "effect" + text(i), "key", text(i) };
        effects.push_back(effect);
    }
    return effects;
}

// The bytecode of the first profile that was not refused, or "refused", or "unknown" when the caller has
// to compile, and the number of refused profiles before it.
std::string outcome(const CompiledEffect& effect)
{
    const std::vector<EffectProfile> profiles = fourProfiles();
    for (std::size_t i = 0; i < profiles.size(); ++i)
    {
        if (effect.wasRefused(profiles[i].vs, profiles[i].ps))
            continue;
        const std::string* const bytecode = effect.bytecodeFor(profiles[i].vs, profiles[i].ps);
        return (bytecode ? *bytecode : std::string("unknown")) + " after " + text(static_cast<int>(i));
    }
    return "refused";
}

std::string expected(int number)
{
    const char* const results[] = { "/00 after 0", "/01 after 1", "/10 after 2", "/11 after 3" };
    return number % 5 == 4 ? std::string("refused") : text(number) + results[number % 5];
}

void finish(EffectCompileAhead& ahead)
{
    while (ahead.busy())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}
}

int main()
{
    for (unsigned int threads = 1; threads <= 9; threads += 4)
    {
        bool right = true;
        {
            EffectCompileAhead ahead(numbered(200), fourProfiles(), &makeNumberCompiler, threads);
            for (int i = 0; i < 200; ++i)
                right = right && outcome(ahead.take("effect" + text(i), "key")) == expected(i);
        }
        check(right, "every effect has its own result");
        check(compilers == 0 && strangers == 0, "a compiler stays on the thread that made it");
    }

    {
        compilations = 0;
        EffectCompileAhead ahead(numbered(10), fourProfiles(), &makeNumberCompiler, 4);
        finish(ahead);
        bool right = true;
        for (int i = 9; i >= 0; --i)
            right = right && outcome(ahead.take("effect" + text(i), "key")) == expected(i);
        check(right, "finished results can be taken in any order");
        check(compilations == 28, "each profile is tried once, up to the first that is accepted");
        check(outcome(ahead.take("effect3", "key")) == "unknown after 0", "a result is taken once");
        check(ahead.report().find("10 effects compiled ahead by") == 0
              && ahead.report().find("; 10 ready, 0 waited for (0.00 s), 0 left") != std::string::npos,
              "the report counts them");
    }

    {
        // One that starts later, and one whose compiler has to ask another: it is told so with every profile.
        std::vector<Effect> effects = numbered(3);
        effects[1].firstPs = 1;
        effects[2].unsure = true;
        std::atomic<int> told(0), asked(0);
        EffectCompileAhead ahead(effects, fourProfiles(), [&told, &asked]
        {
            return Compiler([&told, &asked](const std::string& source, const EffectProfile& profile, std::string& bytecode)
            {
                ++asked;
                if (profile.unsure)
                    ++told;
                if (profile.unsure && profile.vs * 2 + profile.ps < 2)
                    return EffectCompileAhead::Refused;
                bytecode = source + "/" + text(profile.vs) + text(profile.ps);
                return EffectCompileAhead::Accepted;
            });
        }, 1);
        finish(ahead);
        check(outcome(ahead.take("effect0", "key")) == "0/00 after 0", "an effect that is known starts at the first profile");
        check(*ahead.take("effect1", "key").bytecodeFor(0, 1) == "1/01", "or at the one that it is known to end in");
        check(outcome(ahead.take("effect2", "key")) == "2/10 after 2" && told == 3 && asked == 5, "the compiler knows which to ask for");
    }

    {
        EffectCompileAhead ahead(numbered(3), fourProfiles(), &makeNumberCompiler, 2);
        check(ahead.has("effect1") && ahead.has("effect1", "key") && !ahead.has("effect1", "other")
              && !ahead.has("effect7"), "an effect is known by its name and its key");
        check(outcome(ahead.take("effect1", "other")) == "unknown after 0", "another key has no result");
        check(outcome(ahead.take("effect7", "key")) == "unknown after 0", "another name has no result");
        check(ahead.wait("effect7", 1000), "and is not waited for");
        check(ahead.has("effect1", "key"), "asking with another key takes nothing");
        ahead.take("effect1", "key");
        check(!ahead.has("effect1") && ahead.size() == 3, "a taken effect is gone");
    }

    {
        std::mutex gate;
        gate.lock();
        EffectCompileAhead ahead(numbered(6), fourProfiles(), [&gate]() -> Compiler
            {
                return [&gate](const std::string&, const EffectProfile&, std::string&)
                {
                    std::lock_guard<std::mutex> wait(gate);
                    return EffectCompileAhead::Refused;
                };
            }, 1);
        check(!ahead.wait("effect0", 5) && !ahead.wait("effect4", 5),
              "a wait ends in time, for an effect being compiled and for one after it");
        gate.unlock();
        check(outcome(ahead.take("effect4", "key")) == "refused", "an effect is waited for until its turn");
        check(ahead.wait("effect4", 1000), "and no longer once it was taken");
    }

    {
        std::atomic<int> made(0);
        const EffectCompileAhead::CompilerMaker oneOnly = [&made]() -> Compiler
            {
                if (++made == 1)
                    return Compiler();
                if (made == 2)
                    throw std::bad_alloc();
                return makeNumberCompiler();
            };
        EffectCompileAhead some(numbered(50), fourProfiles(), oneOnly, 3);
        check(outcome(some.take("effect1", "key")) == expected(1), "one worker with a compiler is enough");

        EffectCompileAhead none(numbered(50), fourProfiles(), [] { return Compiler(); }, 3);
        check(outcome(none.take("effect0", "key")) == "unknown after 0"
              && outcome(none.take("effect49", "key")) == "unknown after 0",
              "without any, the caller compiles");
        check(none.report().find("by 0 compilers; 0 ready, ") != std::string::npos
              && none.report().find(" 2 left") != std::string::npos, "and the report says so");
    }

    {
        EffectCompileAhead ahead(numbered(3), fourProfiles(), []() -> Compiler
            {
                return [](const std::string& source, const EffectProfile& profile, std::string& bytecode)
                {
                    if (profile.vs == 0)
                        return EffectCompileAhead::Refused;
                    bytecode = "partial";
                    if (source == "1")
                        throw std::bad_alloc();
                    return source == "2" ? EffectCompileAhead::Unknown : EffectCompileAhead::Refused;
                };
            }, 3);
        check(outcome(ahead.take("effect0", "key")) == "refused", "all profiles refused");
        check(outcome(ahead.take("effect1", "key")) == "unknown after 2",
              "a compiler that runs out of memory leaves the rest to the caller");
        check(outcome(ahead.take("effect2", "key")) == "unknown after 2", "and so does one without an answer");
    }

    {
        compilations = 0;
        {
            EffectCompileAhead ahead(numbered(500), fourProfiles(), &makeNumberCompiler, 4);
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        check(compilations < 500, "ending a batch does not wait for the effects that are not started");
        check(compilers == 0, "and ends its compilers");
    }

    {
        const int rounding = std::fegetround();
        std::fesetround(FE_UPWARD);
        std::atomic<int> other(0);
        {
            EffectCompileAhead ahead(numbered(8), fourProfiles(), [&other]() -> Compiler
                {
                    return [&other](const std::string&, const EffectProfile&, std::string&)
                    {
                        if (std::fegetround() != FE_UPWARD)
                            ++other;
                        return EffectCompileAhead::Refused;
                    };
                }, 4);
            finish(ahead);
        }
        std::fesetround(rounding);
        check(other == 0, "the workers compute like the thread that made the batch");
    }

    {
        EffectCompileAhead none(std::vector<Effect>(), fourProfiles(), &makeNumberCompiler);
        check(!none.busy() && outcome(none.take("effect0", "key")) == "unknown after 0", "an empty batch");
    }

    std::printf("effect_compile_ahead: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
