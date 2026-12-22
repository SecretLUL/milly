#include "client/weapons_checker.h"

#include "core/build.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <numeric>
#include <sstream>

namespace milly {

namespace {

struct Obb {
    Vec3 center{};
    Vec3 axis[3]{};
    float half[3]{0.0f, 0.0f, 0.0f};
    Vec3 aabbMin{};
    Vec3 aabbMax{};
    float volume = 0.0f;
    float area = 0.0f;
    bool valid = false;
};

bool isFiniteMat(const Mat4& m) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m.m[i])) return false;
    }
    return true;
}

Obb extractObb(const WeaponPart& q) {
    Obb o;
    if (!isFiniteMat(q.transform)) return o;
    o.center = positionOf(q.transform);
    const Vec3 col[3] = {
        {q.transform.m[0], q.transform.m[1], q.transform.m[2]},
        {q.transform.m[4], q.transform.m[5], q.transform.m[6]},
        {q.transform.m[8], q.transform.m[9], q.transform.m[10]},
    };
    for (int i = 0; i < 3; ++i) {
        const float l = length(col[i]);
        if (!std::isfinite(l) || l < 1e-6f) return o;
        o.half[i] = 0.5f * l;
        o.axis[i] = col[i] * (1.0f / l);
    }
    const Vec3 aabbHalf{
        std::fabs(o.axis[0].x) * o.half[0] + std::fabs(o.axis[1].x) * o.half[1] + std::fabs(o.axis[2].x) * o.half[2],
        std::fabs(o.axis[0].y) * o.half[0] + std::fabs(o.axis[1].y) * o.half[1] + std::fabs(o.axis[2].y) * o.half[2],
        std::fabs(o.axis[0].z) * o.half[0] + std::fabs(o.axis[1].z) * o.half[1] + std::fabs(o.axis[2].z) * o.half[2],
    };
    o.aabbMin = o.center - aabbHalf;
    o.aabbMax = o.center + aabbHalf;
    o.volume = 8.0f * o.half[0] * o.half[1] * o.half[2];
    o.area = 8.0f * (o.half[0] * o.half[1] + o.half[1] * o.half[2] + o.half[2] * o.half[0]);
    o.valid = true;
    return o;
}

float aabbDistance(const Obb& a, const Obb& b) {
    const float dx = std::max({0.0f, a.aabbMin.x - b.aabbMax.x, b.aabbMin.x - a.aabbMax.x});
    const float dy = std::max({0.0f, a.aabbMin.y - b.aabbMax.y, b.aabbMin.y - a.aabbMax.y});
    const float dz = std::max({0.0f, a.aabbMin.z - b.aabbMax.z, b.aabbMin.z - a.aabbMax.z});
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// 15-axis SAT between two OBBs. Returns <= 0 on overlap/contact, otherwise separation distance in meters.
float obbSatDistance(const Obb& a, const Obb& b) {
    const Vec3 diff = b.center - a.center;
    float maxSep = -std::numeric_limits<float>::max();

    auto checkAxis = [&](Vec3 axis) {
        const float l2 = dot(axis, axis);
        if (l2 < 1e-10f) return;
        const Vec3 n = axis * (1.0f / std::sqrt(l2));
        const float rA = std::fabs(dot(n, a.axis[0])) * a.half[0] +
                         std::fabs(dot(n, a.axis[1])) * a.half[1] +
                         std::fabs(dot(n, a.axis[2])) * a.half[2];
        const float rB = std::fabs(dot(n, b.axis[0])) * b.half[0] +
                         std::fabs(dot(n, b.axis[1])) * b.half[1] +
                         std::fabs(dot(n, b.axis[2])) * b.half[2];
        const float sep = std::fabs(dot(diff, n)) - (rA + rB);
        if (sep > maxSep) maxSep = sep;
    };

    for (int i = 0; i < 3; ++i) checkAxis(a.axis[i]);
    for (int j = 0; j < 3; ++j) checkAxis(b.axis[j]);
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            checkAxis(cross(a.axis[i], b.axis[j]));
        }
    }
    return maxSep;
}

bool pointInObb(const Obb& o, Vec3 p, float innerMargin) {
    const Vec3 d = p - o.center;
    for (int i = 0; i < 3; ++i) {
        const float proj = std::fabs(dot(d, o.axis[i]));
        if (proj > o.half[i] - innerMargin) return false;
    }
    return true;
}

struct UnionFind {
    std::vector<int> parent;
    explicit UnionFind(int n) : parent(static_cast<std::size_t>(n)) {
        std::iota(parent.begin(), parent.end(), 0);
    }
    int find(int x) {
        while (parent[static_cast<std::size_t>(x)] != x) {
            parent[static_cast<std::size_t>(x)] = parent[static_cast<std::size_t>(parent[static_cast<std::size_t>(x)])];
            x = parent[static_cast<std::size_t>(x)];
        }
        return x;
    }
    void unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[static_cast<std::size_t>(b)] = a;
    }
};

