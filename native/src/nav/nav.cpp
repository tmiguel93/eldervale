#include "nav/nav.h"

#include <cmath>
#include <cstring>

#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
#include <Recast.h>

namespace en {

struct NavMesh::Impl {
    dtNavMesh* nav = nullptr;
    dtNavMeshQuery* query = nullptr;
    int polys = 0;
    ~Impl() {
        dtFreeNavMeshQuery(query);
        dtFreeNavMesh(nav);
    }
};

NavMesh::NavMesh() : impl_(new Impl) {}
NavMesh::~NavMesh() = default;
int NavMesh::polyCount() const { return impl_->polys; }

bool NavMesh::build(const std::vector<float>& verts, const std::vector<int>& tris, const NavParams& p, std::string* err) {
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    rcContext ctx;
    const int nv = int(verts.size() / 3), nt = int(tris.size() / 3);
    float bmin[3], bmax[3];
    rcCalcBounds(verts.data(), nv, bmin, bmax);

    rcConfig cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.cs = p.cellSize;
    cfg.ch = p.cellHeight;
    cfg.walkableSlopeAngle = p.agentMaxSlopeDeg;
    cfg.walkableHeight = int(std::ceil(p.agentHeight / cfg.ch));
    cfg.walkableClimb = int(std::floor(p.agentMaxClimb / cfg.ch));
    cfg.walkableRadius = int(std::ceil(p.agentRadius / cfg.cs));
    cfg.maxEdgeLen = int(12.0f / cfg.cs);
    cfg.maxSimplificationError = 1.3f;
    cfg.minRegionArea = 8 * 8;
    cfg.mergeRegionArea = 20 * 20;
    cfg.maxVertsPerPoly = 6;
    cfg.detailSampleDist = cfg.cs * 6.0f;
    cfg.detailSampleMaxError = cfg.ch * 1.0f;
    rcVcopy(cfg.bmin, bmin);
    rcVcopy(cfg.bmax, bmax);
    rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);

    rcHeightfield* hf = rcAllocHeightfield();
    if (!rcCreateHeightfield(&ctx, *hf, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch)) { rcFreeHeightField(hf); return fail("heightfield"); }
    std::vector<unsigned char> areas(nt, 0);
    rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, verts.data(), nv, tris.data(), nt, areas.data());
    if (!rcRasterizeTriangles(&ctx, verts.data(), nv, tris.data(), areas.data(), nt, *hf, cfg.walkableClimb)) { rcFreeHeightField(hf); return fail("rasterize"); }
    rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *hf);
    rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf);
    rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *hf);

    rcCompactHeightfield* chf = rcAllocCompactHeightfield();
    bool ok = rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf, *chf);
    rcFreeHeightField(hf);
    if (!ok) { rcFreeCompactHeightfield(chf); return fail("compact"); }
    if (!rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf) || !rcBuildDistanceField(&ctx, *chf) ||
        !rcBuildRegions(&ctx, *chf, 0, cfg.minRegionArea, cfg.mergeRegionArea)) { rcFreeCompactHeightfield(chf); return fail("regions"); }

    rcContourSet* cset = rcAllocContourSet();
    if (!rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset)) { rcFreeCompactHeightfield(chf); rcFreeContourSet(cset); return fail("contours"); }
    rcPolyMesh* pmesh = rcAllocPolyMesh();
    if (!rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh)) { rcFreeCompactHeightfield(chf); rcFreeContourSet(cset); rcFreePolyMesh(pmesh); return fail("polymesh"); }
    rcPolyMeshDetail* dmesh = rcAllocPolyMeshDetail();
    if (!rcBuildPolyMeshDetail(&ctx, *pmesh, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError, *dmesh)) {
        rcFreeCompactHeightfield(chf); rcFreeContourSet(cset); rcFreePolyMesh(pmesh); rcFreePolyMeshDetail(dmesh); return fail("detail");
    }
    rcFreeCompactHeightfield(chf);
    rcFreeContourSet(cset);

    for (int i = 0; i < pmesh->npolys; ++i) {
        pmesh->areas[i] = 1;   // RC_WALKABLE_AREA remapeado
        pmesh->flags[i] = 1;
    }
    impl_->polys = pmesh->npolys;

    dtNavMeshCreateParams ncp;
    std::memset(&ncp, 0, sizeof(ncp));
    ncp.verts = pmesh->verts; ncp.vertCount = pmesh->nverts;
    ncp.polys = pmesh->polys; ncp.polyAreas = pmesh->areas; ncp.polyFlags = pmesh->flags;
    ncp.polyCount = pmesh->npolys; ncp.nvp = pmesh->nvp;
    ncp.detailMeshes = dmesh->meshes; ncp.detailVerts = dmesh->verts; ncp.detailVertsCount = dmesh->nverts;
    ncp.detailTris = dmesh->tris; ncp.detailTriCount = dmesh->ntris;
    ncp.walkableHeight = p.agentHeight; ncp.walkableRadius = p.agentRadius; ncp.walkableClimb = p.agentMaxClimb;
    rcVcopy(ncp.bmin, pmesh->bmin); rcVcopy(ncp.bmax, pmesh->bmax);
    ncp.cs = cfg.cs; ncp.ch = cfg.ch; ncp.buildBvTree = true;

    unsigned char* data = nullptr;
    int dataSize = 0;
    bool built = dtCreateNavMeshData(&ncp, &data, &dataSize);
    rcFreePolyMesh(pmesh);
    rcFreePolyMeshDetail(dmesh);
    if (!built) return fail("dtCreateNavMeshData");

    impl_->nav = dtAllocNavMesh();
    if (dtStatusFailed(impl_->nav->init(data, dataSize, DT_TILE_FREE_DATA))) { dtFree(data); return fail("navmesh init"); }
    impl_->query = dtAllocNavMeshQuery();
    if (dtStatusFailed(impl_->query->init(impl_->nav, 2048))) return fail("query init");
    return true;
}

bool NavMesh::findPath(Vec3 s, Vec3 e, std::vector<Vec3>& out) const {
    out.clear();
    if (!impl_->query) return false;
    dtQueryFilter filter;
    filter.setIncludeFlags(1);
    const float ext[3] = {2.0f, 4.0f, 2.0f};
    float sp[3] = {s.x, s.y, s.z}, ep[3] = {e.x, e.y, e.z}, nsp[3], nep[3];
    dtPolyRef sr = 0, er = 0;
    impl_->query->findNearestPoly(sp, ext, &filter, &sr, nsp);
    impl_->query->findNearestPoly(ep, ext, &filter, &er, nep);
    if (!sr || !er) return false;
    dtPolyRef path[512];
    int pc = 0;
    impl_->query->findPath(sr, er, nsp, nep, &filter, path, &pc, 512);
    if (pc == 0) return false;
    float fe[3] = {nep[0], nep[1], nep[2]};
    if (path[pc - 1] != er) impl_->query->closestPointOnPoly(path[pc - 1], nep, fe, nullptr);
    float sPath[256 * 3];
    unsigned char flags[256];
    dtPolyRef refs[256];
    int sc = 0;
    impl_->query->findStraightPath(nsp, fe, path, pc, sPath, flags, refs, &sc, 256);
    for (int i = 0; i < sc; ++i) out.push_back({sPath[i * 3], sPath[i * 3 + 1], sPath[i * 3 + 2]});
    return path[pc - 1] == er && sc > 0;
}

}  // namespace en
