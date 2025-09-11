#pragma once
#include <string>
#include <memory>
#include <vector>

namespace VoxelEngine
{

	// Platform detection macros
#ifdef _WIN32
#define VOXEL_PLATFORM_WINDOWS
#elif __APPLE__
#define VOXEL_PLATFORM_MACOS
#elif __linux__
#define VOXEL_PLATFORM_LINUX
#else
#error "Unsupported platform"
#endif

	enum class PlatformType
	{
		Windows,
		MacOS,
		Linux
	};

	class Platform
	{
	public:
		static Platform& Get();

		void Initialize();
		void Shutdown();

		// Platform info
		PlatformType GetType() const;
		std::string GetName() const;
		std::string GetVersion() const;

		// System info
		int GetCPUCount() const;
		size_t GetSystemMemory() const;
		size_t GetAvailableMemory() const;
		std::string GetCPUName() const;
		std::string GetGPUName() const;

		// Display info
		struct DisplayInfo
		{
			int width;
			int height;
			int refreshRate;
			float dpiScale;
			std::string name;
		};
		std::vector<DisplayInfo> GetDisplays() const;
		int GetPrimaryDisplayIndex() const;

		// System operations
		void ShowMessageBox(const std::string& title, const std::string& message, bool error = false);
		void OpenURL(const std::string& url);
		void SetClipboardText(const std::string& text);
		std::string GetClipboardText() const;

		// Process control
		void SetThreadName(const std::string& name);
		void SetProcessPriority(bool high);

	private:
		Platform() = default;
		~Platform() = default;

		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

} // namespace VoxelEngine