struct OuterFace {
    int partIndex = -1;
    Vec3 center{};
    Vec3 normal{};
    Vec3 u{};
    Vec3 v{};
    float halfU = 0.0f;
    float halfV = 0.0f;
    unsigned int color = 0;
    InstanceKind kind = InstanceKind::Normal;
};

struct Vec2D {
    float x = 0.0f;
    float y = 0.0f;
};

// Clips a 2D polygon against an axis-aligned half-plane (Sutherland-Hodgman).
std::vector<Vec2D> clipHalfPlane(const std::vector<Vec2D>& poly, int coord, bool greaterEqual, float bound) {
    if (poly.empty()) return {};
    auto inside = [&](Vec2D p) {
        const float val = (coord == 0) ? p.x : p.y;
        return greaterEqual ? (val >= bound) : (val <= bound);
    };
    auto intersect = [&](Vec2D a, Vec2D b) -> Vec2D {
        const float va = (coord == 0) ? a.x : a.y;
        const float vb = (coord == 0) ? b.x : b.y;
        const float denom = vb - va;
        const float t = (std::fabs(denom) < 1e-12f) ? 0.0f : std::clamp((bound - va) / denom, 0.0f, 1.0f);
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    };
    std::vector<Vec2D> out;
    out.reserve(poly.size() + 2);
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Vec2D a = poly[i];
        const Vec2D b = poly[(i + 1) % poly.size()];
        const bool inA = inside(a);
        const bool inB = inside(b);
        if (inA && inB) {
            out.push_back(b);
        } else if (inA && !inB) {
            out.push_back(intersect(a, b));
        } else if (!inA && inB) {
            out.push_back(intersect(a, b));
            out.push_back(b);
        }
    }
    return out;
}

bool faceOverlap(const OuterFace& a, const OuterFace& b, float* areaOut, float* minEdgeOut,
                 Vec3* centroidWorldOut) {
    // Project 4 corners of b into 2D plane (a.u, a.v) of a.
    std::vector<Vec2D> poly;
    poly.reserve(4);
    const float sx[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
    const float sy[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
    for (int k = 0; k < 4; ++k) {
        const Vec3 corner = b.center + b.u * (sx[k] * b.halfU) + b.v * (sy[k] * b.halfV);
        const Vec3 rel = corner - a.center;
        poly.push_back({dot(rel, a.u), dot(rel, a.v)});
    }
    poly = clipHalfPlane(poly, 0, true, -a.halfU);
    poly = clipHalfPlane(poly, 0, false, a.halfU);
    poly = clipHalfPlane(poly, 1, true, -a.halfV);
    poly = clipHalfPlane(poly, 1, false, a.halfV);
    if (poly.size() < 3) return false;

    float area = 0.0f;
    float minX = poly[0].x, maxX = poly[0].x, minY = poly[0].y, maxY = poly[0].y;
    float sumX = 0.0f, sumY = 0.0f;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Vec2D p = poly[i];
        const Vec2D q = poly[(i + 1) % poly.size()];
        area += p.x * q.y - q.x * p.y;
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
        sumX += p.x;
        sumY += p.y;
    }
    area = 0.5f * std::fabs(area);
    const float minEdge = std::min(maxX - minX, maxY - minY);
    *areaOut = area;
    *minEdgeOut = minEdge;
    const float invN = 1.0f / static_cast<float>(poly.size());
    *centroidWorldOut = a.center + a.u * (sumX * invN) + a.v * (sumY * invN);
    return true;
}

void collectOuterFaces(int partIndex, const WeaponPart& q, const Obb& o, std::vector<OuterFace>& out) {
    if ((q.flags & (PART_ALLOW_FLOAT | PART_SKIP_ZFIGHT_CHECK)) != 0) return;
    if (q.shape == Shape::Box || q.shape == Shape::Bevel) {
        // For Shape::Bevel (bevel = 0.08), the flat inner face is 0.84x as large as a Box.
        const float k = (q.shape == Shape::Bevel) ? 0.84f : 1.0f;
        constexpr int axisPairs[3][2] = {{1, 2}, {0, 2}, {0, 1}};
        for (int ax = 0; ax < 3; ++ax) {
            const int uAx = axisPairs[ax][0];
            const int vAx = axisPairs[ax][1];
            for (float s : {-1.0f, 1.0f}) {
                OuterFace f;
                f.partIndex = partIndex;
                f.normal = o.axis[ax] * s;
                f.center = o.center + f.normal * o.half[ax];
                f.u = o.axis[uAx];
                f.v = o.axis[vAx];
                f.halfU = o.half[uAx] * k;
                f.halfV = o.half[vAx] * k;
                f.color = q.color;
                f.kind = q.kind;
                out.push_back(f);
            }
        }
    } else if (q.shape == Shape::Cylinder || q.shape == Shape::Cone || q.shape == Shape::Frustum) {
        // Flat caps along local Y axis (inscribed square with 0.78*r as conservative cap face).
        auto addCap = [&](float s, float radiusFactor) {
            OuterFace f;
            f.partIndex = partIndex;
            f.normal = o.axis[1] * s;
            f.center = o.center + f.normal * o.half[1];
            f.u = o.axis[0];
            f.v = o.axis[2];
            f.halfU = o.half[0] * radiusFactor * 0.78f;
            f.halfV = o.half[2] * radiusFactor * 0.78f;
            f.color = q.color;
            f.kind = q.kind;
            out.push_back(f);
        };
        addCap(-1.0f, 1.0f);
        if (q.shape == Shape::Cylinder) addCap(1.0f, 1.0f);
        else if (q.shape == Shape::Frustum) addCap(1.0f, 0.5f);
    } else if (q.shape == Shape::Wedge) {
        // Wedge (triangular prism): flat rectangular faces are bottom (-Y) and back (+Z).
        auto addRect = [&](int ax, float s, int uAx, int vAx) {
            OuterFace f;
            f.partIndex = partIndex;
            f.normal = o.axis[ax] * s;
            f.center = o.center + f.normal * o.half[ax];
            f.u = o.axis[uAx];
            f.v = o.axis[vAx];
            f.halfU = o.half[uAx];
            f.halfV = o.half[vAx];
            f.color = q.color;
            f.kind = q.kind;
            out.push_back(f);
        };
        addRect(1, -1.0f, 0, 2); // bottom (-Y)
        addRect(2, 1.0f, 0, 1);  // back (+Z)
    }
}

bool isFacePointOccluded(Vec3 point, int partA, int partB, const std::vector<Obb>& obbs,
                         const std::vector<WeaponPart>& parts) {
    for (std::size_t i = 0; i < obbs.size(); ++i) {
        const int idx = static_cast<int>(i);
        if (idx == partA || idx == partB || !obbs[i].valid) continue;
        if ((parts[i].flags & PART_ALLOW_FLOAT) != 0) continue;
        if (point.x < obbs[i].aabbMin.x || point.x > obbs[i].aabbMax.x ||
            point.y < obbs[i].aabbMin.y || point.y > obbs[i].aabbMax.y ||
            point.z < obbs[i].aabbMin.z || point.z > obbs[i].aabbMax.z) {
            continue;
        }
        if (pointInObb(obbs[i], point, 0.0003f)) return true;
    }
    return false;
}

} // namespace

