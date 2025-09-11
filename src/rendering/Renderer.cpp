#include "Renderer.h"
#include "platform/Platform.h"
#include "Shader.h"
#include "Mesh.h"
#include "../core/Camera.h"
#include "../world/Chunk.h"
#include "../utils/MathUtils.h"
#include <iostream>
#include <chrono>
#include <bgfx/platform.h>
#include <bx/math.h>

#ifdef VOXEL_PLATFORM_WINDOWS
#include <Windows.h>
#endif

Renderer::Renderer()
{
    m_shaderMgr = ShaderManager::getInstance();
}

Renderer::~Renderer()
{
    shutdown();
}

bool Renderer::initialize(void* windowHandle, uint32_t width, uint32_t height)
{
    m_width = width;
    m_height = height;
    m_resetFlags = BGFX_RESET_VSYNC;

    std::cout << "Initializing renderer..." << std::endl;
    std::cout << "Window handle: " << windowHandle << std::endl;
    std::cout << "Window size: " << width << "x" << height << std::endl;

    // Validate window handle
    if (!windowHandle)
    {
        std::cerr << "ERROR: Invalid window handle provided to renderer!" << std::endl;
        return false;
    }

#ifdef VOXEL_PLATFORM_WINDOWS
    // On Windows, validate that the HWND is valid
    HWND hwnd = (HWND)windowHandle;
    if (!IsWindow(hwnd))
    {
        std::cerr << "ERROR: Invalid HWND provided to renderer!" << std::endl;
        return false;
    }

    // Make sure the window is visible
    if (!IsWindowVisible(hwnd))
    {
        std::cout << "Warning: Window is not visible, making it visible..." << std::endl;
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }

    std::cout << "HWND validation passed" << std::endl;
#endif

    // Called before bgfx::init to signal to bgfx not to create a render thread.
    bgfx::renderFrame();

    // Setup platform data
    bgfx::PlatformData pd;
    memset(&pd, 0, sizeof(pd));
    pd.nwh = windowHandle;
    pd.context = nullptr;
    pd.backBuffer = nullptr;
    pd.backBufferDS = nullptr;

    // Platform-specific display handle (only needed for X11)
#ifdef VOXEL_PLATFORM_LINUX
    // For X11, we might need the display handle
    // This should ideally come from the Window class
    pd.ndt = nullptr; // Window should provide this if needed
#endif

    bgfx::setPlatformData(pd);

    // Try different renderers in order of preference
    std::vector<bgfx::RendererType::Enum> renderers = {
        bgfx::RendererType::Direct3D11,   // Most stable on Windows
        bgfx::RendererType::OpenGL,       // Good fallback
        bgfx::RendererType::Direct3D12,   // Newer but might have issues
        bgfx::RendererType::Vulkan        // Try Vulkan last due to driver issues
    };

    for (auto rendererType : renderers)
    {
        std::cout << "Trying renderer: " << bgfx::getRendererName(rendererType) << std::endl;

        bgfx::Init init;
        init.type = rendererType;
        init.vendorId = BGFX_PCI_ID_NONE;
        init.resolution.width = width;
        init.resolution.height = height;
        init.resolution.reset = m_resetFlags;
        init.platformData = pd;

        // Set reasonable limits
        init.limits.maxEncoders = 1;
        init.limits.transientVbSize = 6 << 20;
        init.limits.transientIbSize = 2 << 20;

        if (bgfx::init(init))
        {
            std::cout << "Successfully initialized bgfx with: "
                << bgfx::getRendererName(bgfx::getRendererType()) << std::endl;
            break;
        }
        else
        {
            std::cout << "Failed to initialize with " << bgfx::getRendererName(rendererType) << std::endl;

            // Make sure bgfx is properly shutdown before trying next renderer
            bgfx::shutdown();
        }

        // If this is the last renderer and it failed, return false
        if (rendererType == renderers.back())
        {
            std::cerr << "All renderers failed to initialize!" << std::endl;
            return false;
        }
    }

    // Verify bgfx is actually initialized
    if (bgfx::getRendererType() == bgfx::RendererType::Noop)
    {
        std::cerr << "bgfx initialized but using NOOP renderer!" << std::endl;
        return false;
    }

    std::cout << "Final renderer: " << bgfx::getRendererName(bgfx::getRendererType()) << std::endl;

    // Enable debug text
    bgfx::setDebug(BGFX_DEBUG_TEXT);

    // Set view 0 to same dimensions as window and clear color
    bgfx::setViewClear(0,
                       BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
                       0x303030ff,  // Dark grey background
                       1.0f,
                       0
    );

    bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height));

    // Create uniforms
    m_lightDirUniform = bgfx::createUniform("u_lightDir", bgfx::UniformType::Vec4);
    m_ambientColorUniform = bgfx::createUniform("u_ambientColor", bgfx::UniformType::Vec4);
    m_fogParamsUniform = bgfx::createUniform("u_fogParams", bgfx::UniformType::Vec4);
    m_fogColorUniform = bgfx::createUniform("u_fogColor", bgfx::UniformType::Vec4);
    m_timeUniform = bgfx::createUniform("u_timeAndRandom", bgfx::UniformType::Vec4);
    m_gridParamsUniform = bgfx::createUniform("u_gridParams", bgfx::UniformType::Vec4);

    // Initialize vertex layout for blocks
    PosNormalColorVertex::init();
    m_vertexLayout = PosNormalColorVertex::ms_layout;

    if (!createDefaultShaders())
    {
        std::cerr << "Failed to create default shaders!" << std::endl;
        return false;
    }

    std::cout << "Renderer initialized successfully" << std::endl;

    createDebugGeometry();

    return true;
}

