// [CHOSEN, not recovered] See MusicDeck.h.
#include "MusicDeck.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace ambience {

namespace {

const double kQuarter = 1.5707963267948966;

double within(double value) { return (std::max)(0.0, (std::min)(1.0, value)); }

} // anonymous namespace

void Deck::begin(const Music& music)
{
    *this = Deck();
    m_music = music;
}

int Deck::after(int piece, double lot) const
{
    const int all = static_cast<int>(m_music.files.size());
    if (!m_music.byChance || all < 2)
        return (piece + 1) % all;
    const int others = piece < 0 ? all : all - 1, any = (std::min)(others - 1, static_cast<int>(within(lot) * others));
    return piece >= 0 && any >= piece ? any + 1 : any;
}

void Deck::start(int which, int piece, double at)
{
    m_hands[which] = Hand();
    m_hands[which].piece = piece;
    m_hands[which].at = at;
    m_hands[which].starts = true;
}

void Deck::stop(int which)
{
    if (m_hands[which].piece < 0)
        return;
    m_hands[which] = Hand();
    m_hands[which].stops = true;
}

void Deck::rest(int piece, double at)
{
    m_last = piece;
    m_lastAt = at;
    m_level = m_crosses = m_crossed = 0.0;
    stop(0);
    stop(1);
}

void Deck::frame(double step, bool on, const std::vector<double>& lengths, const bool (&over)[2], double lot)
{
    for (Hand& one : m_hands)
    {
        one.starts = one.stops = false;
        if (one.piece >= 0)
            one.at += step;
    }
    if (!m_music.there() || m_failed >= 3)
    {
        stop(0);
        stop(1);
        return;
    }
    m_waited = on ? m_waited + step : 0.0;
    const bool wants = on && m_waited >= m_music.delay;
    const double seconds = wants ? m_music.comes : m_music.goes, moved = seconds > 0.0 ? step / seconds : 1.0;
    m_level = within(m_level + (wants ? moved : -moved));
    const auto lengthOf = [&](int piece) { return piece >= 0 && piece < static_cast<int>(lengths.size()) ? lengths[piece] : 0.0; };

    if (m_hands[m_now].piece < 0)
    {
        if (!wants)
        {
            m_level = 0.0;
            return;
        }
        const bool again = m_music.resumes && m_last >= 0;
        start(m_now, again ? m_last : after(m_last, lot), again ? m_lastAt : 0.0);
    }
    else if (!wants && m_level <= 0.0)
        rest(m_hands[m_now].piece, m_hands[m_now].at);
    else
    {
        const Hand now = m_hands[m_now];
        const double whole = lengthOf(now.piece);
        if (over[m_now])
        {
            m_failed = now.at < 1.0 && !(whole > 0.0 && whole <= 1.0) ? m_failed + 1 : 0;   // over as soon as it was begun: its file cannot be played, or there is no voice for it
            if (!wants || m_failed >= 3)
                rest(after(now.piece, lot), 0.0);
            else
            {
                m_crosses = 0.0;
                stop(1 - m_now);
                start(m_now, after(now.piece, lot), 0.0);
            }
        }
        else if (m_crosses > 0.0)
        {
            m_crossed += step;
            if (m_crossed >= m_crosses)
            {
                m_crosses = 0.0;
                stop(1 - m_now);
            }
        }
        else
        {
            // Never more than a third of a piece: a short one is heard by itself, too.
            const double most = (std::min)(static_cast<double>(m_music.crosses), whole / 3.0);
            if (most > 0.0 && now.at >= whole - most)
            {
                const int    then = after(now.piece, lot);
                const double other = lengthOf(then);
                m_crosses = (std::min)((std::max)(whole - now.at, 0.05), other > 0.0 ? other / 3.0 : most);
                m_crossed = 0.0;
                m_now = 1 - m_now;
                start(m_now, then, 0.0);
            }
        }
    }
    const double all = m_music.volume * m_level * m_level * (3.0 - 2.0 * m_level), part = m_crosses > 0.0 ? kQuarter * within(m_crossed / m_crosses) : kQuarter;
    for (int i = 0; i < 2; ++i)
        m_hands[i].loud = m_hands[i].piece < 0 ? 0.0f : static_cast<float>(all * (i == m_now ? std::sin(part) : std::cos(part)));
}

} // namespace ambience
} // namespace hfe
} // namespace dice
