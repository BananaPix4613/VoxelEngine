#pragma once
#include <bgfx/bgfx.h>
#include <string>
#include <unordered_map>
#include <memory>

class Shader {
private:
    bgfx::ProgramHandle m_program = BGFX_INVALID_HANDLE;
    std::string m_vsPath;
    std::string m_fsPath;

public:
    Shader() = default;
    ~Shader();

    // Load and compile shader
    bool load(const std::string& vsPath, const std::string& fsPath);

    // Use this shader for rendering
    void bind() const;

    // Uniform management
    void setMat4(const bgfx::UniformHandle handle, const float* matrix);
    void setVec3(const bgfx::UniformHandle handle, float x, float y, float z);
    void setVec4(const bgfx::UniformHandle handle, float x, float y, float z, float w);
    void setFloat(const bgfx::UniformHandle handle, float value);
    void setTexture(const bgfx::UniformHandle handle, uint8_t stage, bgfx::TextureHandle texture);

    // Get the program handle
    bgfx::ProgramHandle getHandle() const { return m_program; }
    bool isValid() const { return bgfx::isValid(m_program); }

    // Get the source paths
    std::string getVSPath() const { return m_vsPath; }
    std::string getFSPath() const { return m_fsPath; }

private:
    bgfx::ShaderHandle loadShader(const std::string& path);
    bgfx::UniformInfo& getUniformInfo(const bgfx::UniformHandle handle, bgfx::UniformType::Enum type);
};

// Shader manager for caching and managing multiple shaders
class ShaderManager {
private:
    std::unordered_map<std::string, std::unique_ptr<Shader>> m_shaders;
    static ShaderManager* s_instance;

public:
    static ShaderManager* getInstance();
    static void shutdown();

    Shader* loadShader(const std::string& name,
                    const std::string& vsPath,
                    const std::string& fsPath);

    Shader* getShader(const std::string& name);

    void reloadAll();

private:
    ShaderManager() = default;
    ~ShaderManager() = default;
};