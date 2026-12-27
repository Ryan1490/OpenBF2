#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#11. Visual contacts only.
// Authored times are thousandths of the source loop. Canonical phases 0
// and 1/2 denote the left and right plant, including across a loop seam.
#include "../../Geom/StrideCycle.h"
#include <cstdio>
#include <cstring>

namespace dice { namespace anim { namespace feet {
inline bool same(const char* a,const char* b) {
    auto fold=[](unsigned char c){return c>='A'&&c<='Z'?c+32:int(c);};
    while (*a && fold(*a)==fold(*b)) { ++a; ++b; }
    return *a==*b;
}
struct Contacts {
    float left, span;
    float at(float phase) const {
        const float u=phase*2;
        return locomotion::stride::wrap(left+(u<1?span*u:span+(1-span)*(u-1)));
    }
};
struct Table {
    struct Row { char name[64]; unsigned axis; Contacts contacts; };
    struct Binding { const void* key; Contacts axis[4]; };
    Row rows[96]{};
    Binding slots[128]{};
    unsigned size=0;
    bool line(const char* text) {
        while (*text==' ' || *text=='\t') ++text;
        if (!*text || *text=='#' || *text=='\n' || *text=='\r') return true;
        Row row{};
        unsigned a,b;
        char tail;
        if (size==96 || std::sscanf(text,"%63s %3u %4u %4u %c",row.name,&row.axis,&a,&b,&tail)!=4 ||
            a>=1000 || b>=1000 || row.axis>3) return false;
        const unsigned delta=(b+1000-a)%1000;
        if (delta<250 || delta>750) return false;
        for (unsigned i=0;i<size;++i)
            if (row.axis==rows[i].axis && same(rows[i].name,row.name)) return false;
        row.contacts={a*.001f,delta*.001f};
        rows[size++]=row;
        return true;
    }
    bool load(std::FILE* file) {
        *this={};
        if (!file) return false;
        char buf[192];
        unsigned lines=0,n=0;
        int c;
        while ((c=std::fgetc(file))!=EOF) {
            if (c==0 || n>=sizeof(buf)-1 || lines>=512) { size=0; return false; }
            if (c!='\n') { buf[n++]=char(c); continue; }
            buf[n]=0;
            if (!line(buf)) { size=0; return false; }
            n=0; ++lines;
        }
        buf[n]=0;
        if (std::ferror(file) || !line(buf)) { size=0; return false; }
        return true;
    }
    // Only at bundle creation/destruction. A full table keeps native timing.
    void bind(const void* key,const char* name) {
        if (!size || !key || !name) return;
        for (auto& s:slots) if (!s.key) {
            for (unsigned i=0;i<size;++i) if (same(name,rows[i].name)) {
                s.key=key;
                s.axis[rows[i].axis]=rows[i].contacts;
            }
            return;
        }
    }
    void unbind(const void* key) {
        if (size) for (auto& s:slots) if (s.key==key) s={};
    }
    const Contacts* find(const void* key,unsigned axis) const {
        if (size && axis<4 && key) for (const auto& s:slots)
            if (s.key==key) return s.axis[axis].span>0?&s.axis[axis]:nullptr;
        return nullptr;
    }
    float sample(const void* key,unsigned axis,float phase,float fallback) const {
        const auto* c=find(key,axis);
        return c?c->at(phase):locomotion::stride::wrap(phase+fallback);
    }
};
inline Table& table() {
    static Table contacts{};
    return contacts;
}
}}}
