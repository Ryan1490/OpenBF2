// [CHOSEN, not recovered] See HudExpression.h.
#include "HudExpression.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const double kNever = 1.0e6;                // seconds since something that has not been
const double kPi = 3.14159265358979323846;
const int    kDeepest = 64;                 // of brackets within brackets

enum Op
{
    Number, Read, Same, Other, Not, Minus, Mul, Div, Mod, Add, Sub, Less, LessEqual, Greater, GreaterEqual, Equal, NotEqual, And, Or, Choice, Call, Now
};

enum Call_
{
    Min, Max, Abs, Round, Floor, Ceil, Sqrt, Sin, Cos, Deg, Rad, Clamp, Part_, Mix, Smooth, Hold, Delay, Changed, Blink, Wave, Noise, Since
};

std::string lowered(std::string text)
{
    for (char& one : text)
        one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    return text;
}

int apart(const std::string& a, const std::string& b)      // how many letters lie between two names
{
    std::vector<int> row(b.size() + 1);
    for (size_t j = 0; j < row.size(); ++j)
        row[j] = static_cast<int>(j);
    for (size_t i = 1; i <= a.size(); ++i)
    {
        int corner = row[0];
        row[0] = static_cast<int>(i);
        for (size_t j = 1; j <= b.size(); ++j)
        {
            const int above = row[j];
            row[j] = std::min(std::min(above, row[j - 1]) + 1, corner + (a[i - 1] == b[j - 1] ? 0 : 1));
            corner = above;
        }
    }
    return row.back();
}

std::string narrow(const wchar_t* text)
{
    std::string out;
    for (; text && *text; ++text)
    {
        std::uint32_t one = static_cast<std::uint32_t>(*text);
        if (one >= 0xD800 && one < 0xDC00 && text[1] >= 0xDC00 && text[1] < 0xE000)
            one = 0x10000 + ((one - 0xD800) << 10) + (static_cast<std::uint32_t>(*++text) - 0xDC00);
        if (one < 0x80)
            out += static_cast<char>(one);
        else if (one < 0x800)
            (out += static_cast<char>(0xC0 | one >> 6)) += static_cast<char>(0x80 | (one & 63));
        else if (one < 0x10000)
            ((out += static_cast<char>(0xE0 | one >> 12)) += static_cast<char>(0x80 | (one >> 6 & 63))) += static_cast<char>(0x80 | (one & 63));
        else
            (((out += static_cast<char>(0xF0 | one >> 18)) += static_cast<char>(0x80 | (one >> 12 & 63))) += static_cast<char>(0x80 | (one >> 6 & 63))) += static_cast<char>(0x80 | (one & 63));
    }
    return out;
}

} // anonymous namespace

std::string wordsOf(const Source& source)
{
    if (!source.at)
        return std::string();
    if (source.kind == Source::Text)
    {
        const char* const text = *static_cast<const char* const*>(source.at);
        return text ? text : "";
    }
    return source.kind == Source::WideText ? narrow(*static_cast<const wchar_t* const*>(source.at)) : std::string();
}

static Lexicon s_lexicon = nullptr;
void readWith(Lexicon lexicon) { s_lexicon = lexicon; }

bool isTextName(const std::string& words)
{
    bool below = false;
    for (const char one : words)                        // such a name is letters, digits and at least one _
    {
        if (one == '_')
            below = true;
        else if (!((one >= 'A' && one <= 'Z') || (one >= 'a' && one <= 'z') || (one >= '0' && one <= '9')))
            return false;
    }
    return below;
}

bool hasKeys(const std::string& words) { return words.find("#PI") != std::string::npos || words.find("#GI") != std::string::npos; }

std::string spoken(const std::string& words) { return s_lexicon && (isTextName(words) || hasKeys(words)) ? s_lexicon(words) : words; }