bool WeaponFullReport::isClean() const {
    if (!base.isClean()) return false;
    if (!attachmentErrors.empty() || !poseErrors.empty()) return false;
    for (const SkinCheckReport& s : skins) {
        if (!s.missedAccentParts.empty()) return false;
        if (s.coveragePercent < 15.0f) return false;
    }
    return true;
}

GeometryReport checkWeaponModel(const WeaponModel& model, const GeometryCheckOptions& opt) {
    GeometryReport report;
    const int n = static_cast<int>(model.parts.size());
    report.totalParts = n;
    if (n == 0) return report;

    std::vector<Obb> obbs(static_cast<std::size_t>(n));
    std::vector<int> activeIndices;
    activeIndices.reserve(static_cast<std::size_t>(n));

    bool hasAabb = false;
    for (int i = 0; i < n; ++i) {
        const WeaponPart& q = model.parts[static_cast<std::size_t>(i)];
        obbs[static_cast<std::size_t>(i)] = extractObb(q);
        const Obb& o = obbs[static_cast<std::size_t>(i)];
        if (!o.valid) {
            ++report.invalidMatrices;
            continue;
        }
        if ((q.flags & PART_ALLOW_FLOAT) != 0) {
            ++report.markedFloatingParts;
            continue;
        }
        activeIndices.push_back(i);
        if (!hasAabb) {
            report.aabbMin = o.aabbMin;
            report.aabbMax = o.aabbMax;
            hasAabb = true;
        } else {
            report.aabbMin.x = std::min(report.aabbMin.x, o.aabbMin.x);
            report.aabbMin.y = std::min(report.aabbMin.y, o.aabbMin.y);
            report.aabbMin.z = std::min(report.aabbMin.z, o.aabbMin.z);
            report.aabbMax.x = std::max(report.aabbMax.x, o.aabbMax.x);
            report.aabbMax.y = std::max(report.aabbMax.y, o.aabbMax.y);
            report.aabbMax.z = std::max(report.aabbMax.z, o.aabbMax.z);
        }
    }

    const int m = static_cast<int>(activeIndices.size());
    report.checkedParts = m;
    if (m > 1) {
        // 1. Connectivity check (Connected Components via 15-axis OBB-SAT).
        UnionFind uf(m);
        for (int a = 0; a < m; ++a) {
            const Obb& oa = obbs[static_cast<std::size_t>(activeIndices[static_cast<std::size_t>(a)])];
            for (int b = a + 1; b < m; ++b) {
                const Obb& ob = obbs[static_cast<std::size_t>(activeIndices[static_cast<std::size_t>(b)])];
                if (aabbDistance(oa, ob) > opt.contactTolerance + 1e-5f) continue;
                if (obbSatDistance(oa, ob) <= opt.contactTolerance) {
                    uf.unite(a, b);
                }
            }
        }

        // Group components by total volume (main body = largest volume).
        struct Component {
            int root = -1;
            float volume = 0.0f;
            std::vector<int> localIndices;
        };
        std::vector<Component> comps;
        for (int a = 0; a < m; ++a) {
            const int w = uf.find(a);
            auto it = std::find_if(comps.begin(), comps.end(), [&](const Component& k) { return k.root == w; });
            if (it == comps.end()) {
                comps.push_back({w, 0.0f, {}});
                it = comps.end() - 1;
            }
            it->localIndices.push_back(a);
            it->volume += obbs[static_cast<std::size_t>(activeIndices[static_cast<std::size_t>(a)])].volume;
        }
        if (comps.size() > 1) {
            auto mainIt = std::max_element(comps.begin(), comps.end(),
                                           [](const Component& x, const Component& y) { return x.volume < y.volume; });
            const Component& mainComp = *mainIt;
            for (auto it = comps.begin(); it != comps.end(); ++it) {
                if (it == mainIt) continue;
                FloatingIsland island;
                island.partCount = static_cast<int>(it->localIndices.size());
                island.firstPart = activeIndices[static_cast<std::size_t>(it->localIndices[0])];
                const WeaponPart& firstQ = model.parts[static_cast<std::size_t>(island.firstPart)];
                island.color = firstQ.color;
                island.kind = firstQ.kind;

                Vec3 bMin = obbs[static_cast<std::size_t>(island.firstPart)].aabbMin;
                Vec3 bMax = obbs[static_cast<std::size_t>(island.firstPart)].aabbMax;
                float minDist = std::numeric_limits<float>::max();
                for (int li : it->localIndices) {
                    const int gi = activeIndices[static_cast<std::size_t>(li)];
                    const Obb& oi = obbs[static_cast<std::size_t>(gi)];
                    bMin.x = std::min(bMin.x, oi.aabbMin.x);
                    bMin.y = std::min(bMin.y, oi.aabbMin.y);
                    bMin.z = std::min(bMin.z, oi.aabbMin.z);
                    bMax.x = std::max(bMax.x, oi.aabbMax.x);
                    bMax.y = std::max(bMax.y, oi.aabbMax.y);
                    bMax.z = std::max(bMax.z, oi.aabbMax.z);
                    for (int lj : mainComp.localIndices) {
                        const int gj = activeIndices[static_cast<std::size_t>(lj)];
                        const float d = obbSatDistance(oi, obbs[static_cast<std::size_t>(gj)]);
                        if (d < minDist) minDist = d;
                    }
                }
                island.center = (bMin + bMax) * 0.5f;
                island.size = bMax - bMin;
                island.minGapMm = std::max(0.0f, minDist * 1000.0f);
                report.islands.push_back(island);
            }
        }
    }

    // 2. Z-fighting detection (coplanar overlapping outer faces).
    std::vector<OuterFace> faces;
    faces.reserve(static_cast<std::size_t>(m * 6));
    for (int i = 0; i < n; ++i) {
        if (!obbs[static_cast<std::size_t>(i)].valid) continue;
        collectOuterFaces(i, model.parts[static_cast<std::size_t>(i)], obbs[static_cast<std::size_t>(i)], faces);
    }

    for (std::size_t i = 0; i < faces.size(); ++i) {
        const OuterFace& fa = faces[i];
        const Obb& oa = obbs[static_cast<std::size_t>(fa.partIndex)];
        for (std::size_t j = i + 1; j < faces.size(); ++j) {
            const OuterFace& fb = faces[j];
            if (fa.partIndex == fb.partIndex) continue;
            if (dot(fa.normal, fb.normal) < 0.9985f) continue; // same orientation (< ~3 deg)
            const Obb& ob = obbs[static_cast<std::size_t>(fb.partIndex)];
            if (aabbDistance(oa, ob) > opt.zFightPlaneDist + 0.001f) continue;

            const float planeDist = std::fabs(dot(fb.center - fa.center, fa.normal));
            if (planeDist > opt.zFightPlaneDist) continue;

            float ovArea = 0.0f;
            float ovMinEdge = 0.0f;
            Vec3 centroid{};
            if (!faceOverlap(fa, fb, &ovArea, &ovMinEdge, &centroid)) continue;
            if (ovArea < opt.zFightMinArea || ovMinEdge < opt.zFightMinEdge) continue;

            // Is the overlapping region completely occluded inside a 3rd part?
            const Vec3 probe = centroid + fa.normal * 0.0008f;
            if (isFacePointOccluded(probe, fa.partIndex, fb.partIndex, obbs, model.parts)) continue;

            ZFightIssue issue;
            issue.partA = fa.partIndex;
            issue.partB = fb.partIndex;
            issue.pos = centroid;
            issue.normal = fa.normal;
            issue.planeDistMm = planeDist * 1000.0f;
            issue.areaMm2 = ovArea * 1.0e6f;
            issue.colorA = fa.color;
            issue.colorB = fb.color;
            issue.kindA = fa.kind;
            issue.kindB = fb.kind;
            const bool shaderIgnoresColor = (fa.kind == fb.kind) && (static_cast<int>(fa.kind) >= 21);
            issue.critical = (fa.kind != fb.kind) || (!shaderIgnoresColor && fa.color != fb.color);
            if (issue.critical) report.criticalZFights.push_back(issue);
            else report.sameMaterialZFights.push_back(issue);
        }
    }

    // 3. Charm hull-clearance check: swinging charm parts (jump ring, chain, pendant) must never
    //    penetrate any non-charm weapon hull or attachment part.
    if (model.hasCharm && model.charmPartBegin < model.charmPartEnd && model.charmMountBegin <= model.charmPartBegin) {
        const std::size_t hullEnd = std::min(model.charmMountBegin, model.parts.size());
        const std::size_t charmEnd = std::min(model.charmPartEnd, model.parts.size());
        for (std::size_t ci = model.charmPartBegin; ci < charmEnd; ++ci) {
            if (!obbs[ci].valid || (model.parts[ci].flags & PART_ALLOW_FLOAT) != 0) continue;
            for (std::size_t hi = 0; hi < hullEnd; ++hi) {
                if (!obbs[hi].valid || (model.parts[hi].flags & PART_ALLOW_FLOAT) != 0) continue;
                if (aabbDistance(obbs[ci], obbs[hi]) > 0.0f) continue;
                const float sat = obbSatDistance(obbs[ci], obbs[hi]);
                if (sat < -0.0002f) {
                    ZFightIssue clip;
                    clip.partA = static_cast<int>(ci);
                    clip.partB = static_cast<int>(hi);
                    clip.pos = obbs[ci].center;
                    clip.planeDistMm = -sat * 1000.0f; // penetration depth in mm
                    clip.areaMm2 = 0.0f;
                    clip.colorA = model.parts[ci].color;
                    clip.colorB = model.parts[hi].color;
                    clip.kindA = model.parts[ci].kind;
                    clip.kindB = model.parts[hi].kind;
                    clip.critical = true;
                    report.criticalZFights.push_back(clip);
                }
            }
        }
    }

    return report;
}

