#pragma once
#include "../utils/Types.h"
#include <bgfx/bgfx.h>
#include <memory>
#include <vector>

class Shader;
class ShaderManager;
class Chunk;
class ChunkMesh;
class OrthoCamera;

enum class DepthVisMode
{
    None,
    HeightGradient,
    DistanceFog,
    EdgeOutlines,
};

class Renderer
{
private:
    bgfx::UniformHandle m_lightDirUniform;
    bgfx::UniformHandle m_ambientColorUniform;
    bgfx::UniformHandle m_fogParamsUniform;
    bgfx::UniformHandle m_fogColorUniform;
    bgfx::UniformHandle m_timeUniform;
    bgfx::UniformHandle m_gridParamsUniform;

    bgfx::VertexLayout m_vertexLayout;

    OrthoCamera* m_camera;
    ShaderManager* m_shaderMgr;

    // View information
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_resetFlags;

    bool m_debugEnabled = true;

    bgfx::VertexBufferHandle m_debugLineVB = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle m_debugLineIB = BGFX_INVALID_HANDLE;

    DepthVisMode m_depthVisMode;

    bool m_hasDrawCalls = false;

public:
    Renderer();
    ~Renderer();

    bool initialize(void* windowHandle, uint32_t width, uint32_t height);
    void shutdown();

    void beginFrame();
    void endFrame();

    void setCamera(OrthoCamera* camera);
    OrthoCamera* getCamera() const { return m_camera; }
    void toggleDebug() { m_debugEnabled = !m_debugEnabled; }
    bool isDebugEnabled() const { return m_debugEnabled; }
    void renderChunk(ChunkMesh* mesh, const WorldPos& position);
    void renderChunkBoundaries(const std::vector<Chunk*>& chunks);

    bool createDefaultShaders();
    void createDebugGeometry();

    void resize(uint32_t width, uint32_t height);
    float getAspectRatio() const { return (float)m_width / m_height; }
    void setDepthVisualizationMode(DepthVisMode mode);

    const bgfx::VertexLayout& getVertexLayout() const { return m_vertexLayout; }
};