const std::vector<Function>& functions()
{
    static const std::vector<Function> all = {
        { "min", "a, b, ...", 2, 8, "the least of them" },
        { "max", "a, b, ...", 2, 8, "the greatest of them" },
        { "abs", "x", 1, 1, "without its sign" },
        { "round", "x", 1, 1, "the nearest whole number" },
        { "floor", "x", 1, 1, "the whole number below" },
        { "ceil", "x", 1, 1, "the whole number above" },
        { "sqrt", "x", 1, 1, "its root" },
        { "sin", "degrees", 1, 1, "its sine" },
        { "cos", "degrees", 1, 1, "its cosine" },
        { "deg", "radians", 1, 1, "in degrees" },
        { "rad", "degrees", 1, 1, "in radians" },
        { "clamp", "x, least, most", 3, 3, "no less and no more than that" },
        { "part", "x, from, to", 3, 3, "how far x has come from the one to the other: 0 to 1" },
        { "mix", "a, b, part", 3, 3, "a at 0, b at 1, and between them" },
        { "smooth", "x, seconds", 2, 2, "follows x and is there after that time" },
        { "hold", "condition, seconds", 2, 2, "stays true for that long after it has ended" },
        { "delay", "condition, seconds", 2, 2, "true only when it has lasted for so long" },
        { "changed", "x, seconds", 1, 2, "true for so long after x has become another one" },
        { "blink", "seconds", 1, 1, "1 and 0, once in that time" },
        { "wave", "seconds", 1, 1, "from 0 to 1 and back in that time" },
        { "noise", "times", 1, 1, "another number between -1 and 1 so many times in a second" },
        { "since", "event", 1, 1, "seconds since that event" },
    };
    return all;
}

struct Expression::Step
{
    Op               op = Number;
    int              a = -1, b = -1, c = -1;
    double           number = 0.0;
    Source           source, second;        // of words: the other side, or `words`
    std::string      words;
    Call_            call = Min;
    std::vector<int> wants;
    double           kept = 0.0, since = 0.0, when = -1.0;      // what a function keeps over time; when it was last asked, -1: never
};

class Reader
{
public:
    Reader(const std::string& text, const Names& names, std::string& error, int& at, bool words)
        : m_text(text), m_names(names), m_error(error), m_wrong(at), m_words(words) {}

    std::unique_ptr<Expression> read()
    {
        m_out.reset(new Expression);
        m_out->m_text = m_text;
        m_error.clear();
        m_wrong = -1;
        skip();
        if (m_at >= m_text.size())
            fail("there is nothing to calculate");
        const int first = m_error.empty() ? choice() : -1;
        skip();
        if (m_error.empty() && m_at < m_text.size())
            strange();
        if (!m_error.empty())
            return nullptr;
        m_out->m_first = chosen(first);
        if (m_error.empty() && !m_out->m_said.empty() && !m_onlyWords)
            fail("either all of it is words or none", 0);
        return m_error.empty() ? std::move(m_out) : nullptr;
    }

private:
    typedef Expression::Step Step;

