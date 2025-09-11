#pragma once
#include <bgfx/bgfx.h>
#include <vector>
#include "../utils/Types.h"

// Vertex structure for blocks
struct BlockVertex {
    float x, y, z;           // Position - 12 bytes
    uint32_t color;          // Color ABGR - 4 bytes
    float nx, ny, nz;        // Normal - 12 bytes
    float u, v;              // Texture coords - 8 bytes
    // Total: 36 bytes

    static void init() {
        ms_layout
            .begin()
            .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true, true)  // normalized, as int
            .add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
            .end();
    }

    static bgfx::VertexLayout ms_layout;
};

struct PosNormalColorVertex {
    float pos[3];
    float normal[3];
    uint32_t abgr;

    static void init() {
        ms_layout
            .begin()
            .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::Normal,   3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::Color0,   4, bgfx::AttribType::Uint8, true)
            .end();
    };

    static bgfx::VertexLayout ms_layout;
};

// Face enumeration for block faces
enum class Face {
    Left,   // -X
    Right,  // +X
    Bottom, // -Y
    Top,    // +Y
    Back,   // -Z
    Front   // +Z
};

// Base mesh class
class Mesh {
protected:
    bgfx::VertexBufferHandle m_vbh = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle m_ibh = BGFX_INVALID_HANDLE;
    uint32_t m_numIndices = 0;

public:
    Mesh() = default;
    virtual ~Mesh();

    void render(uint64_t state = 0, bgfx::ProgramHandle handle = BGFX_INVALID_HANDLE) const;
    bool isValid() const { return bgfx::isValid(m_vbh); }
    uint32_t getIndexCount() const { return m_numIndices; }
    bgfx::VertexBufferHandle getVertexBuffer() const { return m_vbh; }
    bgfx::IndexBufferHandle getIndexBuffer() const { return m_ibh; }
};

// Specialized mesh for chunks
class ChunkMesh : public Mesh {
private:
    // Keep a copy for potential CPU-side operations
    std::vector<PosNormalColorVertex> m_vertices;
    std::vector<uint16_t> m_indices;

public:
    ChunkMesh() = default;
    ~ChunkMesh() = default;

    void update(const std::vector<PosNormalColorVertex>& vertices,
                const std::vector<uint16_t>& indices);
    void clear();

    // Reserve space for expected vertex/index count
    void reserve(size_t vertexCount, size_t indexCount);

    // Get mesh stats for debugging
    size_t getVertexCount() const { return m_vertices.size(); }
    size_t getTriangleCount() const { return m_indices.size() / 3; }
};

// Helper class for building chunk meshes
class MeshBuilder {
private:
    std::vector<PosNormalColorVertex> m_vertices;
    std::vector<uint16_t> m_indices;

public:
    MeshBuilder();

    // Add a complete block face
    void addFace(const WorldPos& pos, Face face, uint32_t color);

    // Add a custom quad
    void addQuad(
        const float v0[], const float v1[],
        const float v2[], const float v3[],
        const float normal[], uint32_t color
    );

    // Get the built data
    const std::vector<PosNormalColorVertex>& getVertices() const { return m_vertices; }
    const std::vector<uint16_t>& getIndices() const { return m_indices; }

    // Clear for reuse
    void clear();
    void reserve(size_t expectedFaces);
};