#include "Mesh.h"
#include <cstring>
#include <iostream>

// Static member initialization
bgfx::VertexLayout PosNormalColorVertex::ms_layout;

Mesh::~Mesh() {
    if (bgfx::isValid(m_vbh)) {
        bgfx::destroy(m_vbh);
    }
    if (bgfx::isValid(m_ibh)) {
        bgfx::destroy(m_ibh);
    }
}

void Mesh::render(uint64_t state, bgfx::ProgramHandle handle) const {
    if (!isValid()) return;

    bgfx::setVertexBuffer(0, m_vbh);
    bgfx::setIndexBuffer(m_ibh);
    bgfx::setState(state);
    bgfx::submit(0, handle);
}

void ChunkMesh::update(const std::vector<PosNormalColorVertex>& vertices,
                       const std::vector<uint16_t>& indices) {
    // std::cout << "ChunkMesh::update - vertices: " << vertices.size() 
    //           << ", indices: " << indices.size() << std::endl;
    
    // Store the data
    m_vertices = vertices;
    m_indices = indices;
    m_numIndices = static_cast<uint32_t>(indices.size());

    // Destroy old buffers if they exist
    if (bgfx::isValid(m_vbh)) {
        bgfx::destroy(m_vbh);
    }
    if (bgfx::isValid(m_ibh)) {
        bgfx::destroy(m_ibh);
    }

    // Create new buffers if we have data
    if (!vertices.empty() && !indices.empty()) {
        // Create vertex buffer
        const bgfx::Memory* vbMem = bgfx::alloc(static_cast<uint32_t>(vertices.size() * sizeof(PosNormalColorVertex)));
        memcpy(vbMem->data, vertices.data(), vertices.size() * sizeof(PosNormalColorVertex));
        m_vbh = bgfx::createVertexBuffer(vbMem, PosNormalColorVertex::ms_layout);

        // Create index buffer
        const bgfx::Memory* ibMem = bgfx::alloc(static_cast<uint32_t>(indices.size() * sizeof(uint16_t)));
        memcpy(ibMem->data, indices.data(), indices.size() * sizeof(uint16_t));
        m_ibh = bgfx::createIndexBuffer(ibMem);

        // std::cout << "Created vertex buffer: " << bgfx::isValid(m_vbh) 
        //           << ", index buffer: " << bgfx::isValid(m_ibh) << std::endl;
    } else {
        m_vbh = BGFX_INVALID_HANDLE;
        m_ibh = BGFX_INVALID_HANDLE;
        std::cout << "No data for mesh!" << std::endl;
    }
}

void ChunkMesh::clear() {
    m_vertices.clear();
    m_indices.clear();
    m_numIndices = 0;

    if (bgfx::isValid(m_vbh)) {
        bgfx::destroy(m_vbh);
        m_vbh = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_ibh)) {
        bgfx::destroy(m_ibh);
        m_ibh = BGFX_INVALID_HANDLE;
    }
}

void ChunkMesh::reserve(size_t vertexCount, size_t indexCount) {
    m_vertices.reserve(vertexCount);
    m_indices.reserve(indexCount);
}

MeshBuilder::MeshBuilder() {
    // Reserve some reasonable default space
    m_vertices.reserve(1024);
    m_indices.reserve(1536);
}