    int fail(const std::string& what, size_t at)
    {
        if (m_error.empty())
        {
            m_error = what;
            m_wrong = static_cast<int>(at);
        }
        return -1;
    }
    int  fail(const std::string& what) { return fail(what, m_at); }
    void skip()
    {
        while (m_at < m_text.size() && std::isspace(static_cast<unsigned char>(m_text[m_at])))
            ++m_at;
    }
    int strange()
    {
        const char one = m_text[m_at];
        if (one == '=')
            return fail("two values are compared with ==");
        if (one == '&' || one == '|')
            return fail(std::string("two conditions are joined with ") + one + one);
        size_t end = m_at;
        while (end < m_text.size() && (std::isalnum(static_cast<unsigned char>(m_text[end])) || m_text[end] == '_'))
            ++end;
        return fail("\"" + m_text.substr(m_at, std::max<size_t>(1, end - m_at)) + "\" does not belong there");
    }
    bool sign(const char* what)
    {
        skip();
        const size_t length = std::strlen(what);
        if (m_text.compare(m_at, length, what) != 0)
            return false;
        // "<" is not the beginning of "<=", nor "!" of "!="
        if (length == 1 && std::strchr("<>!", what[0]) && m_at + 1 < m_text.size() && m_text[m_at + 1] == '=')
            return false;
        m_at += length;
        return true;
    }
    std::string peek() const                                 // the name that stands here
    {
        size_t end = m_at;
        if (end < m_text.size() && (std::isalpha(static_cast<unsigned char>(m_text[end])) || m_text[end] == '_'))
            while (end < m_text.size() && (std::isalnum(static_cast<unsigned char>(m_text[end])) || m_text[end] == '_'))
                ++end;
        return m_text.substr(m_at, end - m_at);
    }
    bool word(const char* what)
    {
        skip();
        if (lowered(peek()) != what)
            return false;
        m_at += std::strlen(what);
        return true;
    }
    int add(const Step& step)
    {
        m_out->m_steps.push_back(step);
        return static_cast<int>(m_out->m_steps.size()) - 1;
    }
    int add(Op op, int a, int b = -1, int c = -1)
    {
        a = number(a);
        if (op == Choice)
            b = chosen(b);
        else if (op != Not && op != Minus)
            b = number(b);
        if (op == Choice)
            c = chosen(c);
        if (!m_error.empty())
            return -1;
        Step step;
        step.op = op;
        step.a = a;
        step.b = b;
        step.c = c;
        return add(step);
    }
    bool isWords(int step) const { return step >= 0 && m_out->m_steps[step].op == Same && m_out->m_steps[step].a == -2; }
    int  number(int step)                                    // words are no number
    {
        if (isWords(step))
            return fail("words can only be compared, with == and !=");
        return m_error.empty() ? step : -1;
    }

    // What a choice can end in: a number, or, where words are wanted, those between quotes; their place in the list stands for them.
    int chosen(int step)
    {
        if (!m_words || !isWords(step))
        {
            const bool leaf = step >= 0 && !isWords(step) && m_out->m_steps[step].op != Choice;
            m_onlyWords = m_onlyWords && !leaf;
            return number(step);
        }
        Step said;
        said.number = static_cast<double>(m_out->m_said.size());
        m_out->m_said.push_back(m_out->m_steps[step].words);
        m_out->m_from.push_back(m_out->m_steps[step].source);           // the words of a variable, or none
        return add(said);
    }

