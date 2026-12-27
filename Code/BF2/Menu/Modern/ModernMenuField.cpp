// [CHOSEN, not recovered] See ModernMenuField.h and docs/squads.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuField.h"
#include "ModernMenuWords.h"

#include "../../Game/Orders/OrderWheel.h"
#include "../../Game/Pages/PageContents.h"

#include "../../Game/Squads/SquadRules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

namespace modernmenu {

namespace orders = dice::hfe::orders;
using dice::hfe::pages::contents;

namespace {

namespace squads = dice::hfe::squads;

const double kPause = 0.2;                      // seconds between two looks at the match

bool same(const ShownComrade& a, const ShownComrade& b)
{
    return a.name == b.name && a.icon == b.icon && a.told == b.told && a.health == b.health && a.state == b.state && a.whole == b.whole && a.talks == b.talks;
}

} // anonymous namespace

Field::~Field()
{
    if (m_context)
        Rml::RemoveContext("field");
}

bool Field::start()
{
    m_context = Rml::CreateContext("field", Rml::Vector2i(1280, 720));
    if (!m_context)
        return false;
    Rml::DataModelConstructor model = m_context->CreateDataModel("field");
    model.RegisterTransformFunc("t", [this](const Rml::VariantList& with) { return Rml::Variant(m_text(with.empty() ? std::string() : with[0].Get<Rml::String>())); });
    if (auto one = model.RegisterStruct<ShownComrade>())
    {
        one.RegisterMember("name", &ShownComrade::name);
        one.RegisterMember("icon", &ShownComrade::icon);
        one.RegisterMember("told", &ShownComrade::told);
        one.RegisterMember("health", &ShownComrade::health);
        one.RegisterMember("state", &ShownComrade::state);
        one.RegisterMember("whole", &ShownComrade::whole);
        one.RegisterMember("talks", &ShownComrade::talks);
    }
    model.RegisterArray<std::vector<ShownComrade>>();
    if (auto one = model.RegisterStruct<ShownHit>())
    {
        one.RegisterMember("left", &ShownHit::left);
        one.RegisterMember("top", &ShownHit::top);
        one.RegisterMember("seen", &ShownHit::seen);
        one.RegisterMember("amount", &ShownHit::amount);
        one.RegisterMember("head", &ShownHit::head);
        one.RegisterMember("kill", &ShownHit::kill);
        one.RegisterMember("grows", &ShownHit::grows);
    }
    model.RegisterArray<std::vector<ShownHit>>();
    model.Bind("fieldHits", &m_hits);
    if (auto one = model.RegisterStruct<ShownMessage>())
    {
        one.RegisterMember("icon", &ShownMessage::icon);
        one.RegisterMember("tone", &ShownMessage::tone);
        one.RegisterMember("who", &ShownMessage::who);
        one.RegisterMember("age", &ShownMessage::age);
        one.RegisterMember("says", &ShownMessage::says);
        one.RegisterMember("asks", &ShownMessage::asks);
        one.RegisterMember("yes", &ShownMessage::yes);
        one.RegisterMember("no", &ShownMessage::no);
        one.RegisterMember("left", &ShownMessage::left);
        one.RegisterMember("chosen", &ShownMessage::chosen);
        one.RegisterMember("rail", &ShownMessage::rail);
    }
    model.RegisterArray<std::vector<ShownMessage>>();
    if (auto one = model.RegisterStruct<ShownPiece>())
    {
        one.RegisterMember("text", &ShownPiece::text);
        one.RegisterMember("hit", &ShownPiece::hit);
    }
    model.RegisterArray<std::vector<ShownPiece>>();
    if (auto one = model.RegisterStruct<ShownGuess>())
    {
        one.RegisterMember("pieces", &ShownGuess::pieces);
        one.RegisterMember("icon", &ShownGuess::icon);
        one.RegisterMember("note", &ShownGuess::note);
        one.RegisterMember("picked", &ShownGuess::picked);
        one.RegisterMember("waits", &ShownGuess::waits);
    }
    model.RegisterArray<std::vector<ShownGuess>>();
    model.Bind("radio", &m_radio);
    model.Bind("radioAll", &m_radioAll);
    model.Bind("radioMessages", &m_messages);
    model.Bind("radioMore", &m_radioMore);
    model.Bind("radioYes", &m_radioYes);
    model.Bind("radioNo", &m_radioNo);
    model.Bind("radioNext", &m_radioNext);
    model.Bind("line", &m_line);
    model.Bind("lineTyped", &m_typed);
    model.Bind("lineMeant", &m_meant);
    model.Bind("lineGuesses", &m_guesses);
    if (auto one = model.RegisterStruct<ShownSlice>())
    {
        one.RegisterMember("name", &ShownSlice::name);
        one.RegisterMember("note", &ShownSlice::note);
        one.RegisterMember("icon", &ShownSlice::icon);
        one.RegisterMember("left", &ShownSlice::left);
        one.RegisterMember("top", &ShownSlice::top);
        one.RegisterMember("from", &ShownSlice::from);
        one.RegisterMember("to", &ShownSlice::to);
        one.RegisterMember("chosen", &ShownSlice::chosen);
        one.RegisterMember("off", &ShownSlice::off);
        one.RegisterMember("ready", &ShownSlice::ready);
    }
    model.RegisterArray<std::vector<ShownSlice>>();
    if (auto one = model.RegisterStruct<ShownSeat>())
    {
        one.RegisterMember("number", &ShownSeat::number);
        one.RegisterMember("name", &ShownSeat::name);
        one.RegisterMember("about", &ShownSeat::about);
        one.RegisterMember("health", &ShownSeat::health);
        one.RegisterMember("picked", &ShownSeat::picked);
        one.RegisterMember("away", &ShownSeat::away);
        one.RegisterMember("bar", &ShownSeat::bar);
    }
    model.RegisterArray<std::vector<ShownSeat>>();
    model.Bind("wheel", &m_wheel);
    model.Bind("wheelCommands", &m_commands);
    model.Bind("wheelAims", &m_aims);
    model.Bind("wheelSlices", &m_slices);
    model.Bind("wheelMeans", &m_means);
    if (auto one = model.RegisterStruct<ShownFall>())
    {
        one.RegisterMember("icon", &ShownFall::icon);
        one.RegisterMember("name", &ShownFall::name);
        one.RegisterMember("told", &ShownFall::told);
        one.RegisterMember("on", &ShownFall::on);
        one.RegisterMember("off", &ShownFall::off);
    }
    model.RegisterArray<std::vector<ShownFall>>();
    model.Bind("wheelFalls", &m_falls);
    model.Bind("wheelSeats", &m_seats);
    model.Bind("wheelWho", &m_wheelWho);
    model.Bind("wheelTarget", &m_wheelTarget);
    model.Bind("wheelAbout", &m_wheelAbout);
    model.Bind("wheelTitle", &m_wheelTitle);
    model.Bind("wheelKey", &m_wheelKey);
    model.Bind("wheelNeedle", &m_needle);
    model.Bind("wheelNeedleSeen", &m_needleSeen);
    model.Bind("lost", &m_lost);
    model.Bind("lostLeft", &m_lostLeft);
    model.Bind("lostTop", &m_lostTop);
    model.Bind("lostSeen", &m_lostSeen);
    model.Bind("killer", &m_killer);
    model.Bind("killerWatched", &m_watches);
    model.Bind("killerMay", &m_may);
    model.Bind("killerCard", &m_killerCard);
    model.Bind("killerMate", &m_mate);
    model.Bind("killerFramed", &m_framed);
    model.Bind("killerName", &m_killerName);
    model.Bind("killerAbout", &m_killerAbout);
    model.Bind("killerLife", &m_killerLife);
    model.Bind("killerLeft", &m_killerLeft);
    model.Bind("killerKey", &m_killerKey);
    if (auto fight = model.RegisterStruct<ShownFight>())
    {
        fight.RegisterMember("damage", &ShownFight::damage);
        fight.RegisterMember("shots", &ShownFight::shots);
        fight.RegisterMember("about", &ShownFight::about);
        fight.RegisterMember("weapon", &ShownFight::weapon);
        fight.RegisterMember("picture", &ShownFight::picture);
    }
    model.Bind("got", &m_got);
    model.Bind("gave", &m_gave);
    model.Bind("frameLeft", &m_frameLeft);
    model.Bind("frameTop", &m_frameTop);
    model.Bind("frameWidth", &m_frameWidth);
    model.Bind("frameHeight", &m_frameHeight);
    model.Bind("fieldMates", &m_mates);
    model.Bind("fieldSays", &m_says);
    model.Bind("fieldDown", &m_down);
    model.Bind("fieldRoams", &m_roams);
    model.Bind("roamPace", &m_roamPace);
    model.Bind("roamGlides", &m_roamGlides);
    model.Bind("roamHide", &m_roamHide);
    model.Bind("roamGlide", &m_roamGlide);
    model.Bind("roamBare", &m_roamBare);
    model.Bind("jamMap", &m_jamMap);
    model.Bind("jamLock", &m_jamLock);
    model.Bind("jamLeft", &m_jamLeft);
    model.Bind("jamTop", &m_jamTop);
    model.Bind("downLeft", &m_left);
    model.Bind("downPart", &m_part);
    model.Bind("downMedic", &m_medic);
    model.Bind("downKey", &m_giveKey);
    model.Bind("downGives", &m_gives);
    m_model = model.GetModelHandle();
    return load();
}

bool Field::load()
{
    if (m_document)
        m_document->Close();
    m_document = m_context->LoadDocument("page:/field.rml");
    if (m_document)
        m_document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    m_changed = true;
    return m_document != nullptr;
}

void Field::dress()
{
    if (m_context)
        load();
    m_next = 0.0;
}

std::string Field::counted(const char* one, const char* several, int count) const
{
    const std::string text = m_text(count == 1 ? one : several);
    const std::size_t at = text.find('#');
    return at == std::string::npos ? text : text.substr(0, at) + std::to_string(count) + text.substr(at + 1);
}

// Who has killed him, with what, and what they had done to each other.
void Field::tellKiller(const FieldKiller& now)
{
    put(m_killer, now.shown, "killer");
    if (!now.shown)
        return;
    const std::string dot = " \xC2\xB7 ";
    const auto fight = [&](const FieldFight& one, ShownFight& shown, const char* name) {
        ShownFight next;
        next.damage = std::to_string(one.damage);
        std::string shots;
        for (const int shot : one.shots)
            shots += (shots.empty() ? "" : ", ") + std::to_string(shot);
        std::string told = !one.hits ? m_text("killer.nothing") : counted("killer.shot", "killer.shots", one.hits);
        const std::size_t list = told.find('%');
        if (list != std::string::npos)
            told = told.substr(0, list) + (one.hits > static_cast<int>(one.shots.size()) ? "..., " : "") + shots + told.substr(list + 1);
        next.shots = told;
        std::string how;
        if (one.hits > 1)
        {
            const int tenths = static_cast<int>(one.seconds * 10.0 + 0.5);
            how = m_text("killer.in") + " " + std::to_string(tenths / 10) + m_text("squad.comma") + std::to_string(tenths % 10) + " s" + dot;
        }
        next.about = !one.hits ? std::string() : how + std::to_string(one.metres) + " m" + (one.heads ? dot + counted("killer.head", "killer.heads", one.heads) : std::string());
        next.weapon = one.weapon;
        next.picture = one.picture.empty() ? Rml::String("none") : "image( \"" + one.picture + "\" contain center center )";
        if (next.damage == shown.damage && next.shots == shown.shots && next.about == shown.about && next.weapon == shown.weapon && next.picture == shown.picture)
            return;
        shown = next;
        m_model.DirtyVariable(name);
        m_changed = true;
    };
    fight(now.got, m_got, "got");
    fight(now.gave, m_gave, "gave");
    put(m_killerName, Rml::String(now.name), "killerName");
    put(m_killerAbout, Rml::String(now.kit + (now.squad.empty() ? std::string() : (now.kit.empty() ? "" : dot) + m_text("killer.squad") + " " + now.squad)), "killerAbout");
    const std::string life = m_text(now.life > 0 ? "killer.life" : "killer.dead");
    const std::size_t at = life.find('#');
    put(m_killerLife, Rml::String(at == std::string::npos ? life : life.substr(0, at) + std::to_string(now.life) + life.substr(at + 1)), "killerLife");
    put(m_killerLeft, now.left < 0 ? Rml::String() : Rml::String(counted("killer.left", "killer.left", now.left)), "killerLeft");
    put(m_killerKey, Rml::String(now.key), "killerKey");
    put(m_watches, now.watches, "killerWatched");
    put(m_may, now.may, "killerMay");
    put(m_killerCard, now.card, "killerCard");
    put(m_mate, now.mate, "killerMate");
}

static Rml::String pixels(double at) { char text[32]; std::snprintf(text, sizeof text, "%.1fpx", at); return text; }

void Field::follow(const FieldMoves& now, int width, int height, float ratio)
{
    if (!now.numbers.empty() || !m_hits.empty())
    {
        m_hits.resize(now.numbers.size());
        std::vector<std::pair<double, double>> places(m_hits.size());
        for (std::size_t i = m_hits.size(); i-- > 0;)
        {
            const FieldNumber& one = now.numbers[i];
            ShownHit& hit = m_hits[i];
            // The newest is nearest to him, those before it rise above it. One that has no place in the world is beside the middle.
            const double up = 27.0 * one.above + 10.0 * std::min(1.0, one.age / 1.4);
            std::pair<double, double>& at = places[i];
            at = std::make_pair(one.x * width + (one.free ? 74.0 * ratio : 0.0), one.y * height - (30.0 + up) * ratio);
            for (std::size_t tries = 0; tries < m_hits.size(); ++tries)         // two men beside each other: none of the numbers lies on another
                for (std::size_t k = i + 1; k < places.size(); ++k)
                    if (std::fabs(places[k].first - at.first) < 58.0 * ratio && std::fabs(places[k].second - at.second) < 25.0 * ratio)
                        at.second = places[k].second - 26.0 * ratio;
            hit.left = pixels(at.first - 60.0 * ratio);
            hit.top = pixels(at.second);
            char seen[16];
            std::snprintf(seen, sizeof seen, "%.2f", std::max(0.0, std::min(1.0, one.seen)) * (one.above ? 0.8 : 1.0));
            hit.seen = seen;
            hit.amount = std::to_string(one.amount);
            hit.head = one.head;
            hit.kill = one.kill;
            hit.grows = one.grows;
        }
        m_model.DirtyVariable("fieldHits");
        m_changed = true;
    }
    put(m_lost, now.lost > 0 ? Rml::String("\xE2\x88\x92" + std::to_string(now.lost)) : Rml::String(), "lost");
    if (now.lost > 0)
    {
        char seen[16];
        std::snprintf(seen, sizeof seen, "%.2f", std::max(0.0, std::min(1.0, now.lostSeen)));
        put(m_lostSeen, Rml::String(seen), "lostSeen");
        // Over the end of the bar, above what a HUD writes beside it; a bar that stands gets it at its side.
        double left = 150.0 * ratio, top = height - 130.0 * ratio;
        if (now.barKnown)
        {
            const double wide = (now.barRight - now.barLeft) * width, high = (now.barBottom - now.barTop) * height;
            left = wide >= high ? now.barRight * width - 100.0 * ratio : now.barLeft > 0.5 ? now.barLeft * width - 90.0 * ratio : now.barRight * width + 10.0 * ratio;
            top = wide >= high ? now.barTop * height - 96.0 * ratio : now.barTop * height;
        }
        put(m_lostLeft, pixels(std::max(8.0 * ratio, std::min(width - 90.0 * ratio, left))), "lostLeft");
        put(m_lostTop, pixels(std::max(0.0, std::min(height - 40.0 * ratio, top))), "lostTop");
    }
    put(m_framed, now.framed && m_killer, "killerFramed");
    if (now.framed)
    {
        put(m_frameLeft, pixels(now.left * width), "frameLeft");
        put(m_frameTop, pixels(now.top * height), "frameTop");
        put(m_frameWidth, pixels(now.width * width), "frameWidth");
        put(m_frameHeight, pixels(now.height * height), "frameHeight");
    }
    m_followed = !m_hits.empty() || now.lost > 0 || m_framed;
}

// The words of a name whose beginning he has typed, apart from the rest.
std::vector<ShownPiece> Field::marked(const std::string& name, const std::string& typed) const
{
    std::vector<ShownPiece> pieces;
    const auto add = [&pieces](const std::string& text, bool hit) {
        if (text.empty())
            return;
        ShownPiece one;
        one.text = text;
        one.hit = hit;
        pieces.push_back(one);
    };
    std::string rest;
    const std::vector<std::string> words = cut(name, ' '), said = cut(typed, ' ');
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        std::size_t most = 0;
        for (const std::string& one : said)
        {
            std::size_t same = 0;
            while (same < one.size() && same < words[i].size() && std::tolower(static_cast<unsigned char>(one[same])) == std::tolower(static_cast<unsigned char>(words[i][same])))
                ++same;
            if (same == one.size())
                most = std::max(most, same);
        }
        if (i)
            rest += " ";
        if (!most)
        {
            rest += words[i];
            continue;
        }
        add(rest, false);
        add(words[i].substr(0, most), true);
        rest = words[i].substr(most);
    }
    add(rest, false);
    return pieces;
}

