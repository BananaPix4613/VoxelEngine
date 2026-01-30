#pragma once
#include <bgfx/bgfx.h>
#include <string>
#include <unordered_map>
#include <memory>

class Shader
{
private:
    bgfx::ProgramHandle m_program = BGFX_INVALID_HANDLE;
    std::string m_vsPath;
    std::string m_fsPath;
    std::string m_csPath;
    bool m_isCompute = false;

public:
    Shader() = default;
    ~Shader();

    // Load and compile graphics shader (VS + FS)
    bool load(const std::string& vsPath, const std::string& fsPath);

    // Load and compile compute shader
    bool loadCompute(const std::string& csPath);

    // Use this shader for rendering
    void bind() const;

    // Uniform management
    void setMat4(const bgfx::UniformHandle handle, const float* matrix);
    void setVec3(const bgfx::UniformHandle handle, float x, float y, float z);
    void setVec4(const bgfx::UniformHandle handle, float x, float y, float z, float w);
    void setFloat(const bgfx::UniformHandle handle, float value);
    void setTexture(const bgfx::UniformHandle handle, uint8_t stage, bgfx::TextureHandle texture);

    // Get the program handle
    bgfx::ProgramHandle getProgram() const { return m_program; }
    bool isValid() const { return bgfx::isValid(m_program); }
    bool isCompute() const { return m_isCompute; }

    // Get the source paths
    std::string getVSPath() const { return m_vsPath; }
    std::string getFSPath() const { return m_fsPath; }
    std::string getCSPath() const { return m_csPath; }

private:
    bgfx::ShaderHandle loadShader(const std::string& path);
    bgfx::UniformInfo& getUniformInfo(const bgfx::UniformHandle handle, bgfx::UniformType::Enum type);
};

// Shader manager for caching and managing multiple shaders
class ShaderManager
{
private:
    std::unordered_map<std::string, std::unique_ptr<Shader>> m_shaders;
    static ShaderManager* s_instance;

public:
    static ShaderManager* Get();
    static void shutdown();

    // Load graphics shader (VS + FS)
    Shader* loadShader(const std::string& name,
                    const std::string& vsPath,
                    const std::string& fsPath);

    // Load compute shader
    Shader* loadComputeShader(const std::string& name,
                              const std::string& csPath);

    Shader* getShader(const std::string& name);

    void reloadAll();

private:
    ShaderManager() = default;
    ~ShaderManager() = default;
};