void MeshBuilder::addFace(const WorldPos& pos, Face face, uint32_t color) {
    // Use half-size for blocks (0.5 units)
    const float half = 0.5f;

    // Define vertices based on face
    float v0[3] = {0.0f, 0.0f, 0.0f};
    float v1[3] = {0.0f, 0.0f, 0.0f};
    float v2[3] = {0.0f, 0.0f, 0.0f};
    float v3[3] = {0.0f, 0.0f, 0.0f};
    float normal[3] = {0.0f, 0.0f, 0.0f};

    switch (face) {
        case Face::Front: // +Z
            v0[0] = pos.x - half; v0[1] = pos.y - half; v0[2] = pos.z + half;
            v1[0] = pos.x + half; v1[1] = pos.y - half; v1[2] = pos.z + half;
            v2[0] = pos.x + half; v2[1] = pos.y + half; v2[2] = pos.z + half;
            v3[0] = pos.x - half; v3[1] = pos.y + half; v3[2] = pos.z + half;
            normal[0] = 0; normal[1] = 0; normal[2] = 1;
            break;
            
        case Face::Back: // -Z
            v0[0] = pos.x + half; v0[1] = pos.y - half; v0[2] = pos.z - half;
            v1[0] = pos.x - half; v1[1] = pos.y - half; v1[2] = pos.z - half;
            v2[0] = pos.x - half; v2[1] = pos.y + half; v2[2] = pos.z - half;
            v3[0] = pos.x + half; v3[1] = pos.y + half; v3[2] = pos.z - half;
            normal[0] = 0; normal[1] = 0; normal[2] = -1;
            break;
            
        case Face::Top: // +Y
            v0[0] = pos.x - half; v0[1] = pos.y + half; v0[2] = pos.z - half;
            v1[0] = pos.x - half; v1[1] = pos.y + half; v1[2] = pos.z + half;
            v2[0] = pos.x + half; v2[1] = pos.y + half; v2[2] = pos.z + half;
            v3[0] = pos.x + half; v3[1] = pos.y + half; v3[2] = pos.z - half;
            normal[0] = 0; normal[1] = 1; normal[2] = 0;
            break;
            
        case Face::Bottom: // -Y
            v0[0] = pos.x - half; v0[1] = pos.y - half; v0[2] = pos.z - half;
            v1[0] = pos.x - half; v1[1] = pos.y - half; v1[2] = pos.z + half;
            v2[0] = pos.x + half; v2[1] = pos.y - half; v2[2] = pos.z + half;
            v3[0] = pos.x + half; v3[1] = pos.y - half; v3[2] = pos.z - half;
            normal[0] = 0; normal[1] = -1; normal[2] = 0;
            break;
            
        case Face::Right: // +X
            v0[0] = pos.x + half; v0[1] = pos.y - half; v0[2] = pos.z + half;
            v1[0] = pos.x + half; v1[1] = pos.y - half; v1[2] = pos.z - half;
            v2[0] = pos.x + half; v2[1] = pos.y + half; v2[2] = pos.z - half;
            v3[0] = pos.x + half; v3[1] = pos.y + half; v3[2] = pos.z + half;
            normal[0] = 1; normal[1] = 0; normal[2] = 0;
            break;
            
        case Face::Left: // -X
            v0[0] = pos.x - half; v0[1] = pos.y - half; v0[2] = pos.z - half;
            v1[0] = pos.x - half; v1[1] = pos.y - half; v1[2] = pos.z + half;
            v2[0] = pos.x - half; v2[1] = pos.y + half; v2[2] = pos.z + half;
            v3[0] = pos.x - half; v3[1] = pos.y + half; v3[2] = pos.z - half;
            normal[0] = -1; normal[1] = 0; normal[2] = 0;
            break;
    }

    addQuad(v0, v1, v2, v3, normal, color);
}

void MeshBuilder::addQuad(
    const float v0[], const float v1[],
    const float v2[], const float v3[],
    const float normal[], uint32_t color) {
    
    uint16_t baseIndex = static_cast<uint16_t>(m_vertices.size());

    // Add vertices with proper structure
    PosNormalColorVertex vertex;

    // Vertex 0
    vertex.pos[0] = v0[0];
    vertex.pos[1] = v0[1];
    vertex.pos[2] = v0[2];
    vertex.abgr = color;
    vertex.normal[0] = normal[0];
    vertex.normal[1] = normal[1];
    vertex.normal[2] = normal[2];
    //vertex.u = 0.0f; vertex.v = 0.0f;
    m_vertices.push_back(vertex);

    // Vertex 1
    vertex.pos[0] = v1[0];
    vertex.pos[1] = v1[1];
    vertex.pos[2] = v1[2];
    vertex.abgr = color;
    vertex.normal[0] = normal[0];
    vertex.normal[1] = normal[1];
    vertex.normal[2] = normal[2];
    //vertex.u = 1.0f; vertex.v = 0.0f;
    m_vertices.push_back(vertex);

    // Vertex 2
    vertex.pos[0] = v2[0];
    vertex.pos[1] = v2[1];
    vertex.pos[2] = v2[2];
    vertex.abgr = color;
    vertex.normal[0] = normal[0];
    vertex.normal[1] = normal[1];
    vertex.normal[2] = normal[2];
    //vertex.u = 1.0f; vertex.v = 1.0f;
    m_vertices.push_back(vertex);

    // Vertex 3
    vertex.pos[0] = v3[0];
    vertex.pos[1] = v3[1];
    vertex.pos[2] = v3[2];
    vertex.abgr = color;
    vertex.normal[0] = normal[0];
    vertex.normal[1] = normal[1];
    vertex.normal[2] = normal[2];
    //vertex.u = 0.0f; vertex.v = 1.0f;
    m_vertices.push_back(vertex);

    // Add indices (two triangles, counter-clockwise winding)
    m_indices.push_back(baseIndex + 0);
    m_indices.push_back(baseIndex + 1);
    m_indices.push_back(baseIndex + 2);

    m_indices.push_back(baseIndex + 0);
    m_indices.push_back(baseIndex + 2);
    m_indices.push_back(baseIndex + 3);
}

void MeshBuilder::clear() {
    m_vertices.clear();
    m_indices.clear();
}

void MeshBuilder::reserve(size_t expectedFaces) {
    m_vertices.reserve(expectedFaces * 4);  // 4 vertices per face
    m_indices.reserve(expectedFaces * 6);   // 6 indices per face
}