    int choice()
    {
        if (++m_deep > kDeepest)
            return fail("this is too deep: too many brackets");
        const int asked = either();
        int       out = asked;
        if (m_error.empty() && sign("?"))
        {
            const int yes = choice();
            if (m_error.empty() && !sign(":"))
                fail("after \"?\" and a value there is \":\" and another one");
            const int no = m_error.empty() ? choice() : -1;
            out = m_error.empty() ? add(Choice, asked, yes, no) : -1;
        }
        --m_deep;
        return out;
    }
    int either()
    {
        int left = both();
        while (m_error.empty() && (sign("||") || word("or")))
        {
            const int right = both();
            left = m_error.empty() ? add(Or, left, right) : -1;
        }
        return left;
    }
    int both()
    {
        int left = alike();
        while (m_error.empty() && (sign("&&") || word("and")))
        {
            const int right = alike();
            left = m_error.empty() ? add(And, left, right) : -1;
        }
        return left;
    }
    int alike()
    {
        int left = order();
        while (m_error.empty())
        {
            const bool same = sign("=="), other = !same && sign("!=");
            if (!same && !other)
                break;
            const int right = order();
            if (!m_error.empty())
                return -1;
            if (isWords(left) || isWords(right))
            {
                if (!isWords(left) || !isWords(right))
                    return fail("words can only be compared with words");
                Step step = m_out->m_steps[left];
                const Step& next = m_out->m_steps[right];
                step.op = same ? Same : Other;
                step.a = -1;
                if (step.source.kind == Source::None)            // the variable to the left
                {
                    step.source = next.source;
                    if (next.source.kind == Source::None)
                        step.number = lowered(step.words) == lowered(next.words) ? 1.0 : 0.0;
                }
                else
                {
                    step.second = next.source;
                    step.words = next.words;
                }
                left = add(step);
            }
            else
                left = add(same ? Equal : NotEqual, left, right);
        }
        return left;
    }
    int order()
    {
        int left = sum();
        while (m_error.empty())
        {
            const Op op = sign("<=") ? LessEqual : sign(">=") ? GreaterEqual : sign("<") ? Less : sign(">") ? Greater : Number;
            if (op == Number)
                break;
            const int right = sum();
            left = m_error.empty() ? add(op, left, right) : -1;
        }
        return left;
    }
    int sum()
    {
        int left = product();
        while (m_error.empty())
        {
            const Op op = sign("+") ? Add : sign("-") ? Sub : Number;
            if (op == Number)
                break;
            const int right = product();
            left = m_error.empty() ? add(op, left, right) : -1;
        }
        return left;
    }
    int product()
    {
        int left = one();
        while (m_error.empty())
        {
            const Op op = sign("*") ? Mul : sign("/") ? Div : sign("%") ? Mod : Number;
            if (op == Number)
                break;
            const int right = one();
            left = m_error.empty() ? add(op, left, right) : -1;
        }
        return left;
    }
    int one()
    {
        if (!m_error.empty())
            return -1;
        if (++m_deep > kDeepest)
            return fail("this is too deep: too many brackets");
        const int out = single();
        --m_deep;
        return out;
    }
    int single()
    {
        if (sign("!") || word("not"))
        {
            const int of = one();
            return m_error.empty() ? add(Not, of) : -1;
        }
        if (sign("-"))
        {
            const int of = one();
            return m_error.empty() ? add(Minus, of) : -1;
        }
        if (sign("("))
        {
            const int inside = choice();
            if (m_error.empty() && !sign(")"))
                return fail("a \")\" is missing");
            return m_error.empty() ? inside : -1;
        }
        skip();
        if (m_at >= m_text.size())
            return fail("the calculation ends where a value should be");
        const char first = m_text[m_at];
        if (std::isdigit(static_cast<unsigned char>(first)) || first == '.')
            return constant();
        if (first == '\'')
            return quoted();
        const std::string name = peek();
        if (name.empty())
            return strange();
        return named(name);
    }
    int constant()
    {
        size_t end = m_at;
        while (end < m_text.size() && (std::isdigit(static_cast<unsigned char>(m_text[end])) || m_text[end] == '.'))
            ++end;
        const std::string digits = m_text.substr(m_at, end - m_at);
        if (digits == "." || std::count(digits.begin(), digits.end(), '.') > 1)
            return fail("\"" + digits + "\" is no number");
        // not strtod: its point depends on the language of the system
        double whole = 0.0, part = 0.0, scale = 1.0;
        bool   point = false;
        for (const char digit : digits)
            if (digit == '.')
                point = true;
            else if (point)
                part = part * 10.0 + (digit - '0'), scale *= 10.0;
            else
                whole = whole * 10.0 + (digit - '0');
        m_at = end;
        Step step;
        step.number = whole + part / scale;
        return add(step);
    }
    int quoted()
    {
        const size_t end = m_text.find('\'', m_at + 1);
        if (end == std::string::npos)
            return fail("the second ' of these words is missing");
        Step step;
        step.op = Same;
        step.a = -2;                                         // words alone: until they are compared
        step.words = m_text.substr(m_at + 1, end - m_at - 1);
        m_at = end + 1;
        return add(step);
    }
    int named(const std::string& name)
    {
        const size_t begin = m_at;
        m_at += name.size();
        const std::string low = lowered(name);
        Step step;
        if (low == "true" || low == "false")
        {
            step.number = low == "true" ? 1.0 : 0.0;
            return add(step);
        }
        skip();
        if (m_at < m_text.size() && m_text[m_at] == '(')
            return call(low, name, begin);
        const Source source = m_names.find(name);
        if (source.kind == Source::None && low == "time")
        {
            step.op = Now;
            return add(step);
        }
        if (source.kind == Source::None)
        {
            const std::string meant = m_names.meant(name);
            return fail("there is no variable \"" + name + "\"" + (meant.empty() ? "" : "; is it \"" + meant + "\"?"), begin);
        }
        if (source.kind == Source::Event)
            return fail("\"" + name + "\" is an event: since(" + name + ") tells how long ago it was", begin);
        if (source.kind == Source::Constant)
        {
            step.number = source.fixed;
            return add(step);
        }
        use(name);
        step.source = source;
        step.op = Read;
        if (source.kind == Source::Text || source.kind == Source::WideText)
        {
            step.op = Same;
            step.a = -2;
        }
        return add(step);
    }
    int call(const std::string& low, const std::string& name, size_t begin)
    {
        const std::vector<Function>& all = functions();
        size_t which = 0;
        while (which < all.size() && low != all[which].name)
            ++which;
        if (which == all.size())
        {
            size_t best = 0;
            for (size_t i = 1; i < all.size(); ++i)
                if (apart(low, all[i].name) < apart(low, all[best].name))
                    best = i;
            return fail("there is no \"" + name + "(\"" + (apart(low, all[best].name) <= 2 ? "; is it \"" + std::string(all[best].name) + "(\"?" : ""), begin);
        }
        const Function& function = all[which];
        const std::string form = std::string(function.name) + "(" + function.wants + ")";
        ++m_at;                                              // the bracket
        Step step;
        step.op = Call;
        step.call = static_cast<Call_>(which);
        if (step.call == Since)
        {
            skip();
            const std::string event = peek();
            const Source source = event.empty() ? Source() : m_names.find(event);
            if (source.kind != Source::Event)
                return fail(form + " wants the name of an event" + (event.empty() ? "" : ", and \"" + event + "\" is none"));
            m_at += event.size();
            step.source = source;
            use(event);
        }
        else
        {
            skip();
            if (m_at < m_text.size() && m_text[m_at] != ')')
                do
                {
                    const int value = number(choice());
                    if (!m_error.empty())
                        return -1;
                    step.wants.push_back(value);
                } while (sign(","));
            const int count = static_cast<int>(step.wants.size());
            if (count < function.least || count > function.most)
                return fail("it is " + form, begin);
        }
        if (!sign(")"))
            return fail("a \")\" is missing after " + form);
        return add(step);
    }
    void use(const std::string& name)
    {
        std::vector<std::string>& uses = m_out->m_uses;
        if (std::find(uses.begin(), uses.end(), name) == uses.end())
            uses.push_back(name);
    }

