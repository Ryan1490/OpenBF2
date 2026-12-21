# Recast and Detour 1.6.0

`Recast/` and `Detour/` of [recastnavigation](https://github.com/recastnavigation/recastnavigation) tag `v1.6.0`
(commit `6dc1667f580357e8a2154c28b7867bea7e8ad3a7`, release of 21 May 2023), zlib license ([License.txt](License.txt)).
Archive `recastnavigation-1.6.0.zip` as served by GitHub, SHA-256
`8b50c62177249554b226514b307e6c529934a62b3926822777bf6abb8906a155`.

Used by the bots' navigation mesh ([docs/navmesh.md](../../../../docs/navmesh.md)), compiled into the AI library only.

Six things differ from the release, each marked `OpenBF2` in the source:

- `DT_POLYREF64` is defined in `Detour/Include/DetourNavMesh.h`, the place upstream gives for it: a soldier's mesh of a 4 km
  level has more tiles and polygons than a 32-bit reference holds.
- `DT_VIRTUAL_QUERYFILTER` is defined in `Detour/Include/DetourNavMeshQuery.h`, likewise meant for it: our filter looks at
  the square a polygon lies in.
- `addSpan` in `Recast/Source/RecastRasterization.cpp`: when two spans merge, the area is that of the higher top. The
  release compares the tops after it has made one of them, so whatever comes in under a higher top counts as level with it,
  and the better area of both wins: a floor buried in a steep bank made the bank walkable.
- `rcBuildContours` in `Recast/Source/RecastContour.cpp`: a contour counts before it has its two lists, and the set frees both.
  They are null until then, for our allocator throws when there is no memory left.
- `dtNavMeshQuery::raycast` in `Detour/Source/DetourNavMeshQuery.cpp` stops once its list of polygons is full. The release goes on
  without listing them. A level has some polygons without any area, or turned over: where such ones are neighbours a ray can
  go round from one to the next for ever.
- `dtNavMesh::init` in `Detour/Source/DetourNavMesh.cpp` counts its tiles only once it has them. The release counts them first, and
  when there is no memory for them its destructor goes through what is not there.

Left out: the CMake files, DebugUtils, DetourCrowd, DetourTileCache, the demo and the tests.
