#include <mikktspace.h>
#include <meshoptimizer.h>

#include "tangentGenerator.h"
#include "MeshContainer.h"

namespace {
    std::vector<Vertex>& verts(const SMikkTSpaceContext* ctx) {
        return *static_cast<std::vector<Vertex>*>(ctx->m_pUserData);
    }

    int getNumFaces(const SMikkTSpaceContext* ctx) {
        return static_cast<int>(verts(ctx).size() / 3);
    }

    int getNumVerticesOfFace(const SMikkTSpaceContext*, int) { return 3; }

    void getPosition(const SMikkTSpaceContext* ctx, float out[], int face, int vert) {
        const glm::vec3& p = verts(ctx)[face * 3 + vert].position;
        out[0] = p.x; out[1] = p.y; out[2] = p.z;
    }

    void getNormal(const SMikkTSpaceContext* ctx, float out[], int face, int vert) {
        const glm::vec3& n = verts(ctx)[face * 3 + vert].normal;
        out[0] = n.x; out[1] = n.y; out[2] = n.z;
    }

    void getTexCoord(const SMikkTSpaceContext* ctx, float out[], int face, int vert) {
        const glm::vec2& uv = verts(ctx)[face * 3 + vert].uv;
        out[0] = uv.x; out[1] = uv.y;
    }

    void setTSpaceBasic(const SMikkTSpaceContext* ctx, const float t[], float sign, int face, int vert) {
        verts(ctx)[face * 3 + vert].tangent = glm::vec4(t[0], t[1], t[2], sign);
    }

    bool runMikk(std::vector<Vertex>& flat) {
        SMikkTSpaceInterface iface{};
        iface.m_getNumFaces          = getNumFaces;
        iface.m_getNumVerticesOfFace = getNumVerticesOfFace;
        iface.m_getPosition          = getPosition;
        iface.m_getNormal            = getNormal;
        iface.m_getTexCoord          = getTexCoord;
        iface.m_setTSpaceBasic       = setTSpaceBasic;

        SMikkTSpaceContext ctx{};
        ctx.m_pInterface = &iface;
        ctx.m_pUserData  = &flat;

        return genTangSpaceDefault(&ctx) != 0;
    }
}

bool generateTangents(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
    // ---- Non-indexed: work in place ----
    if (indices.empty()) {
        if (vertices.empty() || vertices.size() % 3 != 0) return false;
        return runMikk(vertices);
    }

    // ---- Indexed: unweld -> generate -> reweld ----
    if (indices.size() % 3 != 0) return false;

    std::vector<Vertex> flat;
    flat.reserve(indices.size());
    for (uint32_t i : indices) {
        if (i >= vertices.size()) return false;
        flat.push_back(vertices[i]);
    }

    if (!runMikk(flat)) return false;

    // Weld vertices that are byte-identical (position, color, normal, uv, tangent).
    std::vector<uint32_t> remap(flat.size());
    const size_t uniqueCount = meshopt_generateVertexRemap(
        remap.data(), nullptr, flat.size(),
        flat.data(), flat.size(), sizeof(Vertex));

    std::vector<uint32_t> newIndices(flat.size());
    std::vector<Vertex>   newVertices(uniqueCount);
    meshopt_remapIndexBuffer(newIndices.data(), nullptr, flat.size(), remap.data());
    meshopt_remapVertexBuffer(newVertices.data(), flat.data(), flat.size(),
                            sizeof(Vertex), remap.data());

    vertices = std::move(newVertices);
    indices  = std::move(newIndices);
    return true;
}