// The radio, and the line in which he writes an order: docs/orders.md
void Field::tune()
{
    const FieldRadio now = m_game.fieldRadio();
    if (now.line && !m_line)
    {
        std::vector<std::string> deeds, means;
        const auto word = [this](const char* name) { return cut(m_text(std::string("line.") + name), ' ').front(); };
        for (int i = 0; i < orders::kDeeds; ++i)        // one that the wheel does not have is not written either
            deeds.push_back(contents().lists("wheel.orders", orders::nameOf(static_cast<orders::Deed>(i))) ? word(orders::nameOf(static_cast<orders::Deed>(i))) : std::string());
        for (int i = 0; i < orders::kMeans; ++i)
            means.push_back(contents().lists("wheel.asks", orders::nameOf(static_cast<orders::Means>(i))) ? word(orders::nameOf(static_cast<orders::Means>(i))) : std::string());
        m_game.fieldWords(deeds, means);
    }
    put(m_line, now.line, "line");
    std::vector<ShownMessage> messages;
    for (const FieldMessage& message : now.messages)
    {
        ShownMessage one;
        one.icon = message.icon.empty() ? Rml::String("none") : "image( \"images/order_" + message.icon + ".png\" contain center center )";
        one.tone = message.tone;
        one.who = spoken(m_text, message.who);
        one.says = spoken(m_text, message.says);
        one.asks = spoken(m_text, message.asks);
        one.yes = message.yes.empty() ? m_text("radio.accept") : spoken(m_text, message.yes);
        one.no = message.no.empty() ? m_text("radio.refuse") : spoken(m_text, message.no);
        one.age = message.seconds < 2 ? Rml::String(m_text("radio.now")) : Rml::String(counted("radio.ago", "radio.ago", message.seconds));
        one.chosen = message.chosen;
        one.rail = message.part >= 0.0;
        one.left = std::to_string(static_cast<int>(200.0 * std::max(0.0, std::min(1.0, message.part)) + 0.5) / 2.0).substr(0, 5) + "%";
        messages.push_back(one);
    }
    bool same = messages.size() == m_messages.size();
    for (std::size_t i = 0; same && i < messages.size(); ++i)
    {
        const ShownMessage& a = messages[i];
        const ShownMessage& b = m_messages[i];
        same = a.icon == b.icon && a.tone == b.tone && a.who == b.who && a.age == b.age && a.says == b.says && a.asks == b.asks && a.yes == b.yes && a.no == b.no
            && a.left == b.left && a.chosen == b.chosen && a.rail == b.rail;
    }
    if (!same)
        m_messages.swap(messages), m_model.DirtyVariable("radioMessages"), m_changed = true;
    put(m_radio, !m_messages.empty(), "radio");
    put(m_radioAll, now.all, "radioAll");
    put(m_radioMore, now.more ? Rml::String(counted("radio.more", "radio.mores", now.more)) : Rml::String(), "radioMore");
    put(m_radioYes, Rml::String(now.yes), "radioYes");
    put(m_radioNo, Rml::String(now.no), "radioNo");
    put(m_radioNext, Rml::String(now.next), "radioNext");
    if (!now.line)
        return;

    std::vector<ShownGuess> guesses;
    for (std::size_t i = 0; i < now.guesses.size(); ++i)
    {
        const FieldGuess& guess = now.guesses[i];
        const std::string what = guess.means >= 0 ? orders::nameOf(static_cast<orders::Means>(guess.means)) : guess.deed >= 0 ? orders::nameOf(static_cast<orders::Deed>(guess.deed)) : "go";
        ShownGuess one;
        one.picked = static_cast<int>(i) == now.picked;
        one.icon = "image( \"images/order_" + what + ".png\" contain center center )";
        const std::string text = m_text("line." + what);
        const std::size_t at = text.find('#');
        ShownPiece piece;
        one.pieces = marked(guess.squad.empty() ? m_text(now.commander ? "line.nearest" : "line.all") : guess.squad, guess.squad.empty() ? std::string() : now.typed);
        piece.text = " : " + text.substr(0, at);
        one.pieces.push_back(piece);
        if (at != std::string::npos)
            for (const ShownPiece& part : marked(guess.place, now.typed))
                one.pieces.push_back(part);
        if (guess.left > 0)
        {
            char left[16];
            std::snprintf(left, sizeof left, "%d:%02d", guess.left / 60, guess.left % 60);
            one.note = filled(m_text("line.in"), "#", left);
            one.waits = true;
        }
        else if (one.picked)
            one.note = m_text("line.enter");
        guesses.push_back(one);
    }
    same = guesses.size() == m_guesses.size();
    for (std::size_t i = 0; same && i < guesses.size(); ++i)
    {
        same = guesses[i].icon == m_guesses[i].icon && guesses[i].note == m_guesses[i].note && guesses[i].picked == m_guesses[i].picked && guesses[i].pieces.size() == m_guesses[i].pieces.size();
        for (std::size_t k = 0; same && k < guesses[i].pieces.size(); ++k)
            same = guesses[i].pieces[k].text == m_guesses[i].pieces[k].text && guesses[i].pieces[k].hit == m_guesses[i].pieces[k].hit;
    }
    if (!same)
        m_guesses.swap(guesses), m_model.DirtyVariable("lineGuesses"), m_changed = true;
    put(m_typed, Rml::String(now.typed), "lineTyped");
    std::string meant;
    if (!now.guesses.empty())
    {
        const FieldGuess& first = now.guesses[std::max(0, std::min(now.picked, static_cast<int>(now.guesses.size()) - 1))];
        meant = first.squad + (first.squad.empty() || first.place.empty() ? "" : ", ") + first.place;
    }
    put(m_meant, Rml::String(!now.guesses.empty() ? meant : m_text(now.typed.empty() ? "line.empty" : "line.unknown")), "lineMeant");
}

