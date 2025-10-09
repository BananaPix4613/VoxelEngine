#include "Shader.h"
#include <fstream>
#include <iostream>
#include <vector>

ShaderManager* ShaderManager::s_instance = nullptr;

Shader::~Shader()
{
    // Destroy program
    if (bgfx::isValid(m_program))
    {
        bgfx::destroy(m_program);
    }
}

bool Shader::load(const std::string& vsPath, const std::string& fsPath)
{
    m_vsPath = vsPath;
    m_fsPath = fsPath;
    m_isCompute = false;

    bgfx::ShaderHandle vsh = loadShader(vsPath);
    bgfx::ShaderHandle fsh = loadShader(fsPath);

    if (!bgfx::isValid(vsh) || !bgfx::isValid(fsh))
    {
        std::cerr << "Failed to load shaders: " << vsPath << ", " << fsPath << std::endl;
        return false;
    }

    m_program = bgfx::createProgram(vsh, fsh, true); // true = destroy shaders when program is destroyed

    if (!bgfx::isValid(m_program))
    {
        std::cerr << "Failed to create shader program" << std::endl;
        return false;
    }

    return true;
}

bool Shader::loadCompute(const std::string& csPath)
{
    m_csPath = csPath;
    m_isCompute = true;

    bgfx::ShaderHandle csh = loadShader(csPath);

    if (!bgfx::isValid(csh))
    {
        std::cerr << "Failed to load compute shader: " << csPath << std::endl;
        return false;
    }

    m_program = bgfx::createProgram(csh, true); // true = destroy shader when program is destroyed

    if (!bgfx::isValid(m_program))
    {
        std::cerr << "Failed to create compute shader program" << std::endl;
        return false;
    }

    return true;
}

bgfx::ShaderHandle Shader::loadShader(const std::string& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open())
    {
        std::cerr << "Failed to open shader file: " << path << std::endl;
        return BGFX_INVALID_HANDLE;
    }

    size_t fileSize = file.tellg();
    file.seekg(0);

    const bgfx::Memory* mem = bgfx::alloc(static_cast<uint32_t>(fileSize + 1));
    file.read((char*)mem->data, fileSize);
    mem->data[fileSize] = '\0';
    file.close();

    bgfx::ShaderHandle handle = bgfx::createShader(mem);

    if (!bgfx::isValid(handle))
    {
        std::cerr << "Failed to create shader from: " << path << std::endl;
    }

    return handle;
}

void Shader::bind() const
{
    // The actual binding happens in submit, this is just for tracking
}

bgfx::UniformInfo& Shader::getUniformInfo(const bgfx::UniformHandle handle, bgfx::UniformType::Enum type)
{
    bgfx::UniformInfo info;
    bgfx::getUniformInfo(handle, info);
    return info;
}

void Shader::setMat4(const bgfx::UniformHandle handle, const float* matrix)
{
    bgfx::setUniform(handle, matrix);
}

void Shader::setVec3(const bgfx::UniformHandle handle, float x, float y, float z)
{
    float data[4] = {x, y, z, 0.0f};
    bgfx::setUniform(handle, data);
}

void Shader::setVec4(const bgfx::UniformHandle handle, float x, float y, float z, float w)
{
    float data[4] = {x, y, z, w};
    bgfx::setUniform(handle, data);
}

void Shader::setFloat(const bgfx::UniformHandle handle, float value)
{
    float data[4] = {value, 0.0f, 0.0f, 0.0f};
    bgfx::setUniform(handle, data);
}

void Shader::setTexture(const bgfx::UniformHandle handle, uint8_t stage, bgfx::TextureHandle texture)
{
    bgfx::setTexture(stage, handle, texture);
}

ShaderManager* ShaderManager::Get()
{
    if (!s_instance)
    {
        s_instance = new ShaderManager();
    }
    return s_instance;
}

void ShaderManager::shutdown()
{
    // Clear managed shaders (unique_ptr destructors will handle cleanup)
    if (s_instance)
    {
        s_instance->m_shaders.clear();
        delete s_instance;
        s_instance = nullptr;
    }
}

Shader* ShaderManager::loadShader(const std::string& name,
                                const std::string& vsPath,
                                const std::string& fsPath)
{
    auto it = m_shaders.find(name);
    if (it != m_shaders.end())
    {
        return it->second.get();
    }

    auto shader = std::make_unique<Shader>();
    if (!shader->load(vsPath, fsPath))
    {
        return nullptr;
    }

    Shader* ptr = shader.get();
    m_shaders[name] = std::move(shader);
    return ptr;
}

Shader* ShaderManager::loadComputeShader(const std::string& name, const std::string& csPath)
{
    auto it = m_shaders.find(name);
    if (it != m_shaders.end())
    {
        return it->second.get();
    }

    auto shader = std::make_unique<Shader>();
    if (!shader->loadCompute(csPath))
    {
        return nullptr;
    }

    Shader* ptr = shader.get();
    m_shaders[name] = std::move(shader);
    return ptr;
}

Shader* ShaderManager::getShader(const std::string& name)
{
    auto it = m_shaders.find(name);
    if (it != m_shaders.end())
    {
        return it->second.get();
    }
    return nullptr;
}

void ShaderManager::reloadAll()
{
    for (auto& pair : m_shaders)
    {
        if (pair.second->isCompute())
        {
            // Reload compute shader
            std::string cs = pair.second->getCSPath();
            pair.second->loadCompute(cs);
        }
        else
        {
            // Reload graphics shader
            std::string vs = pair.second->getVSPath();
            std::string fs = pair.second->getFSPath();
            pair.second->load(vs, fs);
        }
    }
}