    const std::string&          m_text;
    const Names&                m_names;
    std::string&                m_error;
    int&                        m_wrong;
    std::unique_ptr<Expression> m_out;
    size_t                      m_at = 0;
    int                         m_deep = 0;
    bool                        m_words, m_onlyWords = true;
};

Expression::Expression() {}
Expression::~Expression() {}

std::unique_ptr<Expression> Expression::read(const std::string& text, const Names& names, std::string& error, int& at, bool words)
{
    return Reader(text, names, error, at, words).read();
}

const std::string& Expression::said(const Clock& clock)
{
    static const std::string none;
    const double which = value(clock);
    if (!(which >= 0.0 && which < static_cast<double>(m_said.size())))
        return none;
    const size_t one = static_cast<size_t>(which);
    if (m_from[one].kind != Source::None)
        m_said[one] = spoken(wordsOf(m_from[one]));
    return m_said[one];
}

bool Expression::fixed() const
{
    for (const Step& step : m_steps)
        if (step.op == Read || step.op == Now || (step.op == Call && step.call >= Smooth) || ((step.op == Same || step.op == Other) && step.source.kind != Source::None))
            return false;
    return true;
}

void Expression::forget()
{
    m_frame = 0;
    for (Step& step : m_steps)
    {
        step.kept = step.since = 0.0;
        step.when = -1.0;
    }
}

double Expression::value(const Clock& clock)
{
    if (m_frame != clock.frame || !m_frame)
    {
        const double value = m_first < 0 ? 0.0 : run(m_first, clock);
        m_value = std::isfinite(value) ? value : 0.0;
        m_frame = clock.frame;
    }
    return m_value;
}

