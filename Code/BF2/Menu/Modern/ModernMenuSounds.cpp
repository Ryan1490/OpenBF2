// [CHOSEN, not recovered] See ModernMenuSounds.h and docs/pages.md.
#if defined(BF2_MODERN_MENU_UI)
#include "ModernMenuSounds.h"
#include "ModernMenuGame.h"

#include "../../Game/Pages/PageContents.h"

namespace modernmenu {

using dice::hfe::pages::contents;

namespace {

// The whole of what one presses there: the outermost element with a hand on it. The pointer is inherited, so what lies in a button has it as well.
Rml::Element* pressable(Rml::Element* element)
{
    Rml::Element* found = nullptr;
    for (Rml::Element* one = element; one && one->GetComputedValues().cursor() == "pointer"; one = one->GetParentNode())
        found = one;
    return found;
}

// What the mod wants for this one: sounds.<its id>.button, else sounds.<its class>.button, from the inside out and whatever the capitals are.
std::string wantedAt(Rml::Element* element, const Rml::Element* last)
{
    const std::vector<std::string> all = contents().between("sounds.", ".button");
    const auto wanted = [&all](const Rml::String& name) {
        for (const std::string& one : all)
            if (Rml::StringUtilities::ToLower(one) == Rml::StringUtilities::ToLower(name))
                return contents().word("sounds." + one + ".button");
        return std::string();
    };
    for (Rml::Element* one = all.empty() ? nullptr : element; one; one = one->GetParentNode())
    {
        std::string found = one->GetId().empty() ? std::string() : wanted(one->GetId());
        Rml::StringList classes;
        Rml::StringUtilities::ExpandString(classes, one->GetClassNames(), ' ');
        for (const Rml::String& name : classes)
            found = found.empty() ? wanted(name) : found;
        if (!found.empty())
            return found;
        if (one == last)
            break;
    }
    return std::string();
}

bool within(Rml::Element* element, const Rml::Element* last, const char* name)
{
    for (Rml::Element* one = element; one; one = one->GetParentNode())
    {
        if (one->IsClassSet(name))
            return true;
        if (one == last)
            break;
    }
    return false;
}

Rml::Element* switchIn(Rml::Element* element)
{
    if (element->IsClassSet("switch"))
        return element;
    Rml::ElementList all;
    element->GetElementsByClassName(all, "switch");
    return all.size() == 1 ? all[0] : nullptr;
}

} // anonymous namespace

void Sounds::listen(Rml::Context& context)
{
    Rml::Element* const root = context.GetRootElement();
    root->AddEventListener("click", this, true);            // before the page answers the press, and after
    root->AddEventListener("click", this, false);
    root->AddEventListener("mouseover", this, false);
}

void Sounds::ProcessEvent(Rml::Event& event)
{
    Rml::Element* const target = event.GetTargetElement();
    if (!target)
        return;
    if (event.GetId() == Rml::EventId::Mouseover)
    {
        const std::string& sound = contents().word("sounds.hover");
        Rml::Element* const now = pressable(target);
        const Rml::String over = now ? now->GetAddress(true, true) : Rml::String();
        const double time = Rml::GetSystemInterface()->GetElapsedTime();
        const bool other = over != m_over;
        m_over = over;
        if (now && other && !sound.empty() && sound != "none" && (time - m_overAt > 0.05 || time < m_overAt))
        {
            m_overAt = time;
            m_game.sound(sound);
        }
        return;
    }
    Rml::Element* const button = pressable(target);
    if (event.GetPhase() == Rml::EventPhase::Capture)
    {
        m_before = m_game.said;
        m_game.at = button ? wantedAt(target, button) : std::string();
        return;
    }
    // Whoever answered it has said what it was, or there is nothing to press.
    if (m_game.said == m_before && button && !within(target, button, "off"))
    {
        bool tab = false;
        for (const std::string& name : contents().list("sounds.tabs"))
            tab = tab || within(target, button, name.c_str());
        const Rml::Element* const turns = switchIn(button);
        m_game.say(tab ? "tab" : turns ? (turns->IsClassSet("on") ? "off" : "on") : "press");
    }
    m_game.at.clear();
}

} // namespace modernmenu
#endif
