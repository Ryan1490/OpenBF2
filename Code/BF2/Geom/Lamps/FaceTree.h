// [CHOSEN, not recovered] docs/lamps.md. A tree of boxes over the faces of a level, for programs of the graphics card that follow a line through it. No engine and no
// Direct3D in it: it is built on a thread of its own, and Code/Tests/face_tree.cpp tries it on the processor.
#ifndef GEOM_LAMPS_FACETREE_H
#define GEOM_LAMPS_FACETREE_H

#include <vector>

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {

// Both as the programs have them (openbf2_lamptrace.hlsl).
struct TreeNode
{
    float    low[3];
    unsigned faces;             // of a leaf: the first, times 16, and how many; 0: the next node is inside of this one
    float    high[3];
    unsigned next;              // where to go on when the line misses the box, or when the leaf is done
};
struct TreeFace
{
    float    corner[3];
    unsigned colour;            // red, green and blue, eight bits each: what it throws back; above them 1 for the ground and 3 for water
    float    a[3], b0;          // its sides from there, and the way that it looks
    float    b[3], b1;
};

struct FaceTree
{
    std::vector<TreeNode> nodes;
    std::vector<TreeFace> faces;
};

// `corners`: nine numbers a face; `colours`: one a face. Faces without a size are left out.
void buildFaceTree(const float* corners, const unsigned* colours, int count, FaceTree& tree);

// The first face that the line meets, metres (`way` is one metre long), or `most`. For the tests, and for a few lines on the processor.
float meets(const FaceTree& tree, const float* from, const float* way, float least, float most, int* face = 0);

} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_LAMPS_FACETREE_H
