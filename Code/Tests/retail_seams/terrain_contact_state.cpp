// [TEMP] [CHOSEN, not recovered] Real terrain TU and caller-supplied grid answers.
#include "../../BF2/Physics/Heightmap.cpp"
namespace dice { namespace hfe { namespace modlog { void wrong(const char*, ...) {} } } }     // Heightmap.cpp says there what is missing
#include "terrain_contact_state.h"
namespace retail_seam {
void TerrainContactFixture::setQueryState(int x,int z,const dice::hfe::Vec3& scale,
                                        const dice::hfe::Vec3& inverse,bool phong)
{
    m_posX=x; m_posZ=z; m_scale=scale; m_invScale=inverse;
    m_usePhongNormalInterpolation=phong;
}
int TerrainContactFixture::getHeightFromGrid(int x,int z) const
{ return sample ? sample(context,x,z) : Heightmap::getHeightFromGrid(x,z); }
void TerrainContactFixture::setRaySlopes(float dzdx,float dxdz,float dydx,float dydz,
                                       bool zeroX,bool zeroZ)
{
    m_rayDzOverDx=dzdx; m_rayDxOverDz=dxdz;
    m_rayDyOverDx=dydx; m_rayDyOverDz=dydz;
    m_rayZeroDeltaX=zeroX; m_rayZeroDeltaZ=zeroZ;
}
unsigned char TerrainContactFixture::getMaterialFromGrid(int x,int z) const
{ return material ? material(context,x,z) : Heightmap::getMaterialFromGrid(x,z); }
void TerrainContactFixture::setWaterGrid(const float* samples)
{
    setSize(9,9);
    m_quadTreeLevels=3;
    if (!m_waterData) m_waterData=new float[16];
    for (int i=0;i<16;++i) m_waterData[i]=samples[i];
}
unsigned char TerrainContactFixture::waterTreeCell(int level,int index) const
{ return m_waterQuadTree[level][index]; }
}
