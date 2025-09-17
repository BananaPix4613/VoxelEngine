#include "VoxelApplication.h"
#include <iostream>

int main()
{
    try
    {
        VoxelEngine::Core::VoxelApplication app;
        return app.Run();
    }
    catch (const std::exception& e)
    {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return -1;
    }
    catch (...)
    {
        std::cerr << "Unknown fatal error occurred" << std::endl;
        return -1;
    }
}