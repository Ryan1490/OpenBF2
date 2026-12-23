# Grid search

`[CHOSEN, not recovered]` Several times a frame, the client looks for the objects in view in `ObjectManager`'s grid. A level's
overgrowth puts one object there for every tree (`Overgrowth/OvergrowthCollision.con`), for bullets and vehicles to meet. The
overgrowth draws the trees itself and takes their geometry away from those objects (`OverGrowth`, `addStaticObjects`), so a frame has
nothing left to do for them. They stay visible, though: the shipped searches return every tree in view, and the drawing carries each
one through the sort, the occluders and the visual update. A level may have fifty thousand of them.

The three searches below leave those objects out without a visit to them. What is drawn, and in which order, is unchanged bit for bit.

| Search | Caller | What it is after |
|---|---|---|
| drawn | `ObjectDrawer::updateVisible` and `draw` | what a frame has something to do for |
| ahead | `Renderer::geometryStreamTick` | objects that have a geometry |
| moving | `BF2FrameInterpolator`, `SplitStep` | objects with mobile physics |

## What the trees know

Each leaf of the two static trees (`BinTreeCuller`) says which of these three its object is good for, and each branch what the leaves
below it say together (`GridContent`, `Scene/Object/GridSearch.h`). A search leaves a branch that holds nothing for it.

- The trees keep the shape that the shipped code gives them. Every other search (rays, spheres, boxes, lines, the threads of
  `docs/jobs.md`) runs the shipped code and finds the same objects in the same order. A third tree for these objects would have changed
  that order.
- The contents are read at the first such search after a level is loaded, then follow each change: `Object::updateFlags`,
  `setBoundRadiusIsDirty` (a geometry or a child, come or gone), an object that moves, comes or goes, and `DecalManager::addInstance`.
- A dedicated server makes none of these searches, reads no content and does none of this work.

## Still objects

An object is still when drawing it changes nothing: a plain `SimpleObject` with no geometry, no child, no visual update, no geometry
part, and that never had a decal. A bullet hole on a trunk is drawn because `ObjectDrawer` tells the tree's `DecalObject` that it is in
view, so a tree that was hit once is searched, sorted and tested as shipped from then on.

`ObjectDrawer`'s sort takes an object without a geometry for the equal of any other. That is no order, and where such objects stand in
the list decides how the others come out. A still object therefore leaves a null in its place, the list is sorted as shipped, and the
nulls go after the sort. A branch wholly in view that has only still objects says how many places it stands for; at the edge of the
view, they are tested one by one as shipped.

The culling overlay (`showCullStats`) counts the still objects that an occluder hides: with it, `ObjectDrawer` searches as
shipped. So does a frame that the monitor samples.

## Measuring and checking

| Setting | Effect |
|---|---|
| `game.gridSearch 0` (console, a mod's `.con`, also typed in the game) | every search as shipped from the next one on; `1` goes back, no value shows the setting. Default `1` |
| `BF2_GRID_MARKS` (environment, like all below) | `0` searches as shipped from the start, whatever the command says, `1` (the default) as above, `2` changes sides every two seconds, to compare both in the same battle |
| `BF2_GRID_LOG=<file>` | one line every two seconds: searches of each kind, objects found, places left out, milliseconds per search |
| `BF2_GRID_CHECK=1` | repeats every search as shipped and compares the lists object by object, in order; does it again after `ObjectDrawer`'s sort, where every object left out must have nothing to draw; reads all the contents again every two seconds. The log then ends with the objects compared, those that differed, and the nodes whose content was wrong |
| `BF2_GRID_CHECK=2` | also calls one object in 64 still when it is not, to show that a difference is reported |

Measured on a mod level with 47,801 trees, 77,281 objects in the grid, in a recorded fly-by at 3440x1440: a frame asked
the static trees for 77,900 nodes, and 9,590 of the 11,018 objects found for the drawing were still. The game thread goes from 3.23 to
2.23 ms a frame with Direct3D 12 and from 3.33 to 2.11 ms with Direct3D 9, more than the searches alone cost: those objects no longer go through the sort, the occluders and the visual update
either. The first searches after a level is loaded read every content, once, some 10 ms there. A node takes 72 bytes instead of 64.
On a level with few trees, a battle of 32 bots goes from 2.30 to 2.15 ms.

With `BF2_GRID_CHECK=1`, 863 million objects compared and none different: six levels with 314 to 47,801 trees, up to 4 km wide, then
matches with up to 64 bots, local, hosted with a guest who joined under way, and on a dedicated server, over a new round and a change of
level.

`bf2_grid_search_check` needs no game file. It compares the searches with the shipped one over random trees, views and changes.
`bf2_grid_search_check time` prints what both cost in a forest.