void Renderer::shutdown()
{
    bgfx::frame(); // Submit an empty frame
    bgfx::frame(); // Double buffer

    ShaderManager::shutdown();

    bgfx::destroy(m_lightDirUniform);
    bgfx::destroy(m_ambientColorUniform);
    bgfx::destroy(m_fogParamsUniform);
    bgfx::destroy(m_fogColorUniform);
    bgfx::destroy(m_timeUniform);
    bgfx::destroy(m_gridParamsUniform);

    bgfx::shutdown();
}

void Renderer::beginFrame()
{
    // Reset draw call tracking
    m_hasDrawCalls = false;

    // This dummy draw call is here to make sure that view 0 is cleared
    bgfx::touch(0);

    // Set lighting uniforms optimized for orthographic/isometric view
    const float lightDir[4] = {
        0.5f,   // X: from right
        -0.7f,  // Y: from above
        -0.5f,  // Z: from back
        0.8f    // Intensity
    };
    bgfx::setUniform(m_lightDirUniform, lightDir);

    // Ambient lighting
    const float ambientColor[4] = {
        0.35f,  // R
        0.38f,  // G
        0.45f,  // B
        1.8f    // Intensity
    };
    bgfx::setUniform(m_ambientColorUniform, ambientColor);

    // Fog parameters
    const float fogParams[4] = {
        30.0f,  // Start distance
        120.0f, // End distance
        0.4f,   // Density
        0.0f    // Enabled (0=disabled)
    };
    bgfx::setUniform(m_fogParamsUniform, fogParams);

    // Fog color
    const float fogColor[4] = {
        0.65f,  // R
        0.68f,  // G
        0.75f,  // B
        1.0f    // Alpha
    };
    bgfx::setUniform(m_fogColorUniform, fogColor);

    // Time for animated effects
    static auto startTime = std::chrono::steady_clock::now();
    auto currentTime = std::chrono::steady_clock::now();
    auto duration = currentTime - startTime;
    float time = std::chrono::duration<float>(duration).count();

    const float timeAndRandom[4] = { time, 0.0f, 0.0f, 0.0f };
    bgfx::setUniform(m_timeUniform, timeAndRandom);

    // Grid parameters if needed
    const float gridParams[4] = {
        50.0f,  // Fade start
        100.0f, // Fade end
        0.02f,  // Line width
        0.0f    // Disabled by default
    };
    bgfx::setUniform(m_gridParamsUniform, gridParams);
}

void Renderer::endFrame()
{
    // Always ensure we have at least one draw call per frame
    if (!m_hasDrawCalls)
    {
        // Submit an empty draw call to prevent black frames
        bgfx::touch(0);
    }

    // Advance to next frame
    bgfx::frame();
}

