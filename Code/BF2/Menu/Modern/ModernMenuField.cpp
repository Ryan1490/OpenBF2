// [CHOSEN, not recovered] See ModernMenuField.h and docs/squads.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuField.h"

#include "../../Game/Squads/SquadRules.h"

#include <algorithm>
#include <cmath>

namespace modernmenu {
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
    model.Bind("fieldMates", &m_mates);
    model.Bind("fieldSays", &m_says);
    model.Bind("fieldDown", &m_down);
    model.Bind("fieldRoams", &m_roams);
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
    if (now.roams)
        put(m_giveKey, Rml::String(now.key), "downKey");
    if (now.down)
    {
        put(m_left, now.left < 0 ? Rml::String() : Rml::String(std::to_string(now.left) + " s"), "downLeft");
        put(m_part, percent(now.part), "downPart");
        put(m_medic, now.medic.empty() ? Rml::String(m_text("down.nobody")) : Rml::String(now.medic + " \xC2\xB7 " + std::to_string(now.metres) + " m"), "downMedic");
        put(m_giveKey, Rml::String(now.key), "downKey");
        put(m_gives, percent(now.gives), "downGives");
    }
    m_shown = !mates.empty() || !says.empty() || now.down || now.roams;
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
    if (now >= m_next || now < m_next - 2.0 * kPause)
    {
        m_next = now + (m_down ? 0.03 : kPause);            // the key that he holds is seen to work
        look();
    }
    if (!m_shown)
        return false;
    const Rml::Vector2i size(width, height);
    if (size != m_context->GetDimensions() || ratio != m_ratio)
    {
        m_context->SetDimensions(size);
        m_context->SetDensityIndependentPixelRatio(ratio);
        m_ratio = ratio;
        m_changed = true;
    }
    if (m_changed || m_moves)                   // else the last picture still holds: drawing it lays out nothing
        m_context->Update();
    m_changed = false;
    return true;
}

} // namespace modernmenu
#endif