SkinCheckReport checkWeaponSkin(const Values& values, WeaponClass weaponClass, const AttachmentValues& skin) {
    (void)values;
    SkinCheckReport report;
    report.skinId = skin.id;
    WeaponPose pose;
    pose.hands = false;

    WeaponModel base;
    buildWeaponModel({}, pose, base, weaponClass);

    WeaponModel withSkin;
    buildWeaponModel({&skin}, pose, withSkin, weaponClass);

    const InstanceKind targetKind = camoPatternToInstanceKind(skin.pattern);
    float totalArea = 0.0f;
    float camoedArea = 0.0f;
    for (std::size_t i = 0; i < withSkin.parts.size(); ++i) {
        const WeaponPart& q = withSkin.parts[i];
        if ((q.flags & (PART_ALLOW_FLOAT | PART_SKIP_SKIN_CHECK)) != 0) continue;
        const Obb o = extractObb(q);
        if (!o.valid) continue;
        ++report.totalParts;
        totalArea += o.area;
        if (q.kind == targetKind) {
            ++report.camoedParts;
            camoedArea += o.area;
        } else if (base.parts.size() == withSkin.parts.size()) {
            // Did the color change due to the camo pattern without receiving the skin InstanceKind?
            // Intentional dark contrast seams (BLACK / DARK / RUBBER) are allowed; any derived
            // skin color (e.g. darken(skinColor, ...) instead of b.tone(...)) is reported as an error!
            constexpr unsigned int CONTRAST_BLACK = 0x0C0D0F;
            constexpr unsigned int CONTRAST_DARK = 0x1E2024;
            constexpr unsigned int CONTRAST_RUBBER = 0x191B1E;
            const bool intentionalDarkSeam =
                q.color == CONTRAST_BLACK || q.color == CONTRAST_DARK || q.color == CONTRAST_RUBBER;
            if (q.color != base.parts[i].color && !intentionalDarkSeam) {
                report.missedAccentParts.push_back(static_cast<int>(i));
            }
        }
    }
    report.coveragePercent = totalArea > 1e-6f ? (100.0f * camoedArea / totalArea) : 0.0f;
    return report;
}

