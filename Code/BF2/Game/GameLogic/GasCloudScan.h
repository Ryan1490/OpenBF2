// [CHOSEN, not recovered] docs/reconstruction-choices.md "One gas cloud scan a frame".

#ifndef GAME_GAMELOGIC_GASCLOUDSCAN_H
#define GAME_GAMELOGIC_GASCLOUDSCAN_H

#include <vector>

namespace dice {
namespace hfe {
namespace geom { class IParticleSystemInstance; }
namespace world {

/// Finds the gas clouds among the particle systems, once for every player that asks.
/// The systems it looked at must keep their places while it lives; new ones may follow them.
/// @tparam System Particle system with getTemplate()->getGasCloudType(), zero for a system that is no gas cloud.
template <typename System>
class GasCloudScan
{
public:
    typedef std::vector<System*> List;

    GasCloudScan() : m_opened(false), m_systems(0), m_looked(0) {}

    /// Whether open() was called.
    bool isOpen() const { return m_opened; }

    /// Sets the live list of systems; null when there is no particle system at all.
    void open(const List* systems)
    {
        m_opened = true;
        m_systems = systems;
    }

    /// @return The nth gas cloud in the order of the list, or null after the last. The size of the list is read again each time.
    System* cloud(unsigned int n)
    {
        if (!m_systems)
            return 0;
        while (m_clouds.size() <= n && m_looked < m_systems->size())
        {
            if ((*m_systems)[m_looked]->getTemplate()->getGasCloudType())
                m_clouds.push_back(m_looked);
            ++m_looked;
        }
        return n < m_clouds.size() ? (*m_systems)[m_clouds[n]] : 0;
    }

    /// The scan shared by the players being updated; null outside the frame's loop over them.
    static GasCloudScan*& shared()
    {
        static GasCloudScan* scan = 0;
        return scan;
    }

private:
    bool                      m_opened;
    const List*               m_systems;
    std::vector<unsigned int> m_clouds;     // places in the list
    unsigned int              m_looked;     // systems already looked at
};

/// Shares one scan for as long as it lives.
template <typename System>
class SharedGasCloudScan
{
public:
    SharedGasCloudScan() : m_previous(GasCloudScan<System>::shared()) { GasCloudScan<System>::shared() = &m_scan; }
    ~SharedGasCloudScan() { GasCloudScan<System>::shared() = m_previous; }

private:
    SharedGasCloudScan(const SharedGasCloudScan&);
    SharedGasCloudScan& operator=(const SharedGasCloudScan&);

    GasCloudScan<System>  m_scan;
    GasCloudScan<System>* m_previous;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif
