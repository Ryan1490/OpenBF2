// Binary-tree object culler. [INFERRED] Source placement beside ObjectManager.

#ifndef SCENE_OBJECT_BINTREECULLER_H
#define SCENE_OBJECT_BINTREECULLER_H

#include "ICuller.h"
#include "GridSearch.h"           // [CHOSEN, not recovered] docs/grid-search.md
#include "../../Math/Frustum.h"   // the frustum query copies its argument into the instance
#include <string>

namespace dice {
namespace hfe {
namespace io { class INonlinearStream; }
namespace world {

class IObjectTemplate;

class BinTreeCuller : public ICuller
{
public:
    BinTreeCuller();
    static IBase* create(unsigned int iid, IBase* outer);

    virtual void  addRef();
    virtual int   getRef();
    virtual int   release();
    virtual void* queryInterface(unsigned int iid) const;

    // Shipped copy/paste defect: both culler implementations report CID_QuadTreeCuller.
    virtual unsigned int getClassID() const;
    virtual CullerObject* createObject(const Vec3& position, float radius, IObject* object);
    // getNumberOfObjects intentionally inherited from ICuller (always zero in the BinTree table).
    virtual void initQuadTree(const Vec3&, float, float, float);
    virtual void destroyObject(CullerObject* object);
    virtual CullerObject* updateObject(CullerObject* object, const Vec3& position, float radius);
    virtual void optimize();
    virtual void clear();
    virtual void getAllObjects(std::vector<IObject*>& out);

#if defined(_WIN32)
    virtual void getObjects(const Frustum& frustum, std::vector<IObject*>& visible,
                            std::vector<IObject*>& allVisible, ObjectPredicator* predicator);
    virtual void getObjects(const Vec3& minimum, const Vec3& maximum,
                            std::vector<IObject*>& out, ObjectPredicator* predicator);
    virtual void getObjects(const Vec3& centre, float radius,
                            std::vector<IObject*>& out, ObjectPredicator* predicator);
    virtual void getObjects(const Vec3& from, const Vec3& to,
                            std::vector<std::pair<float, IObject*> >& out);
#else
    virtual void getObjects(const Vec3& from, const Vec3& to,
                            std::vector<std::pair<float, IObject*> >& out);
    virtual void getObjects(const Vec3& centre, float radius,
                            std::vector<IObject*>& out, ObjectPredicator* predicator);
    virtual void getObjects(const Vec3& minimum, const Vec3& maximum,
                            std::vector<IObject*>& out, ObjectPredicator* predicator);
    virtual void getObjects(const Frustum& frustum, std::vector<IObject*>& visible,
                            std::vector<IObject*>& allVisible, ObjectPredicator* predicator);
#endif

    virtual void clearGetObjects();
    virtual void appendGetObjects(const Vec3& centre, float radius,
                                  std::vector<IObject*>& out,
                                  ObjectPredicator* predicator);
    virtual ~BinTreeCuller();
    virtual bool readObjects(const Vec3& from, const Vec3& direction,
                             LineScratch& scratch) const;    // [CHOSEN, not recovered] docs/jobs.md
    // [CHOSEN, not recovered] docs/grid-search.md, these three and contentOf.
    virtual bool getObjectsWith(unsigned int wanted, const Frustum& frustum, std::vector<IObject*>& visible,
                                std::vector<IObject*>& allVisible, ObjectPredicator* predicator);
    virtual void contentChanged(CullerObject* object, bool marked);
    virtual unsigned int wrongContent() const;
    // What an object holds. Set by the host that searches this way; without it getObjectsWith is not offered and costs nothing.
    static GridMark (*contentOf)(IObject* object, bool marked);

    // The dedicated ELF acknowledges these operations without reading or writing a file.
    // [INFERRED] int return type: only constant eax=1 is observable; no callers in the ELF.
    int save(const std::string& filename);
    int load(const std::string& filename);

private:
    // Exact 0x28-byte x86 layout.  Internal nodes reuse the leaf object word for two 16-bit
    // balancing metrics, exactly as calcWeightsAndMaxDepths does in the retail implementation.
    struct Node : public CullerObject
    {
        explicit Node(BinTreeCuller* owner);

        bool isInternal() const { return left != 0; }
        bool updateNodePosAndRadius();
        bool joinContent();                 // [CHOSEN, not recovered] docs/grid-search.md. True when it changed
        void propagateWeightAndMaxDepth();

        Node* left;                         // +0x08
        Node* right;                        // +0x0C
        Node* parent;                       // +0x10
        Vec3  position;                     // +0x14
        float radius;                       // +0x20
        union
        {
            IObject* object;                // leaf +0x24
            struct
            {
                unsigned short weight;      // internal +0x24
                unsigned short maxDepth;    // internal +0x26
            } metrics;
        } payload;
        // [CHOSEN, not recovered] docs/grid-search.md. Past the shipped layout: a leaf's own, the union and the sum in a branch.
        unsigned int  still;
        unsigned char content;
        bool          marked;               // leaf: contentChanged said so
    };

