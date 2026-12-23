// [CHOSEN, not recovered] docs/pages.md, "The player's own arrangement". While a player arranges a page: a sheet over it (pages/arrange.rml) with
// a frame around each block, which he moves, sizes and hides. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_ARRANGE_H
#define MENU_MODERN_ARRANGE_H

#include "../../Game/Pages/PageLayout.h"
#include "../../Game/Pages/PageSheets.h"

#include <RmlUi/Core.h>

#include <functional>
#include <string>
#include <vector>

namespace modernmenu {

class Arranger final : public Rml::EventListener
{
public:
    typedef std::function<std::string(const std::string&)> Text;
    enum class Done { No, Keep, Leave, Export };

    Arranger(Rml::Context& context, Text text);
    ~Arranger() override;

    // `page` has been made with `now`, but shows what he has hidden. `shape`: of the window, width by height.
    bool begin(Rml::ElementDocument& page, const std::string& name, double shape, const dice::hfe::pages::Names& names, const dice::hfe::pages::Book& book,
               const dice::hfe::pages::Layout& now);
    void end();                                                 // the sheet goes; the page stays as it is
    bool open() const { return m_sheet != nullptr; }
    bool changed() const { return layout().text() != m_before.text(); }
    Done done();                                                // what he has pressed since the last call
    dice::hfe::pages::Layout layout() const;                    // with what he has changed

    void update();                                              // the frames lie on the blocks again, wherever those are now
    bool key(int virtualKey, bool shift, bool control);
    void back();                                                // Escape
    void tell(const std::string& words);                        // in the bar

    void ProcessEvent(Rml::Event& event) override;

private:
    struct Block
    {
        std::string              name, title, from;
        Rml::Element*            element;
        dice::hfe::pages::Limits limits;
        std::string              rule;                          // the transform that the sheets give it
        dice::hfe::pages::Moved  loaded, now;                   // when the page was made, and as he has it
        dice::hfe::pages::Box    rest;                          // where it stands when he has not moved it
        Rml::Element*            frame;
        bool                     there;                         // it is on the page at the moment
        dice::hfe::pages::Box    drawn, named;                  // of the frame and of the word on it, as they are now
        int                      rank;                          // the largest block has 1 and lies lowest
    };

    void   apply(Block& block);
    void   change(Block& block, dice::hfe::pages::Moved wanted, bool snaps, bool step);
    void   choose(int block);
    void   act(const std::string& what);
    void   hold();                                              // for undo
    void   guide(const std::vector<dice::hfe::pages::Guide>& guides);
    void   panel();
    void   framed();                                            // the frames and their names in order
    double line() const;                                        // of 1080, in pixels
    dice::hfe::pages::Box boxOf(Rml::Element* element) const;
    void   place(Rml::Element* element, const dice::hfe::pages::Box& box, dice::hfe::pages::Box& drawn, bool sized) const;     // when it is elsewhere now

    Rml::Context&                                      m_context;
    Text                                               m_text;
    Rml::ElementDocument*                              m_sheet = nullptr;
    std::string                                        m_page;
    double                                             m_shape = 0.0;
    dice::hfe::pages::Layout                           m_before;
    std::vector<Block>                                 m_blocks;
    int                                                m_chosen = -1;
    enum class Drag { None, Move, Size, Bar } m_drag = Drag::None;
    float                                              m_startX = 0.0f, m_startY = 0.0f;
    dice::hfe::pages::Moved                            m_start;
    std::vector<std::vector<dice::hfe::pages::Moved> > m_held;  // of all blocks, before each change
    bool                                               m_snaps = true, m_sure = false;
    Done                                               m_done = Done::No;
};

} // namespace modernmenu

#endif // MENU_MODERN_ARRANGE_H