double Expression::run(int which, const Clock& clock)
{
    Step& step = m_steps[which];
    const auto a = [&] { return run(step.a, clock); };
    const auto b = [&] { return run(step.b, clock); };
    switch (step.op)
    {
    case Number: return step.number;
    case Now: return clock.now;
    case Read:
        switch (step.source.kind)
        {
        case Source::Bool: return *static_cast<const bool*>(step.source.at) ? 1.0 : 0.0;
        case Source::Int: return *static_cast<const int*>(step.source.at);
        case Source::Float: return *static_cast<const float*>(step.source.at);
        case Source::Double: return *static_cast<const double*>(step.source.at);
        default: return 0.0;
        }
    case Same:
    case Other:
    {
        if (step.source.kind == Source::None)
            return (step.number != 0.0) == (step.op == Same) ? 1.0 : 0.0;
        const std::string words = step.second.kind == Source::None ? step.words : wordsOf(step.second);
        return (lowered(wordsOf(step.source)) == lowered(words)) == (step.op == Same) ? 1.0 : 0.0;
    }
    case Not: return a() == 0.0 ? 1.0 : 0.0;
    case Minus: return -a();
    case Mul: return a() * b();
    case Div: { const double x = a(), y = b(); return y == 0.0 ? 0.0 : x / y; }
    case Mod: { const double x = a(), y = b(); return y == 0.0 ? 0.0 : std::fmod(x, y); }
    case Add: return a() + b();
    case Sub: { const double x = a(); return x - b(); }
    case Less: { const double x = a(); return x < b() ? 1.0 : 0.0; }
    case LessEqual: { const double x = a(); return x <= b() ? 1.0 : 0.0; }
    case Greater: { const double x = a(); return x > b() ? 1.0 : 0.0; }
    case GreaterEqual: { const double x = a(); return x >= b() ? 1.0 : 0.0; }
    case Equal: { const double x = a(); return x == b() ? 1.0 : 0.0; }
    case NotEqual: { const double x = a(); return x != b() ? 1.0 : 0.0; }
    // Both sides are asked, whatever the first says: what they keep over time goes on.
    case And: { const double x = a(), y = b(); return x != 0.0 && y != 0.0 ? 1.0 : 0.0; }
    case Or: { const double x = a(), y = b(); return x != 0.0 || y != 0.0 ? 1.0 : 0.0; }
    case Choice: { const double asked = a(), yes = b(), no = run(step.c, clock); return asked != 0.0 ? yes : no; }
    case Call: break;
    }

    double of[8] = {};
    const size_t count = std::min<size_t>(8, step.wants.size());
    for (size_t i = 0; i < count; ++i)
        of[i] = run(step.wants[i], clock);
    const bool   first = step.when < 0.0;
    const double gone = first ? 0.0 : std::max(0.0, clock.now - step.when);
    step.when = clock.now;
    switch (step.call)
    {
    case Min: return *std::min_element(of, of + count);
    case Max: return *std::max_element(of, of + count);
    case Abs: return std::fabs(of[0]);
    case Round: return std::round(of[0]);
    case Floor: return std::floor(of[0]);
    case Ceil: return std::ceil(of[0]);
    case Sqrt: return of[0] > 0.0 ? std::sqrt(of[0]) : 0.0;
    case Sin: return std::sin(of[0] * kPi / 180.0);
    case Cos: return std::cos(of[0] * kPi / 180.0);
    case Deg: return of[0] * 180.0 / kPi;
    case Rad: return of[0] * kPi / 180.0;
    case Clamp: return std::max(of[1], std::min(of[2], of[0]));
    case Part_: return of[1] == of[2] ? (of[0] > of[2] ? 1.0 : 0.0) : std::max(0.0, std::min(1.0, (of[0] - of[1]) / (of[2] - of[1])));
    case Mix: return of[0] + (of[1] - of[0]) * of[2];
    case Smooth:
        step.kept = first || of[1] <= 0.0 ? of[0] : step.kept + (of[0] - step.kept) * (1.0 - std::exp(-3.0 * gone / of[1]));
        return step.kept;
    case Hold:
        if (first)
            step.kept = -kNever;
        if (of[0] != 0.0)
            step.kept = clock.now;
        return of[0] != 0.0 || clock.now - step.kept <= of[1] ? 1.0 : 0.0;
    case Delay:
        if (of[0] == 0.0)
            step.kept = -1.0;
        else if (first || step.kept < 0.0)
            step.kept = clock.now;
        return of[0] != 0.0 && clock.now - step.kept >= of[1] ? 1.0 : 0.0;
    case Changed:
        if (first)
            step.since = -kNever;
        else if (of[0] != step.kept)
            step.since = clock.now;
        step.kept = of[0];
        return clock.now - step.since <= (count > 1 ? of[1] : 0.25) ? 1.0 : 0.0;
    case Blink: return of[0] <= 0.0 || std::fmod(clock.now, of[0]) < 0.5 * of[0] ? 1.0 : 0.0;
    case Wave: return of[0] <= 0.0 ? 1.0 : 0.5 - 0.5 * std::cos(2.0 * kPi * clock.now / of[0]);
    case Noise:
    {
        std::uint32_t seed = static_cast<std::uint32_t>(static_cast<std::int64_t>(std::floor(clock.now * std::max(0.0, of[0])))) * 2654435761u + static_cast<std::uint32_t>(which) * 40503u;
        seed ^= seed >> 15;
        seed *= 2246822519u;
        seed ^= seed >> 13;
        return static_cast<double>(seed % 20001u) / 10000.0 - 1.0;
    }
    case Since:
    {
        const double last = *static_cast<const double*>(step.source.at);
        return last < 0.0 ? kNever : std::max(0.0, clock.now - last);
    }
    }
    return 0.0;
}