void Renderer::setCamera(OrthoCamera* camera)
{
    if (!camera)
    {
        return;
    }
    else
    {
        m_camera = camera;
    }

    float view[16];
    float proj[16];

    m_camera->getViewMatrix(view);
    m_camera->getProjMatrix(proj, getAspectRatio());

    // Set view 0 default viewport.
    bgfx::setViewRect(0, 0, 0, uint16_t(m_width), uint16_t(m_height));

    bgfx::setViewTransform(0, view, proj);

    // Set camera uniforms for shaders
    //if (m_chunkShader) {
        // Might want to pass camera position for fog, etc.
        // m_chunkShader->setVec3("u_cameraPos", camera->getPosition());
    //}
}

void Renderer::renderChunk(ChunkMesh* mesh, const WorldPos& position)
{
    if (!mesh || !mesh->isValid()) return;

    // Get the chunk shader first
    Shader* shader = m_shaderMgr->getShader("chunk");
    if (!shader || !shader->isValid())
    {
        // Don't spam the console every frame
        static bool errorLogged = false;
        if (!errorLogged)
        {
            std::cout << "Chunk shader does not exist or is invalid!" << std::endl;
            errorLogged = true;
        }
        return;
    }

    // Set model matrix (translation for chunk position)
    float mtx[16];
    bx::mtxTranslate(mtx,
                     static_cast<float>(position.x),
                     static_cast<float>(position.y),
                     static_cast<float>(position.z));

    bgfx::setTransform(mtx);

    // Set render state
    uint64_t state = 0
        | BGFX_STATE_WRITE_RGB
        | BGFX_STATE_WRITE_A
        | BGFX_STATE_WRITE_Z
        | BGFX_STATE_DEPTH_TEST_LESS
        | BGFX_STATE_CULL_CW
        | BGFX_STATE_MSAA;

    // Track that we have draw calls this frame
    m_hasDrawCalls = true;

    // Let mesh handle its own rendering
    mesh->render(state, shader->getHandle());
}

void Renderer::renderChunkBoundaries(const std::vector<Chunk*>& chunks)
{
    Shader* debugShader = m_shaderMgr->getShader("debug");
    if (!m_debugEnabled || !debugShader->isValid()) return;

    for (const Chunk* chunk : chunks)
    {
        if (!chunk) continue;

        glm::vec3 chunkPos = MathUtils::chunkToWorld(chunk->getCoord());

        // Create transform matrix with chunk dimensions
        float mtx[16];
        bx::mtxSRT(mtx,
                   Constants::CHUNK_SIZE, Constants::CHUNK_HEIGHT, Constants::CHUNK_SIZE,  // Scale
                   0, 0, 0,  // Rotation
                   chunkPos.x, chunkPos.y, chunkPos.z  // Translation
        );

        bgfx::setTransform(mtx);
        bgfx::setVertexBuffer(0, m_debugLineVB);
        bgfx::setIndexBuffer(m_debugLineIB);

        uint64_t state = 0
            | BGFX_STATE_WRITE_RGB
            | BGFX_STATE_WRITE_A
            | BGFX_STATE_WRITE_Z
            | BGFX_STATE_DEPTH_TEST_LESS
            | BGFX_STATE_PT_LINES;  // Line primitive

        bgfx::setState(state);
        bgfx::submit(0, debugShader->getHandle());
    }
}

// void Renderer::createTestCube() {
//     // Create a simple cube at origin
//     PosNormalColorVertex vertices[] = {
//         // Front face (red)
//         {-5.0f, -5.0f,  5.0f, 0, 0, 1, 0xFF0000FF},
//         { 5.0f, -5.0f,  5.0f, 0, 0, 1, 0xFF0000FF},
//         { 5.0f,  5.0f,  5.0f, 0, 0, 1, 0xFF0000FF},
//         {-5.0f,  5.0f,  5.0f, 0, 0, 1, 0xFF0000FF},

//         // Back face (green)
//         { 5.0f, -5.0f, -5.0f, 0, 0, -1, 0xFF00FF00},
//         {-5.0f, -5.0f, -5.0f, 0, 0, -1, 0xFF00FF00},
//         {-5.0f,  5.0f, -5.0f, 0, 0, -1, 0xFF00FF00},
//         { 5.0f,  5.0f, -5.0f, 0, 0, -1, 0xFF00FF00},