WeaponFullReport checkWeaponFull(const Values& values, WeaponClass weaponClass, const GeometryCheckOptions& opt) {
    WeaponFullReport result;
    result.weaponClass = weaponClass;
    result.id = weaponId(weaponClass);

    WeaponPose rest;
    rest.hands = false;

    // 1. Check bare base weapon.
    WeaponModel model;
    buildWeaponModel({}, rest, model, weaponClass);
    result.base = checkWeaponModel(model, opt);
    result.totalCriticalZFights += static_cast<int>(result.base.criticalZFights.size());
    result.totalSameMaterialZFights += static_cast<int>(result.base.sameMaterialZFights.size());

    // 2. Check all compatible attachments individually (non-cosmetic + charms + representative skins).
    const AttachmentValues* bipod = nullptr;
    const AttachmentValues* wideCharm = nullptr;
    std::vector<const AttachmentValues*> barrels, muzzles, underbarrels, sides, optics, stocks, grips, kits, ammos;
    Build fullBuild;
    for (const AttachmentValues& a : values.attachments) {
        if (a.weaponClass != weaponClass) continue;
        if (a.slot == Slot::Underbarrel && a.model == "bipod") bipod = &a;
        if (a.slot == Slot::Charm && (!wideCharm || a.model == "trophy_juggernaut_helmet")) wideCharm = &a;
        if (a.slot == Slot::Barrel) barrels.push_back(&a);
        else if (a.slot == Slot::Muzzle) muzzles.push_back(&a);
        else if (a.slot == Slot::Underbarrel) underbarrels.push_back(&a);
        else if (a.slot == Slot::SideRail) sides.push_back(&a);
        else if (a.slot == Slot::Optic) optics.push_back(&a);
        else if (a.slot == Slot::Stock) stocks.push_back(&a);
        else if (a.slot == Slot::Grip) grips.push_back(&a);
        else if (a.slot == Slot::ConversionKit) kits.push_back(&a);
        else if (a.slot == Slot::Ammo) ammos.push_back(&a);
        if (fullBuild.in(a.slot).empty() && a.slot != Slot::Cosmetic) {
            fullBuild.in(a.slot) = a.id;
        }
        if (a.slot == Slot::Cosmetic) {
            // Check key skins separately for coverage & missed accent parts.
            if (a.id == "camo_streak_energy" || a.id == "camo_dark_matter" ||
                a.id == "camo_gold" || a.id == "camo_leopard_pink") {
                result.skins.push_back(checkWeaponSkin(values, weaponClass, a));
            }
            continue;
        }
        ++result.checkedAttachments;
        buildWeaponModel({&a}, rest, model, weaponClass);
        const GeometryReport b = checkWeaponModel(model, opt);
        result.totalCriticalZFights += static_cast<int>(b.criticalZFights.size());
        result.totalSameMaterialZFights += static_cast<int>(b.sameMaterialZFights.size());
        if (!b.isClean()) {
            result.attachmentErrors.push_back({std::string(slotId(a.slot)) + "=" + a.id, b});
        }
    }

    // 2b. Check interacting attachment pairs (e.g. short/long barrel + muzzle/underbarrel/side, conversion kit + parts).
    auto checkPair = [&](const AttachmentValues* a, const AttachmentValues* c) {
        ++result.checkedAttachments;
        buildWeaponModel({a, c}, rest, model, weaponClass);
        const GeometryReport b = checkWeaponModel(model, opt);
        result.totalCriticalZFights += static_cast<int>(b.criticalZFights.size());
        result.totalSameMaterialZFights += static_cast<int>(b.sameMaterialZFights.size());
        if (!b.isClean()) {
            result.attachmentErrors.push_back({a->id + "+" + c->id, b});
        }
    };
    for (const AttachmentValues* l : barrels) {
        for (const AttachmentValues* m : muzzles) checkPair(l, m);
        for (const AttachmentValues* s : sides) checkPair(l, s);
        for (const AttachmentValues* u : underbarrels) checkPair(l, u);
    }
    for (const AttachmentValues* kit : kits) {
        for (const AttachmentValues* m : muzzles) checkPair(kit, m);
        for (const AttachmentValues* o : optics) checkPair(kit, o);
        for (const AttachmentValues* s : sides) checkPair(kit, s);
        for (const AttachmentValues* u : underbarrels) checkPair(kit, u);
        for (const AttachmentValues* sc : stocks) checkPair(kit, sc);
        if (wideCharm) checkPair(kit, wideCharm);
    }
    if (wideCharm) {
        for (const AttachmentValues* sc : stocks) checkPair(sc, wideCharm);
        for (const AttachmentValues* g : grips) checkPair(g, wideCharm);
        for (const AttachmentValues* l : barrels) checkPair(l, wideCharm);
    }

    // 3. Check full-build combination.
    {
        sanitize(fullBuild, values, weaponClass);
        const auto fullParts = partsOf(values, fullBuild, weaponClass);
        if (!fullParts.empty()) {
            ++result.checkedAttachments;
            buildWeaponModel(fullParts, rest, model, weaponClass);
            const GeometryReport b = checkWeaponModel(model, opt);
            result.totalCriticalZFights += static_cast<int>(b.criticalZFights.size());
            result.totalSameMaterialZFights += static_cast<int>(b.sameMaterialZFights.size());
            if (!b.isClean()) {
                result.attachmentErrors.push_back({"full_build", b});
            }
        }
    }

    // 4. Check animated poses (bolt back, charging handle, pump, reload, bipod, ADS without stock,
    //    and critical poses with active attachments).
    auto checkPose = [&](const std::string& name, const WeaponPose& h, const std::vector<const AttachmentValues*>& parts) {
        ++result.checkedPoses;
        buildWeaponModel(parts, h, model, weaponClass);
        const GeometryReport b = checkWeaponModel(model, opt);
        result.totalCriticalZFights += static_cast<int>(b.criticalZFights.size());
        result.totalSameMaterialZFights += static_cast<int>(b.sameMaterialZFights.size());
        if (!b.isClean()) {
            result.poseErrors.push_back({name, b});
        }
    };

    {
        WeaponPose h = rest;
        h.bolt = 1.0f;
        checkPose("bolt=1", h, {});
        if (!optics.empty()) checkPose("bolt=1+" + optics[0]->id, h, {optics[0]});
    }
    {
        WeaponPose h = rest;
        h.chargingHandle = 1.0f;
        checkPose("chargingHandle=1", h, {});
    }
    {
        WeaponPose h = rest;
        h.pumpRatio = 1.0f;
        checkPose("pumpRatio=1", h, {});
        if (!underbarrels.empty()) checkPose("pumpRatio=1+" + underbarrels[0]->id, h, {underbarrels[0]});
    }
    {
        WeaponPose h = rest;
        h.magRemoved = true;
        checkPose("magRemoved=true", h, {});
        if (!ammos.empty()) checkPose("magRemoved=true+" + ammos[0]->id, h, {ammos[0]});
    }
    {
        WeaponPose h = rest;
        h.stockVisible = false;
        checkPose("stockVisible=false", h, {});
        for (const AttachmentValues* sc : stocks) {
            checkPose("stockVisible=false+" + sc->id, h, {sc});
        }
    }
    if (bipod) {
        WeaponPose h = rest;
        h.bipodRatio = 1.0f;
        checkPose("bipod=1", h, {bipod});
    }
    if (actsLike(weaponClass, WeaponClass::Browning725)) {
        WeaponPose h = rest;
        h.breakOpen = 1.0f;
        checkPose("breakOpen=1", h, {});
        if (!optics.empty()) checkPose("breakOpen=1+" + optics[0]->id, h, {optics[0]});
        if (!underbarrels.empty()) checkPose("breakOpen=1+" + underbarrels[0]->id, h, {underbarrels[0]});
        if (!muzzles.empty()) checkPose("breakOpen=1+" + muzzles[0]->id, h, {muzzles[0]});
    }
    if (actsLike(weaponClass, WeaponClass::Rpg)) {
        WeaponPose h = rest;
        h.rocketBag = 1.0f;
        h.bagRockets = 2;
        h.handAux = RPG_HAND_GRAB;
        checkPose("rocketBag=1", h, {});
        for (const AttachmentValues* a : ammos) checkPose("rocketBag=1+" + a->id, h, {a});
        h.rocketBag = 0.0f;
        h.handAux = RPG_HAND_ALIGN;
        checkPose("rocketAligned", h, {});
    }
    if (actsLike(weaponClass, WeaponClass::Revolver)) {
        WeaponPose h = rest;
        h.breakOpen = 1.0f;
        checkPose("cylinderOpen=1", h, {});
        if (!optics.empty()) checkPose("cylinderOpen=1+" + optics[0]->id, h, {optics[0]});
        h.ejector = 1.0f;
        checkPose("cylinderOpen=1,ejector=1", h, {});
        h.ejector = 0.0f;
        h.drumRounds = 3;
        h.drumTurn = 0.5f;
        checkPose("cylinderOpen=1,rounds=3", h, {});
    }
    if (actsLike(weaponClass, WeaponClass::Kar98k)) {
        WeaponPose h = rest;
        h.boltLift = 1.0f;
        h.chargingHandle = 1.0f;
        checkPose("boltOpen=1", h, {});
        if (!optics.empty()) checkPose("boltOpen=1+" + optics[0]->id, h, {optics[0]});
        h.shell = 0.5f;
        checkPose("stripperClip=0.5", h, {});
    }
    if (actsLike(weaponClass, WeaponClass::PkpPecheneg) || actsLike(weaponClass, WeaponClass::Mg4)) {
        WeaponPose h = rest;
        h.topCover = 1.0f;
        checkPose("topCover=1", h, {});
        if (!optics.empty()) checkPose("topCover=1+" + optics[0]->id, h, {optics[0]});
    }
    if (wideCharm) {
        WeaponPose hOut = rest;
        hOut.charmSwing = -0.55f; // outward swing away from receiver
        checkPose("charm_swing_out", hOut, {wideCharm});
        WeaponPose hFwd = rest;
        hFwd.charmTilt = 0.55f; // forward tilt
        checkPose("charm_tilt_fwd", hFwd, {wideCharm});
        WeaponPose hBack = rest;
        hBack.charmTilt = -0.55f; // backward tilt
        checkPose("charm_tilt_back", hBack, {wideCharm});
    }

    return result;
}