// The wheel of the orders: docs/orders.md. The slices stand where Game/Orders/OrderWheel looks for the mouse.
void Field::turn()
{
    const FieldWheel now = m_game.fieldWheel();
    put(m_wheel, now.open, "wheel");
    if (!now.open)
        return;
    const auto dp = [](double at) { char text[32]; std::snprintf(text, sizeof text, "%.1fdp", at); return Rml::String(text); };
    const double kHalf = contents().number("wheel.radius");             // field.rcss, #wheelRing
    const auto stands = [&](ShownSlice& one, double turned, double far) {
        const double at = turned * 3.14159265 / 180.0;
        one.left = dp(kHalf + far * kHalf * std::sin(at));
        one.top = dp(kHalf - far * kHalf * std::cos(at));
    };
    const auto differs = [](const std::vector<ShownSlice>& a, const std::vector<ShownSlice>& b) {
        bool same = a.size() == b.size();
        for (std::size_t i = 0; same && i < a.size(); ++i)
            same = a[i].name == b[i].name && a[i].note == b[i].note && a[i].chosen == b[i].chosen && a[i].off == b[i].off && a[i].ready == b[i].ready;
        return !same;
    };
    std::vector<ShownSlice> slices, means;
    const double each = now.deeds.empty() ? 45.0 : 360.0 / now.deeds.size();
    for (std::size_t i = 0; i < now.deeds.size(); ++i)
    {
        const FieldSlice& slice = now.deeds[i];
        ShownSlice one;
        one.name = m_text("order." + slice.name);
        one.icon = "image( \"images/order_" + slice.name + ".png\" contain center center )";
        one.from = static_cast<float>(each * i - 0.5 * each + 0.7);
        one.to = static_cast<float>(each * i + 0.5 * each - 0.7);
        one.chosen = now.deed == static_cast<int>(i);
        one.off = slice.off;
        stands(one, each * i, 0.76);
        slices.push_back(one);
    }
    for (std::size_t i = 0; i < now.meansOf.size(); ++i)
    {
        const FieldSlice& slice = now.meansOf[i];
        ShownSlice one;
        one.name = m_text("order." + slice.name);
        one.icon = "image( \"images/order_" + slice.name + ".png\" contain center center )";
        one.from = static_cast<float>(28.0 + 28.0 * i + 0.8);
        one.to = static_cast<float>(28.0 + 28.0 * (i + 1) - 0.8);
        one.chosen = now.means == static_cast<int>(i);
        one.off = slice.off || slice.left > 0;
        one.ready = slice.left == 0;
        char note[24] = "";
        if (slice.left > 0)
            std::snprintf(note, sizeof note, "%d:%02d", slice.left / 60, slice.left % 60);
        one.note = slice.left == 0 ? Rml::String(m_text("order.ready")) : Rml::String(note);
        stands(one, 28.0 * (i + 1.5), 1.16);
        means.push_back(one);
    }
    // The vehicles that can fall, six of them about the one on which he is.
    std::vector<ShownFall> falls;
    std::size_t on = 0;
    for (std::size_t i = 0; i < now.rides.size(); ++i)
        on = now.rides[i].on ? i : on;
    const std::size_t kFalls = static_cast<std::size_t>(std::max(1, contents().whole("wheel.vehicles"))), from = now.rides.size() <= kFalls || on < 3 ? 0 : std::min(on - 2, now.rides.size() - kFalls);
    for (std::size_t i = from; i < now.rides.size() && i < from + kFalls; ++i)
    {
        const FieldRide& ride = now.rides[i];
        ShownFall one;
        char left[24];
        std::snprintf(left, sizeof left, "%d:%02d", ride.left / 60, ride.left % 60);
        one.icon = ride.icon.empty() ? Rml::String("image( \"images/order_vehicle.png\" contain center center )") : Rml::String("image( \"") + ride.icon + "\" contain center center )";
        one.name = ride.name;
        one.told = ride.why == "cooldown" ? std::string(left) : !ride.why.empty() ? m_text("ride." + ride.why) : ride.remain > 0 ? filled(m_text("ride.left"), "#", std::to_string(ride.remain)) : m_text("order.ready");
        one.on = ride.on;
        one.off = !ride.why.empty();
        falls.push_back(one);
    }
    bool alike = falls.size() == m_falls.size();
    for (std::size_t i = 0; alike && i < falls.size(); ++i)
        alike = falls[i].name == m_falls[i].name && falls[i].told == m_falls[i].told && falls[i].on == m_falls[i].on && falls[i].off == m_falls[i].off && falls[i].icon == m_falls[i].icon;
    if (!alike)
        m_falls.swap(falls), m_model.DirtyVariable("wheelFalls"), m_changed = true;
    if (differs(m_slices, slices))
        m_slices.swap(slices), m_model.DirtyVariable("wheelSlices"), m_changed = true;
    if (differs(m_means, means))
        m_means.swap(means), m_model.DirtyVariable("wheelMeans"), m_changed = true;

    std::vector<ShownSeat> seats;
    int picked = 0;
    std::string whose;
    for (const FieldSeat& seat : now.seats)
    {
        ShownSeat one;
        one.number = std::to_string(seat.number);
        one.name = seat.name;
        one.picked = seat.picked;
        one.away = seat.away;
        one.bar = !now.commander;
        one.health = std::to_string(static_cast<int>(std::lround(100.0 * std::max(0.0, std::min(1.0, seat.health))))) + "%";
        const std::string far = seat.metres < 0 ? std::string() : std::to_string(seat.metres) + " m";
        const std::string about = now.commander ? seat.about + (seat.men ? " \xC2\xB7 " + counted("order.man", "order.men", seat.men) : std::string())
                                : seat.deaf ? m_text("order.player") : seat.about;
        one.about = about.empty() || far.empty() ? about + far : about + " \xC2\xB7 " + far;
        picked += seat.picked;
        whose = seat.picked ? seat.name : whose;
        seats.push_back(one);
    }
    bool same = seats.size() == m_seats.size();
    for (std::size_t i = 0; same && i < seats.size(); ++i)
        same = seats[i].name == m_seats[i].name && seats[i].about == m_seats[i].about && seats[i].health == m_seats[i].health && seats[i].picked == m_seats[i].picked
            && seats[i].away == m_seats[i].away && seats[i].number == m_seats[i].number;
    if (!same)
        m_seats.swap(seats), m_model.DirtyVariable("wheelSeats"), m_changed = true;

    put(m_commands, now.commander, "wheelCommands");
    put(m_aims, now.kind != "nothing", "wheelAims");
    put(m_wheelWho, Rml::String(picked == 1 ? whose : picked ? counted("order.pickedOne", now.commander ? "order.pickedSquads" : "order.picked", picked) : m_text(now.commander ? "order.nobody" : "order.all")), "wheelWho");
    const std::string kind = m_text("order.aim." + now.kind);
    put(m_wheelTarget, Rml::String(now.target.empty() ? kind : now.target), "wheelTarget");
    put(m_wheelAbout, Rml::String((now.target.empty() ? std::string() : kind + (now.metres < 0 ? "" : ", ")) + (now.metres < 0 ? std::string() : std::to_string(now.metres) + " m")), "wheelAbout");
    put(m_wheelTitle, Rml::String(now.commander ? m_text("order.squads") : now.title), "wheelTitle");
    put(m_wheelKey, Rml::String(m_game.keyOf("radio")), "wheelKey");
    const double far = std::sqrt(now.x * now.x + now.y * now.y);
    char needle[48], seen[16];
    std::snprintf(needle, sizeof needle, "rotate(%.1fdeg)", std::atan2(now.x, -now.y) * 57.29578);
    std::snprintf(seen, sizeof seen, "%.2f", std::max(0.0, std::min(1.0, (far - 0.12) / 0.2)));
    put(m_needle, Rml::String(needle), "wheelNeedle");
    put(m_needleSeen, Rml::String(seen), "wheelNeedleSeen");
}

