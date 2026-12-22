// [CHOSEN, not recovered] docs/maps.md. While it loads a level, the client of a server opens only what is in an archive, and names
// with "png" in them (FRM_ArchivesOnly, GameClient): altered models and textures are of no use then. The pictures, the minimap and the
// words of a level lie beside its archives and give nothing away. For as long as one of these lives, they can be opened.
#ifndef MENU_LOOSEFILES_H
#define MENU_LOOSEFILES_H

#include "../IO/File/FileManager.h"

namespace dice {
namespace hfe {

class LooseFiles
{
public:
    LooseFiles() : m_before(io::fileManager ? io::fileManager->getFileResolveMode() : 0) { set(io::FRM_Any); }
    ~LooseFiles() { set(m_before); }

private:
    LooseFiles(const LooseFiles&);
    LooseFiles& operator=(const LooseFiles&);

    static void set(int mode)
    {
        if (io::fileManager)
            io::fileManager->setFileResolveMode(mode);
    }

    const int m_before;
};

} // namespace hfe
} // namespace dice

#endif // MENU_LOOSEFILES_H