WeaponFullReport checkSpecialWeaponFull(SpecialWeaponModel weapon, const GeometryCheckOptions& opt) {
    WeaponFullReport result;
    result.id = specialWeaponModelId(weapon);
    WeaponPose rest;
    rest.hands = false;
    WeaponModel model;
    buildSpecialWeaponModel(weapon, rest, model);
    result.base = checkWeaponModel(model, opt);
    result.totalCriticalZFights += static_cast<int>(result.base.criticalZFights.size());
    result.totalSameMaterialZFights += static_cast<int>(result.base.sameMaterialZFights.size());
    // Minigun: 6-barrel cluster in several rotation angles (animated pose).
    if (weapon == SpecialWeaponModel::Minigun) {
        for (float spin : {0.35f, 0.7f, 1.05f}) {
            WeaponModel spun;
            buildMinigun(rest, spun, spin);
            const GeometryReport g = checkWeaponModel(spun, opt);
            ++result.checkedPoses;
            result.totalCriticalZFights += static_cast<int>(g.criticalZFights.size());
            result.totalSameMaterialZFights += static_cast<int>(g.sameMaterialZFights.size());
            if (!g.isClean()) result.poseErrors.push_back({"barrelSpin " + std::to_string(spin), g});
        }
    }
    return result;
}