//         // Top face (blue)
//         {-5.0f,  5.0f,  5.0f, 0, 1, 0, 0xFFFF0000},
//         { 5.0f,  5.0f,  5.0f, 0, 1, 0, 0xFFFF0000},
//         { 5.0f,  5.0f, -5.0f, 0, 1, 0, 0xFFFF0000},
//         {-5.0f,  5.0f, -5.0f, 0, 1, 0, 0xFFFF0000},

//         // Bottom face (yellow)
//         {-5.0f, -5.0f, -5.0f, 0, -1, 0, 0xFF00FFFF},
//         { 5.0f, -5.0f, -5.0f, 0, -1, 0, 0xFF00FFFF},
//         { 5.0f, -5.0f,  5.0f, 0, -1, 0, 0xFF00FFFF},
//         {-5.0f, -5.0f,  5.0f, 0, -1, 0, 0xFF00FFFF},

//         // Right face (magenta)
//         { 5.0f, -5.0f,  5.0f, 1, 0, 0, 0xFFFF00FF},
//         { 5.0f, -5.0f, -5.0f, 1, 0, 0, 0xFFFF00FF},
//         { 5.0f,  5.0f, -5.0f, 1, 0, 0, 0xFFFF00FF},
//         { 5.0f,  5.0f,  5.0f, 1, 0, 0, 0xFFFF00FF},

//         // Left face (cyan)
//         {-5.0f, -5.0f, -5.0f, -1, 0, 0, 0xFFFFFF00},
//         {-5.0f, -5.0f,  5.0f, -1, 0, 0, 0xFFFFFF00},
//         {-5.0f,  5.0f,  5.0f, -1, 0, 0, 0xFFFFFF00},
//         {-5.0f,  5.0f, -5.0f, -1, 0, 0, 0xFFFFFF00}
//     };

//     static BlockVertex cubeVertices[] =
//     {
//         {-1.0f,  1.0f,  1.0f, 0xff000000 },
//         { 1.0f,  1.0f,  1.0f, 0xff0000ff },
//         {-1.0f, -1.0f,  1.0f, 0xff00ff00 },
//         { 1.0f, -1.0f,  1.0f, 0xff00ffff },
//         {-1.0f,  1.0f, -1.0f, 0xffff0000 },
//         { 1.0f,  1.0f, -1.0f, 0xffff00ff },
//         {-1.0f, -1.0f, -1.0f, 0xffffff00 },
//         { 1.0f, -1.0f, -1.0f, 0xffffffff },
//     };

//     uint16_t indices[] = {
//         0, 1, 2,  2, 3, 0,    // Front
//         4, 5, 6,  6, 7, 4,    // Back
//         8, 9, 10, 10, 11, 8,  // Top
//         12, 13, 14, 14, 15, 12, // Bottom
//         16, 17, 18, 18, 19, 16, // Right
//         20, 21, 22, 22, 23, 20, // Left
//     };

//     static const uint16_t cubeTriList[] =
//     {
//         0, 1, 2, // 0
//         1, 3, 2,
//         4, 6, 5, // 2
//         5, 6, 7,
//         0, 2, 4, // 4
//         4, 2, 6,
//         1, 5, 3, // 6
//         5, 7, 3,
//         0, 4, 1, // 8
//         4, 5, 1,
//         2, 3, 6, // 10
//         6, 3, 7,
//     };

//     const bgfx::Memory* vbMem = bgfx::alloc(sizeof(vertices));
//     memcpy(vbMem->data, vertices, sizeof(vertices));
//     m_testCubeVB = bgfx::createVertexBuffer(vbMem, PosNormalColorVertex::ms_layout);

//     const bgfx::Memory* ibMem = bgfx::alloc(sizeof(indices));
//     memcpy(ibMem->data, indices, sizeof(indices));
//     m_testCubeIB = bgfx::createIndexBuffer(ibMem);

//     std::cout << "Test cube created!" << std::endl;
// }

// void Renderer::renderTestCube() {
//     if (!bgfx::isValid(m_testCubeVB)) return;

//     // Set transform to origin
//     float mtx[16];
//     //bx::mtxIdentity(mtx);
//     bgfx::setTransform(mtx);

//     // Set vertex and index buffer
//     bgfx::setVertexBuffer(0, m_testCubeVB);
//     bgfx::setIndexBuffer(m_testCubeIB);

