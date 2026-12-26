// Floors and walkability from the server's own collision and pathing files, through the server's own code.
// stdin: "map x y z" per line, sorted by map and tile. stdout, same order: "floor nav":
//   floor  the building or doodad surface under z + 2 (VMAP::StaticMapTree::getHeight, 200 yd down), or "-"
//   nav    distance from the point to the nearest walkable navmesh polygon within 5 yd across and 12 yd up or down, or "-"
// Build and run: floors.py (a throwaway container; the data volume is mounted read-only).
#include "DetourCommon.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshQuery.h"
#include "MapDefines.h"
#include "MapTree.h"
#include "VMapMgr2.h"
#include <cmath>
#include <cstdio>
#include <memory>

static dtNavMesh* OpenMesh(std::string const& data, unsigned map)
{
    char name[300];
    snprintf(name, sizeof(name), "%s/mmaps/%03u.mmap", data.c_str(), map);
    FILE* file = fopen(name, "rb");
    if (!file)
        return nullptr;
    dtNavMeshParams params;
    bool ok = fread(&params, sizeof(params), 1, file) == 1;
    fclose(file);
    dtNavMesh* mesh = dtAllocNavMesh();
    return ok && dtStatusSucceed(mesh->init(&params)) ? mesh : nullptr;
}

static void AddTile(dtNavMesh* mesh, std::string const& data, unsigned map, int row, int column)
{
    char name[300];
    snprintf(name, sizeof(name), "%s/mmaps/%03u%02d%02d.mmtile", data.c_str(), map, row, column);
    FILE* file = fopen(name, "rb");
    if (!file)
        return;
    MmapTileHeader header;
    if (fread(&header, sizeof(header), 1, file) == 1 && header.mmapMagic == MMAP_MAGIC)
    {
        auto* tile = static_cast<unsigned char*>(dtAlloc(header.size, DT_ALLOC_PERM));
        dtTileRef ref = 0;
        if (fread(tile, header.size, 1, file) != 1 || dtStatusFailed(mesh->addTile(tile, header.size, DT_TILE_FREE_DATA, 0, &ref)))
            dtFree(tile);
    }
    fclose(file);
}

int main(int, char** argv)
{
    std::string data = argv[1];
    VMAP::VMapMgr2 manager; // sets up the liquid and disable callbacks the tree expects
    std::unique_ptr<VMAP::StaticMapTree> tree;
    dtNavMesh* mesh = nullptr;
    std::unique_ptr<dtNavMeshQuery> query;
    dtQueryFilter filter;
    filter.setIncludeFlags(NAV_GROUND | NAV_GROUND_STEEP);
    unsigned map, open = 0;
    int row = -1, column = -1;
    float x, y, z;
    float const half = 32 * 1600.f / 3.f;
    while (scanf("%u %f %f %f", &map, &x, &y, &z) == 4)
    {
        int r = int(floorf(32 - x * 3.f / 1600.f)), c = int(floorf(32 - y * 3.f / 1600.f));
        if (map != open)
        {
            tree = std::make_unique<VMAP::StaticMapTree>(map, data + "/vmaps/");
            if (!tree->InitMap(VMAP::VMapMgr2::getMapFileName(map)))
                tree.reset();
            query.reset();
            dtFreeNavMesh(mesh);
            mesh = OpenMesh(data, map);
            if (mesh)
            {
                query = std::make_unique<dtNavMeshQuery>();
                query->init(mesh, 1024);
            }
            open = map;
            row = -1;
        }
        if (r != row || c != column)
        {
            if (tree)
            {
                if (row >= 0)
                    tree->UnloadMapTile(row, column);
                tree->LoadMapTile(r, c);
            }
            if (mesh)
                AddTile(mesh, data, map, r, c); // a tile already loaded is refused
            row = r;
            column = c;
        }
        float floor = tree ? tree->getHeight(G3D::Vector3(half - x, half - y, z + 2.f), 200.f) : INFINITY;
        if (std::isfinite(floor) && floor > -50000.f)
            printf("%.2f ", floor);
        else
            printf("- ");
        float const point[3] = {y, z, x}, extents[3] = {5.f, 12.f, 5.f};
        float nearest[3];
        dtPolyRef poly = 0;
        if (query && dtStatusSucceed(query->findNearestPoly(point, extents, &filter, &poly, nearest)) && poly)
            printf("%.2f\n", dtVdist(point, nearest));
        else
            printf("-\n");
    }
}