std::string formatted(double value, char kind, int width, int digits, bool zeros, bool sign)
{
    if (!std::isfinite(value))
        value = 0.0;
    std::string out;
    char        text[64];
    if (kind == 't')
    {
        const long long seconds = static_cast<long long>(std::max(0.0, std::min(359999.0, std::floor(value))));
        std::snprintf(text, sizeof text, "%lld:%02lld", seconds / 60, seconds % 60);
        out = text;
    }
    else
    {
        value = std::max(-1.0e12, std::min(1.0e12, value));
        std::snprintf(text, sizeof text, "%.*f", kind == 'f' ? (digits < 0 ? 1 : digits) : 0, kind == 'f' ? value : std::round(value));
        out = text;
        for (char& one : out)                               // whatever the system calls a point
            if (one == ',')
                one = '.';
        if (out[0] == '-' && out.find_first_of("123456789") == std::string::npos)
            out.erase(0, 1);
        if (sign && out[0] != '-')
            out.insert(0, "+");
    }
    while (static_cast<int>(out.size()) < width)
        out.insert(zeros && (out[0] == '-' || out[0] == '+') ? 1 : 0, 1, zeros ? '0' : ' ');
    return out;
}

Template::Template() {}
Template::~Template() {}

std::unique_ptr<Template> Template::read(const std::string& text, const Names& names, std::string& error, int& at)
{
    std::unique_ptr<Template> out(new Template);
    out->m_text = text;
    error.clear();
    at = -1;
    const auto fail = [&](const std::string& what, size_t where) { error = what; at = static_cast<int>(where); return std::unique_ptr<Template>(); };
    std::string plain;
    for (size_t i = 0; i < text.size();)
    {
        const char one = text[i];
        if ((one == '{' || one == '}') && i + 1 < text.size() && text[i + 1] == one)
        {
            plain += one;
            i += 2;
            continue;
        }
        if (one != '{')
        {
            plain += one;
            ++i;
            continue;
        }
        size_t end = i + 1, form = std::string::npos;       // the form is what follows the last ":%"
        for (bool quoted = false; end < text.size() && (quoted || text[end] != '}'); ++end)
        {
            if (text[end] == '\'')
                quoted = !quoted;
            else if (!quoted && text.compare(end, 2, ":%") == 0)
                form = end;
        }
        if (end >= text.size())
            return fail("the \"}\" of this \"{\" is missing", i);
        if (!plain.empty())
        {
            out->m_parts.emplace_back();
            out->m_parts.back().words.swap(plain);
        }
        out->m_parts.emplace_back();
        Part& part = out->m_parts.back();
        if (form != std::string::npos)
        {
            size_t f = form + 2;
            for (; f < end && (text[f] == '0' || text[f] == '+'); ++f)
                (text[f] == '0' ? part.zeros : part.sign) = true;
            for (; f < end && std::isdigit(static_cast<unsigned char>(text[f])) && part.width < 1000; ++f)
                part.width = part.width * 10 + (text[f] - '0');
            if (f < end && text[f] == '.')
                for (part.digits = 0, ++f; f < end && std::isdigit(static_cast<unsigned char>(text[f])) && part.digits < 1000; ++f)
                    part.digits = part.digits * 10 + (text[f] - '0');
            part.kind = f + 1 == end ? text[f] : 0;
            if (!part.kind || !std::strchr("dfts", part.kind) || part.width > 32 || part.digits > 6)
                return fail("\"" + text.substr(form + 1, end - form - 1) + "\" is no form: %d, %03d, %.1f, %+d, %t for minutes, or %s for words", form + 1);
        }
        std::string inside = text.substr(i + 1, (form == std::string::npos ? end : form) - i - 1);
        const size_t begin = inside.find_first_not_of(' '), last = inside.find_last_not_of(' ');
        const std::string name = begin == std::string::npos ? std::string() : inside.substr(begin, last - begin + 1);
        const bool        plainName = !name.empty() && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
        const Source      source = plainName ? names.find(name) : Source();
        if (source.kind == Source::Text || source.kind == Source::WideText)
        {
            if (part.kind && part.kind != 's')
                return fail("\"" + name + "\" is words: %s, or no form at all", form);
            part.source = source;
        }
        else
        {
            int inner = -1;
            part.value = Expression::read(inside, names, error, inner, true);
            if (!part.value)
            {
                at = static_cast<int>(i) + 1 + std::max(0, inner);
                return std::unique_ptr<Template>();
            }
            if (part.kind && (part.kind == 's') != part.value->wordy())
                return fail(part.value->wordy() ? "these are words: %s, or no form at all" : "\"" + name + "\" is a number: %d or %.1f", form);
        }
        i = end + 1;
    }
    if (!plain.empty())
    {
        out->m_parts.emplace_back();
        out->m_parts.back().words.swap(plain);
    }
    return out;
}

