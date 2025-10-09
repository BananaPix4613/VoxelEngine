#include "VoxelApplication.h"
#include <iostream>
#include <exception>

using namespace VoxelEngine;

int main(int argc, char** argv)
{
    try
    {
        std::cout << "=== Voxel Engine Test Application ===" << std::endl;
        std::cout << "Starting up..." << std::endl;

        // Configure the base application
        ApplicationConfig appConfig;
        appConfig.name = "Voxel Engine - Test Application";
        appConfig.version = "0.1.0";
        appConfig.targetFPS = 60;
        appConfig.showFPS = true;

        // Window configuration
        appConfig.windowConfig.title = "Voxel Engine - Isometric Renderer";
        appConfig.windowConfig.width = 1920;
        appConfig.windowConfig.height = 1080;
        appConfig.windowConfig.mode = WindowMode::Windowed;
        appConfig.windowConfig.vsync = true;
        appConfig.windowConfig.resizable = true;
        appConfig.windowConfig.msaaSamples = 4;

        // Configure voxel-specific settings
        Core::VoxelApplication::VoxelAppConfig voxelConfig;

        // Camera configuration
        voxelConfig.cameraConfig.renderDistance = 8;
        voxelConfig.cameraConfig.minZoom = 0.2f;
        voxelConfig.cameraConfig.maxZoom = 30.0f;
        voxelConfig.cameraConfig.zoomSpeed = 0.15f;
        voxelConfig.cameraConfig.minWorldY = -50.0f;
        voxelConfig.cameraConfig.maxWorldY = 200.0f;
        voxelConfig.cameraConfig.nearPlane = -1000.0f;
        voxelConfig.cameraConfig.farPlane = 1000.0f;

        // Voxel storage configuration
        voxelConfig.storageConfig.worldSize = 1000.0f;
        voxelConfig.storageConfig.autoSplit = true;
        voxelConfig.storageConfig.autoMerge = true;
        voxelConfig.storageConfig.mergeFactor = 0.25f;
        voxelConfig.storageConfig.generateCliffNotes = true;
        voxelConfig.storageConfig.cliffNotesInterval = 100;

        // Mesh generator configuration
        voxelConfig.generatorConfig.enableGreedyMeshing = true;
        voxelConfig.generatorConfig.enableAmbientOcclusion = false; // Disable for performance
        voxelConfig.generatorConfig.generateNormals = true;
        voxelConfig.generatorConfig.generateUVs = true;
        voxelConfig.generatorConfig.maxVerticesPerMesh = 65536;
        voxelConfig.generatorConfig.maxQuadSize = 256;
        voxelConfig.generatorConfig.mergeAcrossColors = false;

        // Renderer settings
        voxelConfig.rendererSettings.enableShadows = false;
        voxelConfig.rendererSettings.enableSSAO = false;
        voxelConfig.rendererSettings.enableFog = true;
        voxelConfig.rendererSettings.fogStart = 200.0f;
        voxelConfig.rendererSettings.fogEnd = 800.0f;
        voxelConfig.rendererSettings.fogColor = 0xFFCCDDFF;
        voxelConfig.rendererSettings.clearColor = 0x87CEEBFF; // Sky blue
        voxelConfig.rendererSettings.enableFrustumCulling = true;
        voxelConfig.rendererSettings.enableOcclusionCulling = true; // Can enable for better performance
        voxelConfig.rendererSettings.enableLOD = true;
        voxelConfig.rendererSettings.maxDrawCalls = 2000;
        voxelConfig.rendererSettings.enableAntialiasing = true;
        voxelConfig.rendererSettings.msaaSamples = 4;
        voxelConfig.rendererSettings.enableVSync = true;
        voxelConfig.rendererSettings.showWireframe = false;
        voxelConfig.rendererSettings.showBounds = false;
        voxelConfig.rendererSettings.showLODColors = false;

        // Render pipeline configuration
        voxelConfig.pipelineConfig.asyncMeshGeneration = false;
        voxelConfig.pipelineConfig.enablePredictiveLoading = false;
        voxelConfig.pipelineConfig.meshGenerationThreads = 4;
        voxelConfig.pipelineConfig.maxPendingMeshes = 16;
        voxelConfig.pipelineConfig.updateRadius = 500.0f;
        voxelConfig.pipelineConfig.predictionMinSpeed = 0.5f;
        voxelConfig.pipelineConfig.predictionTimeHorizon = 1.5f;
        voxelConfig.pipelineConfig.predictionSteps = 3;
        voxelConfig.pipelineConfig.velocitySmoothingFactor = 0.3f;

        // World generation
        voxelConfig.generateTestWorld = true;
        voxelConfig.testWorldSize = 64;
        voxelConfig.testWorldHeight = 50;

        // Input settings
        voxelConfig.cameraPanSpeed = 10.0f;
        voxelConfig.cameraRotationSpeed = 45.0f;
        voxelConfig.mousePanSensitivity = 0.5f;
        voxelConfig.scrollZoomSensitivity = 0.15f;

        // Voxel editing
        voxelConfig.enableVoxelEditing = false;
        voxelConfig.paintColor = 0xFFFF6B6B; // Nice red color
        voxelConfig.brushSize = 3.0f;

        // Debug settings
        voxelConfig.showDebugOverlay = true;
        voxelConfig.showCameraInfo = true;
        voxelConfig.showPerformanceStats = true;

        // Create and run the application
        Core::VoxelApplication app(appConfig, voxelConfig);

        std::cout << std::endl;
        std::cout << "=== Controls ===" << std::endl;
        std::cout << "WASD         - Move camera" << std::endl;
        std::cout << "Z/X          - Zoom in/out" << std::endl;
        std::cout << "Q/E          - Rotate view" << std::endl;
        std::cout << "Space        - Move camera up" << std::endl;
        std::cout << "Shift        - Move faster / Move camera down" << std::endl;
        std::cout << "Mouse Scroll - Zoom in/out" << std::endl;
        std::cout << "Middle Mouse - Pan camera (drag)" << std::endl;
        std::cout << "Left Click   - Place voxel" << std::endl;
        std::cout << "Right Click  - Remove voxel" << std::endl;
        std::cout << "Shift+Click  - Brush paint/erase (larger area)" << std::endl;
        std::cout << std::endl;
        std::cout << "=== Keyboard Shortcuts ===" << std::endl;
        std::cout << "ESC          - Quit application" << std::endl;
        std::cout << "P            - Pause/unpause" << std::endl;
        std::cout << "R            - Reset camera" << std::endl;
        std::cout << "Ctrl+R       - Regenerate world" << std::endl;
        std::cout << "Ctrl+C       - Clear world" << std::endl;
        std::cout << "F1           - Toggle wireframe mode" << std::endl;
        std::cout << "F2           - Toggle debug/stats overlay" << std::endl;
        std::cout << "F5           - Print detailed statistics to console" << std::endl;
        std::cout << "F6           - Cycles occlusion culling mode" << std::endl;
        std::cout << "F7           - Toggles LOD rendering" << std::endl;
        std::cout << "F8           - Clears the render cache" << std::endl;
        std::cout << "==================" << std::endl;
        std::cout << std::endl;

        int exitCode = app.Run();

        std::cout << "Application exited with code: " << exitCode << std::endl;
        return exitCode;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return -1;
    }
    catch (...)
    {
        std::cerr << "Fatal error: Unknown exception" << std::endl;
        return -2;
    }
}