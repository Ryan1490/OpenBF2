#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Runs only while staging
// data is live, after skipped LODs are rebased, before the GPU upload.
#include "HybridBody.h"
namespace dice { namespace hfe { namespace geom {

inline void buildBodyIndices(SkinnedMeshTemplate& mesh) {
    if (!mesh.m_vertexData || !mesh.m_indexData || mesh.m_primitiveType!=4 ||
        mesh.m_vertexStride!=52 || mesh.m_vertexCount>1000000 || mesh.m_indexCount>3000000 ||
        mesh.m_geoms.size()!=mesh.m_materials.size()) return;
    const auto* vertices=static_cast<const unsigned char*>(mesh.m_vertexData);
    // Geometry 1 is the soldier body. The kit may select another geometry.
    for (unsigned g=0;g<mesh.m_geoms.size() && g<8;++g) {
        auto& table=mesh.m_materials[g];
        const auto& lods=mesh.m_geoms[g].lods;
        if (table.empty() || table.size()!=lods.size()) continue;
        const auto& lod=lods[0];
        const auto& source=table[0];
        if (source.empty() || source.size()>4 || lod.paletteCount!=source.size()) continue;
        unsigned mask=0,budget=0;
        bool valid=true;
        for (unsigned m=0;m<source.size();++m) {
            const auto& mat=source[m];
            const auto& parts=lod.parts[m];
            if (parts.empty() || parts.size()>26 || mat.primitiveCount>100000 ||
                !hybrid::range(mat.vertexStart,mat.vertexCount,mesh.m_vertexCount) ||
                !hybrid::range(mat.indexStart,3*mat.primitiveCount,mesh.m_indexCount)) valid=false;
            for (const auto& part:parts) {
                const unsigned id=unsigned(part.partId);
                if (id>=80) valid=false;
                if (id<=13) mask|=1u<<id;
            }
            budget+=3*mat.primitiveCount;
        }
        // Excludes arm-only palettes and rigid attachments to a single bone.
        if (!valid || !(mask&(mask-1)) || !budget || budget>600000) continue;
        std::vector<unsigned short> extra;
        extra.reserve(budget);
        unsigned starts[4]{},counts[4]{};
        for (unsigned m=0;valid && m<source.size();++m) {
            const auto& mat=source[m];
            starts[m]=mesh.m_indexCount+unsigned(extra.size());
            const unsigned short* tri=mesh.m_indexData+mat.indexStart;
            for (unsigned t=0;valid && t<mat.primitiveCount;++t,tri+=3) {
                bool keep=true;
                for (int j=0;j<3;++j) {
                    if (tri[j]>=mat.vertexCount) { valid=false; break; }
                    const int c=hybrid::corner(vertices+52*(mat.vertexStart+tri[j]),lod.parts[m]);
                    if (c<0) valid=false;
                    if (c!=1) keep=false;
                }
                if (keep && valid) { extra.insert(extra.end(),tri,tri+3); ++counts[m]; }
            }
        }
        if (!valid || extra.empty()) continue;
        // A private material row outside the advertised LODs. Never add a
        // geometry LOD. finalizeMaterials binds GPU buffers and retains each
        // parameter texture. The raw texture vector borrows the original row's
        // references and is not part of the retail m_lodCounts release loop.
        SkinnedMeshTemplate::LodMaterials filtered(source.size(),SkinnedMeshMaterial(true));
        for (unsigned m=0;m<source.size();++m) {
            filtered[m]=source[m];
            filtered[m].indexStart=starts[m];
            filtered[m].primitiveCount=counts[m];
        }
        const unsigned total=mesh.m_indexCount+unsigned(extra.size());
        auto* data=static_cast<unsigned short*>(::renddx9abi::engineAlloc(2u*total));
        if (!data) continue;
        std::memcpy(data,mesh.m_indexData,2u*mesh.m_indexCount);
        std::memcpy(data+mesh.m_indexCount,extra.data(),2u*extra.size());
        ::renddx9abi::engineFree(mesh.m_indexData);
        mesh.m_indexData=data;
        mesh.m_indexCount=total;
        table.emplace_back();
        table.back().swap(filtered);
    }
}
}}}