const std::string& Template::words(const Clock& clock)
{
    if (m_frame != clock.frame || !m_frame)
    {
        m_words.clear();
        for (Part& part : m_parts)
        {
            if (!part.value)
                // The name of a text of the game stands alone; a key of the player also between other words.
                m_words += part.source.kind != Source::None ? spoken(wordsOf(part.source)) : m_parts.size() == 1 || hasKeys(part.words) ? spoken(part.words) : part.words;
            else if (part.value->wordy())
                m_words += part.value->said(clock);
            else
            {
                const double value = part.value->value(clock);
                m_words += formatted(part.rolls ? part.ease.follow(value, clock.now) : value, part.kind ? part.kind : 'd', part.width, part.digits, part.zeros, part.sign);
            }
        }
        m_frame = clock.frame;
    }
    return m_words;
}

bool Template::fixed() const
{
    for (const Part& part : m_parts)
        if (part.source.kind != Source::None || (part.value && !part.value->fixed()))
            return false;
    return true;
}

void Template::forget()
{
    m_frame = 0;
    for (Part& part : m_parts)
    {
        if (part.value)
            part.value->forget();
        part.ease.forget();
    }
}

void Template::roll(double seconds)
{
    for (Part& part : m_parts)
    {
        part.rolls = seconds > 0.0;
        part.ease.set(seconds, Curve::Out, 0.0);
    }
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice
