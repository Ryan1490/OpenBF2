// [CHOSEN, not recovered] DX11 renderer: what one shader reads of the text of its effect.
// Every variant of an effect brings the whole text of its file, with other values in a few places, and most of the shaders in it are the same as those
// of other variants all the same. Compiled from what they reach alone, they are found again (the file name of a compiled shader comes from its text), the
// compiler reads less, and the constants of a shader lie together instead of between those of all the others.
// The idea is trimSource() of the native compilers for macOS and Linux (Platform/Gfx/Effect/Native.cpp): 7,314 shaders of Devils Perch were 941.
#pragma once
#include "../../Gfx/Effect/FxParser.h"
#include <map>
#include <string>
#include <vector>

namespace bf2gfx11 {

class EffectText {
public:
    // `text`: that of one stage, preprocessed and without what only an effect has (bf2fx::compilerText).
    explicit EffectText(const std::string& text);
    const std::string& text() const { return text_; }
    // The functions and global declarations that `roots` reaches (the name of the entry point, or the text of a function that is added), in their order,
    // and whatever is neither of the two: structs, typedefs, prototypes. A global with a register of its own stays, as it holds that register.
    // Both the shader and what is linked from it have to be made from the same `out`: the places of the constants come from the declarations in it.
    // False where the text cannot be taken apart: it does not parse, or has a directive other than #line.
    bool shader(const std::string& roots, std::string& out) const;

private:
    struct Piece {
        std::string text;                   // without #line, runs of blanks as one
        std::vector<std::string> names;     // the words in it
        bool always;
    };
    std::string text_;
    std::vector<Piece> pieces_;
    std::map<std::string, std::vector<size_t>> owners_;     // of a function or a global: its pieces
    bool whole_;                                            // cannot be taken apart
};

} // namespace bf2gfx11