    void insertNode(Node* start, Node* node);
    void insertNode(Node* node);
    void removeNode(Node* node);
    void updateNodePosAndRadius(Node* node);
    void clear(Node* node);
    void getAllObjects(Node* node);
    // Uses the original fixed traversal scratch; depth must leave room for all descendants.
    void getAllObjects(Node* node, int depth);
    void getObjectsByOriginAndRadius(Node* node);
    void getObjectsInBoxByStartAndEndPos(Node* node);
    void getDirectionObjects(Node* node);
    struct LineWalk;                          // [CHOSEN, not recovered] docs/jobs.md
    static void readDirectionObjects(const Node* node, const LineWalk& walk);
    // The frustum walk. Names attested from the symbolised ELF's own symbol table -
    // dice's own `NonPred` suffix confirms the predicator really is specialised out of the hot
    // path rather than tested per node.
    void getObjectsByFrustum(Node* node);
    void getObjectsByFrustumNonPred(Node* node);
    void getAllObjectsNonPred(Node* node);
    // [CHOSEN, not recovered] docs/grid-search.md. The same two walks for getObjectsWith, and what keeps the contents right.
    void getObjectsByFrustumWith(Node* node);
    void getAllObjectsWith(Node* node);
    static void readContent(Node* leaf);
    static void learnContent(Node* node);
    static unsigned int wrongContent(const Node* node);
    void contentMoved(Node* branch);        // its children changed
    // getAllObjects(Node*) above is ELF 0x8304CF0 - the wholly-inside collector this query uses.
    void calcWeightsAndMaxDepths(Node* node);
    void balanceTree(Node* node, int depth);

    void saveObject(io::INonlinearStream* stream, IObject* object);
    void saveTree(io::INonlinearStream* stream, Node* node, int& index);
    // [UNRESOLVED] Source-level result type: the ELF only materializes eax=0 and has no callers.
    unsigned int loadObject(io::INonlinearStream* stream, const IObjectTemplate* objectTemplate);
    void loadTree(io::INonlinearStream* stream, Node* node, std::vector<IObject*>* objects,
                  std::vector<Node*>* nodes);

    friend struct CullerTraversalFixture; // [TEMP] Content-free access to the unused walk.

    static unsigned short nodeWeight(const Node* node);
    static unsigned short nodeMaxDepth(const Node* node);

    int   m_refCount;                         // ELF +0x04
    Node* m_root;                             // ELF +0x08
    bool  m_locked;                           // ELF +0xA44
    bool  m_contentKnown;                     // [CHOSEN, not recovered] docs/grid-search.md. From the first getObjectsWith on
    unsigned int m_queryWanted;               // the same

    // Retail stores traversal state in the culler object as well.  Names are inferred; the
    // set-before-walk and recursive-use sequence is exact.
    std::vector<IObject*>* m_queryOut;          // PE/ELF +0x238, all object-vector queries
    ObjectPredicator*      m_queryPredicator;  // ELF +0x0C
    // PE/ELF +0x10: sphere/frustum centre and line midpoint share storage.
    union
    {
        Vec3 m_queryOrigin;
        Vec3 m_directionMidpoint;
    };
    float                  m_queryRadius;     // PE/ELF +0x4C, also the line half-length

    // Instance scratch for frustum traversal; recursive walkers only take Node pointers.
    // This compact native layout does not reproduce original embedded-frustum offsets.
    Frustum                m_queryFrustum;      // ELF +0x50 - a copy, not the caller's object
    std::vector<IObject*>* m_queryAllVisible;   // ELF +0x23C - objects straddling the boundary
    // [INFERRED] Instance scratch for direction traversal. Queries share the existing output
    // pointer, so the recursive walker only needs a Node argument and is not reentrant.
    // PE/ELF +0x1C: line start and box minimum share storage.
    union
    {
        Vec3 m_directionStart;
        Vec3 m_boxMinimum;
    };
    // PE/ELF +0x28: line end and box maximum share storage.
    union
    {
        Vec3 m_directionEnd;
        Vec3 m_boxMaximum;
    };
    Vec3 m_direction;                        // ELF +0x34
    Vec3 m_directionOverLengthSquared;       // ELF +0x40
    // The line query reuses the traversal word; native fields keep separate storage.
    std::vector<std::pair<float, IObject*> >* m_directionOut; // ELF +0x240

    // [INFERRED] Names. The walk's index zero is retail +0x244; on its final ascent it
    // increments the preceding +0x240 word before testing the depth. Keep that word in
    // the same array so starting at depth zero retains the store without an underflow.
    int m_traversalChild[257];                  // ELF +0x240..+0x640, index is depth + 1
    Node* m_traversalNode[256];                // ELF +0x644..+0xA40; lock is at +0xA44
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // SCENE_OBJECT_BINTREECULLER_H