void Field::look()
{
    const FieldScreen now = m_game.fieldScreen();
    std::vector<ShownComrade> mates;
    for (const SquadMan& man : now.men)
    {
        const squads::State state = static_cast<squads::State>(man.state);
        const squads::Row row = squads::rowOf(static_cast<squads::Level>(now.level), static_cast<squads::Show>(now.list), state);
        if (!now.shown || row == squads::Row::None)
            continue;
        ShownComrade one;
        one.name = man.name;
        one.icon = man.icon.empty() ? Rml::String("none") : "image( \"" + man.icon + "\" contain center center )";
        one.state = man.state;
        one.whole = row == squads::Row::Whole;
        one.talks = man.talks;
        one.health = std::to_string(static_cast<int>(std::lround(100.0 * std::max(0.0, std::min(1.0, man.health))))) + "%";
        const std::string far = man.metres < 0 ? std::string() : man.metres < 1000 ? std::to_string(man.metres / 5 * 5) + " m"
                              : std::to_string(man.metres / 1000) + m_text("squad.comma") + std::to_string(man.metres % 1000 / 100) + " km";
        const std::string how = state == squads::State::Fine || state == squads::State::Hurt ? std::string()
                              : state == squads::State::Down && man.left >= 0 ? std::to_string(man.left) + " s"
                              : state == squads::State::Asks && man.asks ? m_text("squad.asks." + std::to_string(man.asks)) : m_text("squad.state." + std::to_string(man.state));
        one.told = how.empty() || far.empty() ? how + far : how + " \xC2\xB7 " + far;
        mates.push_back(one);
    }
    bool equal = mates.size() == m_mates.size();
    for (std::size_t i = 0; equal && i < mates.size(); ++i)
        equal = same(mates[i], m_mates[i]);
    const Rml::String says = now.shown && now.says ? Rml::String(m_text("squad.says." + std::to_string(now.says))) : Rml::String();
    if (says != m_says)
    {
        m_says = says;
        m_model.DirtyVariable("fieldSays");
        m_changed = true;
    }
    const auto percent = [](double part) { return Rml::String(std::to_string(static_cast<int>(1000.0 * std::max(0.0, std::min(1.0, part)) + 0.5) / 10.0).substr(0, 5) + "%"); };
    put(m_down, now.down, "fieldDown");
    put(m_roams, now.roams, "fieldRoams");
    m_game.mapWord(m_text("jam.told.map"));
    put(m_jamMap, now.jamMap, "jamMap");
    put(m_jamLock, now.jamLock, "jamLock");
    if (now.jamMap)
    {
        put(m_jamLeft, percent(now.mapX), "jamLeft");
        put(m_jamTop, percent(now.mapY), "jamTop");
    }
    if (now.roams)
    {
        put(m_giveKey, Rml::String(now.key), "downKey");
        char pace[32];
        std::snprintf(pace, sizeof pace, now.pace < 0.995 ? "\xC3\x97 %.2f" : now.pace < 9.95 ? "\xC3\x97 %.1f" : "\xC3\x97 %.0f", now.pace);
        put(m_roamPace, Rml::String(pace), "roamPace");
        put(m_roamGlides, now.glides, "roamGlides");
        put(m_roamHide, Rml::String(contents().word("roam.hide")), "roamHide");
        put(m_roamGlide, Rml::String(contents().word("roam.glide")), "roamGlide");
        m_bareAt = !now.bare ? -1.0 : m_bareAt < 0.0 ? m_now : m_bareAt;
        put(m_roamBare, now.bare ? (m_now - m_bareAt < 3.0 ? 1 : 2) : 0, "roamBare");      // the key that brings it back is told for a moment
    }
    if (now.down)
    {
        put(m_left, now.left < 0 ? Rml::String() : Rml::String(std::to_string(now.left) + " s"), "downLeft");
        put(m_part, percent(now.part), "downPart");
        put(m_medic, now.medic.empty() ? Rml::String(m_text("down.nobody")) : Rml::String(now.medic + " \xC2\xB7 " + std::to_string(now.metres) + " m"), "downMedic");
        put(m_giveKey, Rml::String(now.key), "downKey");
        put(m_gives, percent(now.gives), "downGives");
    }
    tellKiller(now.killer);
    m_shown = !mates.empty() || !says.empty() || now.down || now.roams || now.killer.shown || now.jamMap || now.jamLock;
    m_moves = !says.empty() || now.down;
    for (const ShownComrade& mate : mates)
        m_moves = m_moves || mate.talks;
    if (equal)
        return;
    m_mates.swap(mates);
    m_model.DirtyVariable("fieldMates");
    m_changed = true;
}

bool Field::update(int width, int height, float ratio, double now)
{
    if (!m_document)
        return false;
    m_now = now;
    if (now >= m_next || now < m_next - 2.0 * kPause)
    {
        m_next = now + (m_down ? 0.03 : m_killer ? 0.05 : kPause);          // the key that he holds is seen to work
        look();
        tune();
    }
    else if (m_line)
        tune();
    follow(m_game.fieldMoves(), width, height, ratio);
    turn();
    if (!m_shown && !m_followed && !m_wheel && !m_radio && !m_line)
        return false;
    const Rml::Vector2i size(width, height);
    if (size != m_context->GetDimensions() || ratio != m_ratio)
    {
        m_context->SetDimensions(size);
        m_context->SetDensityIndependentPixelRatio(ratio);
        m_ratio = ratio;
        m_changed = true;
    }
    if (m_changed)
        m_settles = now + 0.4;              // colours glide for a moment, and what opens comes in: without that the slice on which he is stayed one notch behind the wheel of his mouse
    if (m_changed || (now < m_settles && now > m_settles - 1.0) || m_moves || m_radio || m_line)          // else the last picture still holds: drawing it lays out nothing
        m_context->Update();
    m_changed = false;
    return true;
}

} // namespace modernmenu
#endif
