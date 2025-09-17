#pragma once
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <chrono>
#include <optional>

namespace VoxelEngine
{

	enum class FileMode
	{
		Read,
		Write,
		ReadWrite,
		Append
	};

	enum class FileSeek
	{
		Begin,
		Current,
		End
	};

	// File handle for low-level operations
	class File
	{
	public:
		virtual ~File() = default;

		virtual size_t Read(void* buffer, size_t size) = 0;
		virtual size_t Write(const void* buffer, size_t size) = 0;
		virtual bool ReadLine(std::string& line) = 0;
		virtual void Seek(int64_t offset, FileSeek from) = 0;
		virtual size_t Tell() const = 0;
		virtual size_t GetSize() const = 0;
		virtual bool IsEOF() const = 0;
		virtual void Flush() = 0;

		// Convenience methods
		std::vector<uint8_t> ReadAll();
		std::string ReadAllText();
		void WriteText(const std::string& text);
	};

	using FilePtr = std::shared_ptr<File>;

	// Virtual file system paths
	struct VFSMount
	{
		std::string virtualPath;  // e.g., "/assets"
		std::string physicalPath; // e.g., "C:/GameProject/assets"
		bool writable = false;
		int priority = 0; // Higher priority shadows lower
	};

	class FileSystem
	{
	public:
		using FileWatchCallback = std::function<void(const std::string& path)>;

		static FileSystem& Get();

		// Initialization
		void Initialize(const std::string& baseDirectory);
		void Shutdown();

		// Virtual file system
		void Mount(const std::string& virtualPath, const std::string& physicalPath, bool writable = false, int priority = 0);
		void MountArchive(const std::string& virtualPath, const std::string& archivePath, int priority = 0);
		void Unmount(const std::string& virtualPath);
		std::vector<VFSMount> GetMounts() const;

		// File operations
		FilePtr OpenFile(const std::string& path, FileMode mode);
		bool FileExists(const std::string& path) const;
		bool DirectoryExists(const std::string& path) const;
		size_t GetFileSize(const std::string& path) const;
		std::chrono::system_clock::time_point GetFileModifiedTime(const std::string& path) const;

		// Convenience file I/O
		std::optional<std::vector<uint8_t>> ReadFile(const std::string& path);
		std::optional<std::string> ReadTextFile(const std::string& path);
		bool WriteFile(const std::string& path, const void* data, size_t size);
		bool WriteTextFile(const std::string& path, const std::string& content);

		// Directory operations
		bool EngineCreateDirectory(const std::string& path);
		bool EngineDeleteFile(const std::string& path);
		bool EngineDeleteDirectory(const std::string& path, bool recursive = false);
		bool EngineCopyFile(const std::string& source, const std::string& dest);
		bool EngineMoveFile(const std::string& source, const std::string& dest);

		// Directory listing
		std::vector<std::string> ListFiles(const std::string& directory, bool recursive = false);
		std::vector<std::string> ListDirectories(const std::string& directory);
		std::vector<std::string> FindFiles(const std::string& directory, const std::string& pattern, bool recursive = true);
		
		// Path utilities
		std::string GetAbsolutePath(const std::string& path) const;
		std::string GetRelativePath(const std::string& path, const std::string& base) const;
		std::string GetDirectory(const std::string& path) const;
		std::string GetFilename(const std::string& path) const;
		std::string GetExtension(const std::string& path) const;
		std::string GetStem(const std::string& path) const; // Filename without extension
		std::string JoinPaths(const std::string& a, const std::string& b) const;
		std::string NormalizePath(const std::string& path) const;

		// Special directories
		std::string GetBaseDirectory() const;
		std::string GetUserDirectory() const;
		std::string GetSaveDirectory() const;
		std::string GetTempDirectory() const;
		std::string GetModsDirectory() const;

		// File watching (for hot-reload)
		void WatchFile(const std::string& path, FileWatchCallback callback);
		void WatchDirectory(const std::string& path, FileWatchCallback callback, bool recursive = true);
		void UnwatchFile(const std::string& path);
		void UnwatchDirectory(const std::string& path);
		void PollFileWatchers(); // Call periodically to check for changes

		// Platform file dialogs
		std::optional<std::string> OpenFileDialog(
			const std::string& title,
			const std::vector<std::string>& filters = {},
			const std::string& defaultPath = ""
		);

		std::optional<std::string> SaveFileDialog(
			const std::string& title,
			const std::vector<std::string>& filters = {},
			const std::string& defaultPath = ""
		);

		std::optional<std::string> SelectFolderDialog(
			const std::string& title,
			const std::string& defaultPath = ""
		);

	private:
		FileSystem() = default;
		~FileSystem() = default;

		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

} // namespace VoxelEngine