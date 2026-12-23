#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. Compiled during bundle
// registration. No path, animation name lookup or allocation at sampling.
#include "FootMarkers.h"
#include "../../Geom/VisualLayers.h"
#include <cstdint>
namespace dice { namespace anim { namespace actions {
using namespace hfe::geom::body;
struct Context { unsigned pose,gait,view,aim,support,equipment; };
struct Rule {
    char source[64],clip[64];
    unsigned selector[6], specificity, mask;
    bool matches(Context c) const {
        const unsigned values[]={c.pose,c.gait,c.view,c.aim,c.support,c.equipment};
        const unsigned limits[]={2,3,2,1,1,3};
        for (int i=0;i<6;++i) if (values[i]>limits[i] ||
            (selector[i]!=9 && selector[i]!=values[i])) return false;
        return true;
    }
};
struct Catalog {
    struct Signal { char name[64]; unsigned phase; bool supported; };
    Signal signals[48]{};
    unsigned signalCount=0;
    Rule rows[128]{};
    unsigned size=0;
    static bool name(const char* s) {
        if (!*s) return false;
        for (;*s;s++) if (!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||
                            (*s>='0'&&*s<='9')||*s=='_'||*s=='-'||*s=='.')) return false;
        return true;
    }
    bool line(const char* s) {
        while (*s==' ' || *s=='\t') ++s;
        if (!*s || *s=='#' || *s=='\r' || *s=='\n') return true;
        if (*s=='@') {
            Signal next{};
            unsigned contact; char tail;
            if (signalCount==48 || std::sscanf(s,"@equipment %63s %3u %3u %c",
                next.name,&next.phase,&contact,&tail)!=3 || !name(next.name) ||
                next.phase>3 || contact>1) return false;
            for (unsigned i=0;i<signalCount;++i)
                if (feet::same(signals[i].name,next.name)) return false;
            next.supported=contact!=0;
            signals[signalCount++]=next;
            return true;
        }
        Rule r{};
        char field[6][3],mask[16],tail;
        if (size==128 || std::sscanf(s,"%63s %2s %2s %2s %2s %2s %2s %63s %15s %c",
            r.source,field[0],field[1],field[2],field[3],field[4],field[5],r.clip,mask,&tail)!=9 ||
            !name(r.source) || !name(r.clip)) return false;
        const char maximum[]="232113";
        for (int i=0;i<6;i++) {
            const char v=field[i][0];
            if (field[i][1] || (v!='*' && (v<'0'||v>maximum[i]))) return false;
            r.selector[i]=v=='*'?9:unsigned(v-'0');
            if (v!='*') r.specificity++;
        }
        // A routed display action may never take over the firing hand.
        if (feet::same(mask,"support")) r.mask=Support;
        else if (feet::same(mask,"head")) r.mask=Head;
        else if (feet::same(mask,"gesture")) r.mask=Head|Support;
        else return false;
        for (unsigned j=0;j<size;++j) {
            const Rule& old=rows[j];
            if (old.specificity!=r.specificity || !feet::same(old.source,r.source)) continue;
            bool overlap=true;
            for (int i=0;i<6;++i) if (old.selector[i]!=9 && r.selector[i]!=9 &&
                old.selector[i]!=r.selector[i]) overlap=false;
            if (overlap) return false;
        }
        rows[size++]=r;
        return true;
    }
    bool load(std::FILE* file) {
        size=signalCount=0;
        if (!file) return false;
        char buf[192]; unsigned n=0, lines=0;
        int c;
        while ((c=std::fgetc(file))!=EOF) {
            if (!c || n==sizeof(buf)-1 || lines>=512) { size=signalCount=0; return false; }
            if (c!='\n') { buf[n++]=char(c); continue; }
            buf[n]=0;
            if (!line(buf)) { size=signalCount=0; return false; }
            ++lines; n=0;
        }
        buf[n]=0;
        if (std::ferror(file) || !line(buf)) { size=signalCount=0; return false; }
        return true;
    }
    struct Binding { const void* key; const void* manager; const char* name; };
    Binding bound[1024]{};
    // Index destination names per template at load time. Use 1-based
    // slot IDs to retain cheap zero initialization and bounded probes.
    unsigned short destinations[1024]{};
    unsigned nameHash(const void* manager,const char* text) const {
        unsigned n=hash(manager);
        for (;*text;++text) n=33*n+unsigned(*text>='A'&&*text<='Z'?*text+32:*text);
        return n&1023;
    }
    unsigned hash(const void* key) const {
        const auto n=reinterpret_cast<std::uintptr_t>(key)>>4;
        return unsigned(n^(n>>10))&1023;
    }
    void bind(const void* manager,const void* key,const char* text) {
        for (unsigned i=0;i<size+signalCount;++i) {
            const char* n=i>=size?signals[i-size].name:
                feet::same(text,rows[i].source)?rows[i].source:rows[i].clip;
            if (!feet::same(n,text)) continue;
            for (unsigned j=0;j<16;++j) {
                const unsigned slot=(hash(key)+j)&1023;
                auto& b=bound[slot];
                if (b.key) continue;
                const unsigned start=nameHash(manager,n);
                for (unsigned k=0;k<16;++k) {
                    auto& targetId=destinations[(start+k)&1023];
                    if (targetId) continue;
                    targetId=static_cast<unsigned short>(slot+1);
                    b={key,manager,n};
                    return;
                }
                return;
            }
            return;
        }
    }
    void unbind(const void* key) {
        if (!size && !signalCount) return;
        for (unsigned j=0;j<16;++j) {
            auto& b=bound[(hash(key)+j)&1023];
            if (b.key!=key) continue;
            const unsigned start=nameHash(b.manager,b.name);
            for (unsigned k=0;k<16;++k) {
                auto& id=destinations[(start+k)&1023];
                if (id && &bound[id-1]==&b) id=0;
            }
            b={};
        }
    }
    const Binding* find(const void* key) const {
        for (unsigned j=0;j<16;++j) {
            const auto& b=bound[(hash(key)+j)&1023];
            if (b.key==key) return &b;
        }
        return nullptr;
    }
    const Rule* resolve(const char* name,Context c) const {
        const Rule* best=nullptr;
        for(unsigned i=0;i<size;++i) {
            const auto& r=rows[i];
            if ((!best || r.specificity>best->specificity) && feet::same(name,r.source) &&
                r.matches(c)) best=&r;
        }
        return best;
    }
    const void* target(const Binding& from,const Rule& rule) const {
        const unsigned start=nameHash(from.manager,rule.clip);
        for(unsigned j=0;j<16;++j) {
            const unsigned id=destinations[(start+j)&1023];
            if (!id) continue;
            const auto& b=bound[id-1];
            if (b.manager==from.manager && b.key && feet::same(b.name,rule.clip)) return b.key;
        }
        return nullptr;
    }
};
inline Catalog& catalog() { static Catalog table{}; return table; }
}}}
