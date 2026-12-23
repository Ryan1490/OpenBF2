// [CHOSEN, not recovered] See MusicBook.h.
#include "MusicBook.h"

#include <algorithm>
#include <sstream>

namespace dice {
namespace hfe {
namespace music {

namespace {

const char* const kMoments[MomentCount] = { "menu", "leave", "load", "spawn" };

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return text;
}

// "spawn.us@dalian_plant"
bool place(const std::string& text, Piece& piece)
{
    std::string rest = lower(text);
    const std::size_t at = rest.find('@');
    if (at != std::string::npos)
    {
        piece.level = rest.substr(at + 1);
        rest.erase(at);
        if (piece.level.empty())
            return false;
    }
    const std::size_t dot = rest.find('.');
    if (dot != std::string::npos)
    {
        piece.army = rest.substr(dot + 1);
        rest.erase(dot);
        if (piece.army.empty())
            return false;
    }
    for (int i = 0; i < MomentCount; ++i)
        if (rest == kMoments[i])
        {
            piece.moment = i;
            return true;
        }
    return false;
}

} // anonymous namespace

const char* momentName(int moment) { return moment >= 0 && moment < MomentCount ? kMoments[moment] : ""; }

std::vector<Piece> readBook(const std::string& text, std::vector<std::string>* wrong)
{
    std::vector<Piece> book;
    std::istringstream lines(text);
    int number = 0;
    for (std::string line; std::getline(lines, line);)
    {
        ++number;
        std::istringstream words(line);
        std::string what, where, files;
        if (!(words >> what))
            continue;
        what = lower(what);
        if (what == "rem" || what[0] == '#' || what.compare(0, 6, "music.") != 0)
            continue;                           // a remark, or a command of something else in the same file
        Piece piece;
        bool good = (what == "music.play" || what == "music.none") && words >> where && place(where, piece);
        if (good && what == "music.play")
        {
            good = static_cast<bool>(words >> files);
            files.erase(std::remove(files.begin(), files.end(), '"'), files.end());
            std::istringstream parts(files);
            for (std::string file; std::getline(parts, file, ',');)
                if (!file.empty())
                    piece.files.push_back(file);
            good = good && !piece.files.empty();
            float volume = 1.0f;
            if (words >> volume)
                piece.volume = (std::max)(0.0f, (std::min)(1.0f, volume));
        }
        if (!good)
        {
            if (wrong)
                wrong->push_back(std::to_string(number) + ": " + line);
            continue;
        }
        book.erase(std::remove_if(book.begin(), book.end(), [&piece](const Piece& one) {
            return one.moment == piece.moment && one.army == piece.army && one.level == piece.level;
        }), book.end());
        book.push_back(piece);
    }
    return book;
}

const Piece* pieceFor(const std::vector<Piece>& book, int moment, const std::string& army, const std::string& level)
{
    const std::string whose = lower(army), where = lower(level);
    const Piece* best = 0;
    int worth = -1;
    for (const Piece& one : book)
    {
        if (one.moment != moment || (!one.army.empty() && one.army != whose) || (!one.level.empty() && one.level != where))
            continue;
        const int now = (one.level.empty() ? 0 : 2) + (one.army.empty() ? 0 : 1);
        if (now > worth)
        {
            worth = now;
            best = &one;
        }
    }
    return best;
}

std::string fileOf(const Piece& piece, unsigned int lot, const std::string& last)
{
    if (piece.files.empty())
        return std::string();
    std::size_t at = lot % piece.files.size();
    if (piece.files.size() > 1 && piece.files[at] == last)
        at = (at + 1) % piece.files.size();
    return piece.files[at];
}

} // namespace music
} // namespace hfe
} // namespace dice