//     // Set render state
//     uint64_t state = 0
//         | BGFX_STATE_WRITE_RGB
//         | BGFX_STATE_WRITE_A
//         | BGFX_STATE_WRITE_Z
//         | BGFX_STATE_DEPTH_TEST_LESS
//         | BGFX_STATE_CULL_CW;

//     bgfx::setState(state);

//     // Submit primitive for rendering
//     bgfx::submit(0, m_chunkShader->getHandle());
// }

bool Renderer::createDefaultShaders()
{
    Shader* chunkShader = m_shaderMgr->loadShader(
        "chunk",
        "shaders/compiled/glsl/vs_chunk.bin",
        "shaders/compiled/glsl/fs_chunk.bin"
    );

    Shader* debugShader = m_shaderMgr->loadShader(
        "debug",
        "shaders/compiled/glsl/vs_debug.bin",
        "shaders/compiled/glsl/fs_debug.bin"
    );

    Shader* gridShader = m_shaderMgr->loadShader(
        "grid",
        "shaders/compiled/glsl/vs_grid.bin",
        "shaders/compiled/glsl/fs_grid.bin"
    );

    if (!chunkShader || !debugShader || !gridShader)
    {
        std::cerr << "Failed to load shaders!" << std::endl;
        return false;
    }

    return true;
}

void Renderer::createDebugGeometry()
{
    // Create a wireframe cube for chunk boundaries
    struct DebugVertex
    {
        float x, y, z;
        uint32_t abgr;
    };

    static bgfx::VertexLayout debugLayout;
    debugLayout
        .begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();

    // Vertices for a unit cube (will be scaled per chunk)
    DebugVertex vertices[] = {
        // Bottom face corners
        {0.0f, 0.0f, 0.0f, 0xFF00FF00}, // Green for chunk boundaries
        {1.0f, 0.0f, 0.0f, 0xFF00FF00},
        {1.0f, 0.0f, 1.0f, 0xFF00FF00},
        {0.0f, 0.0f, 1.0f, 0xFF00FF00},
        // Top face corners
        {0.0f, 1.0f, 0.0f, 0xFF00FF00},
        {1.0f, 1.0f, 0.0f, 0xFF00FF00},
        {1.0f, 1.0f, 1.0f, 0xFF00FF00},
        {0.0f, 1.0f, 1.0f, 0xFF00FF00},
    };

    // Line indices for wireframe
    uint16_t indices[] = {
        // Bottom face
        0, 1, 1, 2, 2, 3, 3, 0,
        // Top face
        4, 5, 5, 6, 6, 7, 7, 4,
        // Vertical edges
        0, 4, 1, 5, 2, 6, 3, 7
    };

    const bgfx::Memory* vbMem = bgfx::alloc(sizeof(vertices));
    memcpy(vbMem->data, vertices, sizeof(vertices));
    m_debugLineVB = bgfx::createVertexBuffer(vbMem, debugLayout);

    const bgfx::Memory* ibMem = bgfx::alloc(sizeof(indices));
    memcpy(ibMem->data, indices, sizeof(indices));
    m_debugLineIB = bgfx::createIndexBuffer(ibMem);
}

void Renderer::resize(uint32_t width, uint32_t height)
{
    m_width = width;
    m_height = height;
    bgfx::reset(width, height, m_resetFlags);
    bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height));
}

void Renderer::setDepthVisualizationMode(DepthVisMode mode)
{
    m_depthVisMode = mode;

    const float heightFogParams[4] = { 20.0f, 80.0f, 0.6f, 1.0f };
    const float distanceFogParams[4] = { 10.0f, 60.0f, 0.8f, 1.0f };
    switch (mode)
    {
        case DepthVisMode::None:
            // Normal rendering
            break;
        case DepthVisMode::HeightGradient:
            // Emphasize height differences
            bgfx::setUniform(m_fogParamsUniform, heightFogParams);
            break;
        case DepthVisMode::DistanceFog:
            // Strong distance-based fog
            bgfx::setUniform(m_fogParamsUniform, distanceFogParams);
            break;
        case DepthVisMode::EdgeOutlines:
            // Enable edge detection post-process
            // (Would need to implement post-process pass)
            break;
    }
}