std::string formatWeaponCheckReport(const WeaponFullReport& b) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(1);
    const Vec3 dim = (b.base.aabbMax - b.base.aabbMin) * 100.0f;
    os << "[" << b.id << "] " << (b.isClean() ? "OK" : "FAIL")
       << " | Parts=" << b.base.totalParts
       << " | Size(cm)=" << dim.z << "x" << dim.y << "x" << dim.x
       << " | BaseIslands=" << b.base.islands.size()
       << " | BaseZFight=" << b.base.criticalZFights.size() << "c/" << b.base.sameMaterialZFights.size() << "s"
       << " | AttErr=" << b.attachmentErrors.size() << "/" << b.checkedAttachments
       << " | PoseErr=" << b.poseErrors.size() << "/" << b.checkedPoses;
    if (!b.skins.empty()) {
        os << " | Skin(" << b.skins[0].skinId << ")=" << b.skins[0].coveragePercent << "%";
        int accentSum = 0;
        for (const auto& s : b.skins) accentSum += static_cast<int>(s.missedAccentParts.size());
        if (accentSum > 0) os << " MISSED_ACCENTS=" << accentSum;
    }
    os << "\n";

    auto listReport = [&](const std::string& context, const GeometryReport& g) {
        for (const FloatingIsland& in : g.islands) {
            os << "  ! FLOATING (" << context << "): " << in.partCount << " part(s) from #" << in.firstPart
               << " at (" << in.center.x * 100.0f << ", " << in.center.y * 100.0f << ", " << in.center.z * 100.0f
               << ") cm, Size=(" << in.size.x * 100.0f << ", " << in.size.y * 100.0f << ", "
               << in.size.z * 100.0f << ") cm, Gap=" << in.minGapMm << " mm\n";
        }
        for (const ZFightIssue& zf : g.criticalZFights) {
            os << "  ! Z-FIGHT (" << context << "): Part #" << zf.partA << " vs #" << zf.partB
               << " at (" << zf.pos.x * 100.0f << ", " << zf.pos.y * 100.0f << ", " << zf.pos.z * 100.0f
               << ") cm, d=" << zf.planeDistMm << " mm, A=" << zf.areaMm2 << " mm^2\n";
        }
    };

    if (!b.base.isClean()) listReport("base", b.base);
    for (const auto& af : b.attachmentErrors) listReport(af.description, af.geometry);
    for (const auto& hf : b.poseErrors) listReport(hf.description, hf.geometry);
    for (const auto& s : b.skins) {
        if (!s.missedAccentParts.empty() || s.coveragePercent < 15.0f) {
            os << "  ! SKIN (" << s.skinId << "): Coverage=" << s.coveragePercent << "%, missed accents="
               << s.missedAccentParts.size() << "\n";
        }
    }
    return os.str();
}

} // namespace milly
