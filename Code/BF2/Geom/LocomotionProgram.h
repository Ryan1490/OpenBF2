#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#11. Shared transition policies.
#include "LocomotionGraph.h"

namespace locomotion {

// A blend nominates a fade from the unique BF2 pose. Priority chooses
// the first active nomination. State transitions live in the timing
// tables and are deliberately not dependencies in the pose DAG.
enum class NodeKind : unsigned char {
    LegacyPose, GaitBlend, StanceBlend, TurnBlend, Priority, Output, CoverLayer
};
constexpr unsigned noInput = ~0u;
struct Node {
    NodeKind kind;
    unsigned a = noInput, b = noInput;
};
enum class GraphError { None, Size, Kind, Reference, Output, Source, Cycle, Unused, Settings };

struct Program {
    Graph settings{};
    NodeKind order[3]{};
    unsigned count = 0;
    GraphError error = GraphError::Size;
    bool cover = false; // [CHOSEN, not recovered] #22. Optional final layer before Output.

    constexpr Edge select(Edge stance, Edge gait, Edge turn) const
    {
        for (unsigned i=0; i<count; ++i) {
            const Edge edge = order[i]==NodeKind::StanceBlend ? stance :
                              order[i]==NodeKind::GaitBlend ? gait : turn;
            if (edge.ms) return edge;
        }
        return {};
    }
};

namespace detail {
constexpr unsigned maxNodes = 32;
struct Compiler {
    const Node* nodes;
    Program program{};
    unsigned char mark[maxNodes]{};
    unsigned visited = 0;

    // Bounded depth. Each candidate reads the same immutable pose, so
    // flattening first-use order needs neither a pose stack nor copies.
    constexpr GraphError visit(unsigned id)
    {
        if (mark[id]==1) return GraphError::Cycle;
        if (mark[id]==2) return GraphError::None;
        mark[id]=1;
        const Node& n=nodes[id];
        for (unsigned i=0; i<2; ++i) {
            const unsigned input=i ? n.b : n.a;
            if (input==noInput) continue;
            const auto error=visit(input);
            if (error!=GraphError::None) return error;
        }
        if (n.kind==NodeKind::StanceBlend || n.kind==NodeKind::GaitBlend ||
            n.kind==NodeKind::TurnBlend) {
            // Blend nodes consume LegacyPose directly. Repeated candidates
            // are pure and cannot change the result of a priority choice.
            if (nodes[n.a].kind!=NodeKind::LegacyPose) return GraphError::Reference;
            bool found=false;
            for (unsigned i=0;i<program.count;++i)
                if (program.order[i]==n.kind) found=true;
            if (!found) program.order[program.count++]=n.kind;
        }
        mark[id]=2;
        ++visited;
        return GraphError::None;
    }
};

template<unsigned N>
constexpr bool validTimes(const unsigned (&ms)[N][N])
{
    for (unsigned i=0;i<N;++i)
        for (unsigned j=0;j<N;++j)
            if (ms[i][j]>10000 || (i==j && ms[i][j])) return false;
    return true;
}
} // namespace detail

// Compile off the render path. Failure leaves no partial order to run.
constexpr Program compile(const Node* nodes, unsigned count, const Graph& settings)
{
    Program failure{};
    if (!nodes || !count || count>detail::maxNodes) return failure;
    if (settings.stopCm>=settings.startCm || settings.startCm>=10000 ||
        !detail::validTimes(settings.poseMs) || !detail::validTimes(settings.gaitMs)) {
        failure.error=GraphError::Settings;
        return failure;
    }
    unsigned root=noInput, sources=0;
    for (unsigned i=0;i<count;++i) {
        const Node& n=nodes[i];
        if (n.kind>NodeKind::CoverLayer) {
            failure.error=GraphError::Kind;
            return failure;
        }
        if (n.kind==NodeKind::Output) {
            if (root!=noInput) {
                failure.error=GraphError::Output;
                return failure;
            }
            root=i;
        }
        const bool source=n.kind==NodeKind::LegacyPose;
        sources+=source;
        if ((source ? n.a!=noInput : n.a>=count) ||
            (n.kind==NodeKind::Priority ? n.b>=count : n.b!=noInput)) {
            failure.error=GraphError::Reference;
            return failure;
        }
    }
    if (root==noInput || sources!=1) {
        failure.error=root==noInput ? GraphError::Output : GraphError::Source;
        return failure;
    }
    // A cover layer reads a complete pose once. Never feed its result
    // back into the locomotion choices or evaluate it in two branches.
    for (unsigned i=0;i<count;++i) {
        if (nodes[i].kind==NodeKind::CoverLayer && nodes[root].a!=i) {
            failure.error=GraphError::Reference;
            return failure;
        }
    }
    detail::Compiler compiler{nodes};
    failure.error=compiler.visit(root);
    if (failure.error!=GraphError::None) return failure;
    if (compiler.visited!=count) {
        failure.error=GraphError::Unused;
        return failure;
    }
    compiler.program.cover=nodes[nodes[root].a].kind==NodeKind::CoverLayer;
    compiler.program.settings=settings;
    compiler.program.error=GraphError::None;
    return compiler.program;
}

constexpr Node previewNodes[] = {
    {NodeKind::LegacyPose},
    {NodeKind::StanceBlend,0}, {NodeKind::GaitBlend,0}, {NodeKind::TurnBlend,0},
    {NodeKind::Priority,1,2}, {NodeKind::Priority,4,3}, {NodeKind::Output,5}
};
constexpr Program preview=compile(previewNodes,sizeof(previewNodes)/sizeof(Node),standard);
static_assert(preview.error==GraphError::None, "Invalid built-in locomotion graph");

template<class Matrix> struct Decision {
    const Matrix* pose;
    Edge edge;
};

// Borrow for the current palette only. No clip playback, event emission,
// matrix conversion or second publication. Invalid input cancels history.
template<class Matrix>
inline Decision<Matrix> evaluate(const Program& program, State& state, unsigned input,
                                 const Matrix* nativePose, unsigned bones)
{
    if (!nativePose || bones!=80 || program.error!=GraphError::None || !program.count) {
        state.ready=false;
        return {nativePose,{}};
    }
    return {nativePose,state.resolve(input,program.settings,program)};
}
} // namespace locomotion
