// [CHOSEN, not recovered] Ryan1490/OpenBF2#16. Static ambient zones only.
#ifndef BF2_SOUND_ZONE_INDEX_H
#define BF2_SOUND_ZONE_INDEX_H

#include <algorithm>
#include <cmath>
#include <vector>

namespace dice { namespace hfe { namespace acoustics {

struct Zone {
    float p[3], radius, height;
    int rank; // index in the manager's vector, including the original tie order

    bool contains(float x,float y,float z) const {
        const float dx=x-p[0], dy=y-p[1], dz=z-p[2];
        return radius*radius > dz*dz + dy*dy + dx*dx && (height==0 || height>=std::fabs(dy));
    }
    bool insideMargin(float x,float y,float z) const {
        Zone inner=*this;
        inner.radius-=(std::min)(0.6f, radius*0.05f);
        inner.height-=(std::min)(0.15f, height*0.05f);
        return inner.contains(x,y,z);
    }
    float weight(float x,float y,float z) const {
        if (!(radius>0) || !contains(x,y,z)) return 0;
        const float dx=x-p[0], dy=y-p[1], dz=z-p[2];
        const float depth=radius-std::sqrt(dx*dx+dy*dy+dz*dz);
        float w=depth/(std::min)(6.0f,radius*0.2f);
        if (height>0)
            w=(std::min)(w,(height-std::fabs(dy))/(std::min)(2.0f,height*0.2f));
        return (std::max)(0.0f,(std::min)(1.0f,w));
    }
};

// -2 = new view, -1 = silence. Never hold a template outside its authored bounds.
inline bool keepPrevious(int previous,int candidate,bool previousStillInside,bool insideMargin) {
    return candidate>=0 && previous!=candidate && previous!=-2 &&
           (previous==-1 || previousStillInside) && !insideMargin;
}

class ZoneIndex {
    struct Node {
        float low[3], high[3];
        int best, left, right, begin, end;
    };
    std::vector<Zone> zones;
    std::vector<Node> nodes;

    int split(int first,int end) {
        const int id=int(nodes.size());
        Node n={};
        n.begin=first; n.end=end;
        for (int i=first;i<end;++i) {
            const Zone& zone=zones[i];
            n.best=(std::max)(n.best,zone.rank);
            for (int a=0;a<3;++a) {
                const float extent=(a==1 && zone.height>0) ? (std::min)(zone.radius,zone.height) : zone.radius;
                const float lo=zone.p[a]-extent, hi=zone.p[a]+extent;
                if (i==first || n.low[a]>lo) n.low[a]=lo;
                if (i==first || n.high[a]<hi) n.high[a]=hi;
            }
        }
        nodes.push_back(n);
        if (end-first>8) {
            int axis=0;
            for (int a=1;a<3;++a)
                if (n.high[a]-n.low[a]>n.high[axis]-n.low[axis]) axis=a;
            const int mid=first+(end-first)/2;
            std::nth_element(zones.begin()+first,zones.begin()+mid,zones.begin()+end,
                [axis](const Zone& a,const Zone& b) { return a.p[axis]<b.p[axis]; });
            int left=split(first,mid), right=split(mid,end);
            if (nodes[left].best<nodes[right].best) std::swap(left,right);
            nodes[id].left=left;
            nodes[id].right=right;
        }
        return id;
    }

    template<bool secondary>
    void visit(int id,float x,float y,float z,int& best,unsigned* tests,int upper,int& budget) const {
        if (secondary && --budget<0) return;
        const Node& n=nodes[id];
        if (best>=n.best || x<n.low[0] || x>n.high[0] || y<n.low[1] ||
            y>n.high[1] || z<n.low[2] || z>n.high[2]) return;
        if (n.left) {
            visit<secondary>(n.left,x,y,z,best,tests,upper,budget);
            visit<secondary>(n.right,x,y,z,best,tests,upper,budget);
            return;
        }
        for (int i=n.begin;i<n.end;++i) {
            if (zones[i].rank<=best || (secondary && zones[i].rank>=upper)) continue;
            if (tests) ++*tests;
            if (zones[i].contains(x,y,z)) best=zones[i].rank;
        }
    }

public:
    bool ready() const { return !nodes.empty(); }
    void invalidate() { zones.clear(); nodes.clear(); }
    std::size_t bytes() const { return zones.capacity()*sizeof(Zone)+nodes.capacity()*sizeof(Node); }
    template<class ReadZone> void build(int count,ReadZone read) {
        invalidate();
        // One node per four entries or fewer at the leaves, plus internal nodes.
        if (count<32 || count>65536) return;
        zones.reserve(count);
        nodes.reserve(count/2+1);
        for (int i=0;i<count;++i) {
            Zone zone=read(i);
            if (!(zone.radius>=0 && zone.radius<=1.e7f && zone.height>=0) ||
                !(std::fabs(zone.p[0])<1.e7f && std::fabs(zone.p[1])<1.e7f &&
                  std::fabs(zone.p[2])<1.e7f)) {
                invalidate(); // retain the manager's ordinary scan on invalid data
                return;
            }
            zones.push_back(zone);
        }
        split(0,count);
    }
    int find(float x,float y,float z,unsigned* tests=nullptr) const {
        int best=-1;
        int unused=0;
        if (ready()) visit<false>(0,x,y,z,best,tests,0,unused);
        return best;
    }
    // A dense overlap must not turn a decorative second voice into a full scan.
    int below(float x,float y,float z,int upper,int lower) const {
        int best=lower-1, budget=96;
        if (ready() && upper>lower) visit<true>(0,x,y,z,best,nullptr,upper,budget);
        return budget<0 || best<lower ? -1 : best;
    }
};

} } }
#endif
