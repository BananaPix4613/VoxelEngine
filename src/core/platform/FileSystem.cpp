#include "FileSystem.h"
#include "Platform.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unordered_map>
#include <regex>

#ifdef VOXEL_PLATFORM_WINDOWS
#include <Windows.h>
#include <commdlg.h>
#include <ShlObj.h>
#include <shellapi.h>
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#elif defined(VOXEL_PLATFORM_MACOS)
#include <sys/stat.h>
#include <direct.h>
#include <unistd.h>
#elif defined(VOXEL_PLATFORM_LINUX)
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/inotify.h>
#endif

namespace VoxelEngine
{

	// Platform-agnostic File implementation
	class StandardFile : public File
	{
	private:
		std::fstream m_stream;
		size_t m_size;

	public:
		StandardFile(const std::string& path, FileMode mode)
		{
			std::ios::openmode openMode = {};

			switch (mode)
			{
				case FileMode::Read:
					openMode = std::ios::in | std::ios::binary;
					break;
				case FileMode::Write:
					openMode = std::ios::out | std::ios::binary | std::ios::trunc;
					break;
				case FileMode::ReadWrite:
					openMode = std::ios::in | std::ios::out | std::ios::binary;
					break;
				case FileMode::Append:
					openMode = std::ios::out | std::ios::binary | std::ios::app;
					break;
			}

			m_stream.open(path, openMode);
			if (m_stream.is_open())
			{
				// Calculate file size
				m_stream.seekg(0, std::ios::end);
				m_size = static_cast<size_t>(m_stream.tellg());
				m_stream.seekg(0, std::ios::beg);
			}
			else
			{
				m_size = 0;
			}
		}

		bool IsValid() const
		{
			return m_stream.is_open();
		}

		size_t Read(void* buffer, size_t size) override
		{
			if (!m_stream.is_open()) return 0;
			m_stream.read(static_cast<char*>(buffer), size);
			return static_cast<size_t>(m_stream.gcount());
		}

		size_t Write(const void* buffer, size_t size) override
		{
			if (!m_stream.is_open()) return 0;
			auto pos = m_stream.tellp();
			m_stream.write(static_cast<const char*>(buffer), size);
			return m_stream.good() ? size : 0;
		}

		bool ReadLine(std::string& line) override
		{
			if (!m_stream.is_open()) return false;
			if (std::getline(m_stream, line))
			{
				return true;
			}
			return false;
		}

		void Seek(int64_t offset, FileSeek from) override
		{
			if (!m_stream.is_open()) return;

			std::ios::seekdir dir;
			switch (from)
			{
				case FileSeek::Begin: dir = std::ios::beg; break;
				case FileSeek::Current: dir = std::ios::cur; break;
				case FileSeek::End: dir = std::ios::end; break;
			}

			m_stream.seekg(offset, dir);
			m_stream.seekp(offset, dir);
		}

		size_t Tell() const override
		{
			if (!m_stream.is_open()) return 0;
			return static_cast<size_t>(const_cast<std::fstream&>(m_stream).tellg());
		}

		size_t GetSize() const override
		{
			return m_size;
		}

		bool IsEOF() const override
		{
			return !m_stream.is_open() || m_stream.eof();
		}

		void Flush() override
		{
			if (m_stream.is_open()) m_stream.flush();
		}
	};

	// File convenience methods implementation
	std::vector<uint8_t> File::ReadAll()
	{
		std::vector<uint8_t> data(GetSize());
		Seek(0, FileSeek::Begin);
		Read(data.data(), data.size());
		return data;
	}

	std::string File::ReadAllText()
	{
		auto data = ReadAll();
		return std::string(data.begin(), data.end());
	}

	void File::WriteText(const std::string& text)
	{
		Write(text.data(), text.size());
	}

	// FileSystem implementation class
	class FileSystem::Impl
	{
	public:
		struct FileWatcher
		{
			std::string path;
			FileWatchCallback callback;
			bool isDirectory;
			bool recursive;
			std::chrono::system_clock::time_point lastModified;

#ifdef VOXEL_PLATFORM_WINDOWS
			HANDLE handle = INVALID_HANDLE_VALUE;
			OVERLAPPED overlapped = {};
			char buffer[1024];
#elif defined(VOXEL_PLATFORM_LINUX)
			int watchDescriptor = -1;
#endif
		};

		std::string m_baseDirectory;
		std::vector<VFSMount> m_mounts;
		std::unordered_map<std::string, FileWatcher> m_watchers;

#ifdef VOXEL_PLATFORM_LINUX
		int m_inotifyFd = -1;
#endif

		Impl() = default;
		~Impl() = default;

		void Initialize(const std::string& baseDirectory)
		{
			m_baseDirectory = std::filesystem::absolute(baseDirectory).string();

#ifdef VOXEL_PLATFORM_LINUX
			m_inotifyFd = inotify_init1(IN_NONBLOCK);
#endif
		}

		void Shutdown()
		{
			// Clean up file watchers
			for (auto& [path, watcher] : m_watchers)
			{
#ifdef VOXEL_PLATFORM_WINDOWS
				if (watcher.handle != INVALID_HANDLE_VALUE)
				{
					CloseHandle(watcher.handle);
				}
#elif defined(VOXEL_PLATFORM_LINUX)
				if (watcher.watchDescriptor != -1)
				{
					inotify_rm_watch(m_inotifyFd, watcher.watchDescriptor);
				}
#endif
			}
			m_watchers.clear();

#ifdef VOXEL_PLATFORM_LINUX
			if (m_inotifyFd != -1)
			{
				close(m_inotifyFd);
				m_inotifyFd = -1;
			}
#endif
		}

		std::string ResolvePath(const std::string& virtualPath) const
		{
			// Try to resolve through VFS mounts first
			for (const auto& mount : m_mounts)
			{
				if (virtualPath.find(mount.virtualPath) == 0)
				{
					std::string relativePath = virtualPath.substr(mount.virtualPath.length());
					if (relativePath.empty() || relativePath[0] == '/' || relativePath[0] == '\\')
					{
						if (!relativePath.empty()) relativePath = relativePath.substr(1);
						return mount.physicalPath + "/" + relativePath;
					}
				}
			}

			// If not found in VFS, treat as relative to base directory
			if (std::filesystem::path(virtualPath).is_absolute())
			{
				return virtualPath;
			}
			return m_baseDirectory + "/" + virtualPath;
		}

		// Platform-specific implementations

#ifdef VOXEL_PLATFORM_WINDOWS
		std::optional<std::string> OpenFileDialog(const std::string& title, const std::vector<std::string>& filters, const std::string& defaultPath)
		{
			OPENFILENAMEA ofn = {};
			char szFile[260] = {};

			// Build filter string
			std::string filterStr;
			if (filters.empty())
			{
				filterStr = "All Files\0*.*\0";
			}
			else
			{
				for (const auto& filter : filters)
				{
					filterStr += filter + "\0*." + filter + "\0";
				}
			}
			filterStr += "\0";

			ofn.lStructSize = sizeof(ofn);
			ofn.lpstrFile = szFile;
			ofn.nMaxFile = sizeof(szFile);
			ofn.lpstrFilter = filterStr.c_str();
			ofn.nFilterIndex = 1;
			ofn.lpstrFileTitle = nullptr;
			ofn.nMaxFileTitle = 0;
			ofn.lpstrInitialDir = defaultPath.empty() ? nullptr : defaultPath.c_str();
			ofn.lpstrTitle = title.c_str();
			ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;

			if (GetOpenFileNameA(&ofn))
			{
				return std::string(szFile);
			}
			return std::nullopt;
		}

		std::optional<std::string> SaveFileDialog(const std::string& title, const std::vector<std::string>& filters, const std::string& defaultPath)
		{
			OPENFILENAMEA ofn = {};
			char szFile[260] = {};

			std::string filterStr;
			if (filters.empty())
			{
				filterStr = "All Files\0*.*\0";
			}
			else
			{
				for (const auto& filter : filters)
				{
					filterStr += filter + "\0*." + filter + "\0";
				}
			}
			filterStr += "\0";

			ofn.lStructSize = sizeof(ofn);
			ofn.lpstrFile = szFile;
			ofn.nMaxFile = sizeof(szFile);
			ofn.lpstrFilter = filterStr.c_str();
			ofn.nFilterIndex = 1;
			ofn.lpstrFileTitle = nullptr;
			ofn.nMaxFileTitle = 0;
			ofn.lpstrInitialDir = defaultPath.empty() ? nullptr : defaultPath.c_str();
			ofn.lpstrTitle = title.c_str();
			ofn.Flags = OFN_OVERWRITEPROMPT;

			if (GetSaveFileNameA(&ofn))
			{
				return std::string(szFile);
			}
			return std::nullopt;
		}

		std::optional<std::string> SelectFolderDialog(const std::string& title, const std::string& defaultPath)
		{
			BROWSEINFOA bi = {};
			bi.lpszTitle = title.c_str();
			bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

			LPITEMIDLIST pidl = SHBrowseForFolderA(&bi);
			if (pidl)
			{
				char path[MAX_PATH];
				if (SHGetPathFromIDListA(pidl, path))
				{
					CoTaskMemFree(pidl);
					return std::string(path);
				}
				CoTaskMemFree(pidl);
			}
			return std::nullopt;
		}

		std::string GetUserDirectory() const
		{
			char path[MAX_PATH];
			if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_PROFILE, nullptr, 0, path)))
			{
				return std::string(path);
			}
			return "";
		}

		std::string GetTempDirectory() const
		{
			char path[MAX_PATH];
			DWORD result = GetTempPathA(MAX_PATH, path);
			if (result > 0 && result < MAX_PATH)
			{
				return std::string(path);
			}
			return "";
		}

#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)

		// Minimal implementations for macOS and Linux
		std::optional<std::string> OpenFileDialog(const std::string& title, const std::vector<std::string>& filters, const std::string& defaultPath)
		{
			// TODO: Implement using native dialogs (NSOpenPanel for macOS, GTK for Linux)
			std::cout << "File dialog not implemented on this platform. Title: " << title << std::endl;
			return std::nullopt;
		}

		std::optional<std::string> SaveFileDialog(const std::string& title, const std::vector<std::string>& filters, const std::string& defaultPath)
		{
			// TODO: Implement using native dialogs
			std::cout << "Save dialog not implemented on this platform. Title: " << title << std::endl;
			return std::nullopt;
		}

		std::optional<std::string> SelectFolderDialog(const std::string& title, const std::string& defaultPath)
		{
			// TODO: Implement using native dialogs
			std::cout << "Folder dialog not implemented on this platform. Title: " << title << std::endl;
			return std::nullopt;
		}

		std::string GetUserDirectory() const
		{
			const char* home = getenv("HOME");
			return home ? std::string(home) : "";
		}

		std::string GetTempDirectory() const
		{
			const char* tmpdir = getenv("TMPDIR");
			if (tmpdir) return std::string(tmpdir);

			tmpdir = getenv("TMP");
			if (tmpdir) return std::string(tmpdir);

			return "/tmp";
		}

#endif

		void SetupFileWatcher(const std::string& path, bool isDirectory, bool recursive)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			auto& watcher = m_watchers[path];
			watcher.handle = CreateFileA(
				path.c_str(),
				FILE_LIST_DIRECTORY,
				FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
				nullptr,
				OPEN_EXISTING,
				FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
				nullptr
			);
#elif defined(VOXEL_PLATFORM_LINUX)
			if (m_inotifyFd != -1)
			{
				auto& watcher = m_watchers[path];
				uint32_t mask = IN_MODIFY | IN_CREATE | IN_DELETE | IN_MOVE;
				watcher.watchDescriptor = inotify_add_watch(m_inotifyFd, path.c_str(), mask);
			}
#endif
		}

		void PollFileWatchers()
		{
			// Simple polling implementation for cross-platform compatibility
			for (auto& [path, watcher] : m_watchers)
			{
				try
				{
					auto currentTime = std::filesystem::last_write_time(path);
					auto timeT = std::chrono::system_clock::from_time_t(
						std::chrono::duration_cast<std::chrono::seconds>(currentTime.time_since_epoch()).count()
					);

					if (timeT > watcher.lastModified)
					{
						watcher.lastModified = timeT;
						if (watcher.callback)
						{
							watcher.callback(path);
						}
					}
				}
				catch (const std::filesystem::filesystem_error&)
				{
					// File might have been deleted, ingore error
				}
			}

#ifdef VOXEL_PLATFORM_LINUX
			// Also check inotify events if available
			if (m_inotifyFd != -1)
			{
				char buffer[1024];
				ssize_t length = read(m_inotifyFd, buffer, sizeof(buffer));
				if (length > 0)
				{
					// Process inotify events
					size_t i = 0;
					while (i < length)
					{
						struct inotify_event* event = (struct inotify_event*)&buffer[i];

						// Find corresponding watcher and trigger callback
						for (auto& [path, watcher] : m_watchers)
						{
							if (watcher.watchDescriptor == event->wd && watcher.callback)
							{
								watcher.callback(path + "/" + event->name);
								break;
							}
						}

						i += sizeof(struct inotify_event) + event->len;
					}
				}
			}
#endif
		}
	};

	// FileSystem singleton implementation
	FileSystem& FileSystem::Get()
	{
		static FileSystem instance;
		return instance;
	}

	void FileSystem::Initialize(const std::string& baseDirectory)
	{
		if (!m_impl)
		{
			m_impl = std::make_unique<Impl>();
		}
		m_impl->Initialize(baseDirectory);
	}

	void FileSystem::Shutdown()
	{
		if (m_impl)
		{
			m_impl->Shutdown();
		}
	}

	// VFS operations
	void FileSystem::Mount(const std::string& virtualPath, const std::string& physicalPath, bool writable, int priority)
	{
		if (!m_impl) return;

		VFSMount mount;
		mount.virtualPath = virtualPath;
		mount.physicalPath = std::filesystem::absolute(physicalPath).string();
		mount.writable = writable;
		mount.priority = priority;

		// Insert in priority order (higher priority first)
		auto it = std::find_if(m_impl->m_mounts.begin(), m_impl->m_mounts.end(),
							   [priority](const VFSMount& m) { return m.priority < priority; });
		m_impl->m_mounts.insert(it, mount);
	}

	void FileSystem::MountArchive(const std::string& virtualPath, const std::string& archivePath, int priority)
	{
		// TODO: Implement archive mounting (ZIP, etc.)
		std::cout << "Archive mounting not yet implemented: " << virtualPath << " -> " << archivePath << std::endl;
	}

	void FileSystem::Unmount(const std::string& virtualPath)
	{
		if (!m_impl) return;

		m_impl->m_mounts.erase(
			std::remove_if(m_impl->m_mounts.begin(), m_impl->m_mounts.end(),
						   [&virtualPath](const VFSMount& m) { return m.virtualPath == virtualPath; }),
			m_impl->m_mounts.end()
		);
	}

	std::vector<VFSMount> FileSystem::GetMounts() const
	{
		return m_impl ? m_impl->m_mounts : std::vector<VFSMount>{};
	}

	// File operations
	FilePtr FileSystem::OpenFile(const std::string& path, FileMode mode)
	{
		if (!m_impl) return nullptr;

		std::string resolvedPath = m_impl->ResolvePath(path);
		auto file = std::make_shared<StandardFile>(resolvedPath, mode);

		if (static_cast<StandardFile*>(file.get())->IsValid())
		{
			return file;
		}
		return nullptr;
	}

	bool FileSystem::FileExists(const std::string& path) const
	{
		if (!m_impl) return false;
		std::string resolvedPath = m_impl->ResolvePath(path);
		return std::filesystem::exists(resolvedPath) && std::filesystem::is_regular_file(resolvedPath);
	}

	bool FileSystem::DirectoryExists(const std::string& path) const
	{
		if (!m_impl) return false;
		std::string resolvedPath = m_impl->ResolvePath(path);
		return std::filesystem::exists(resolvedPath) && std::filesystem::is_directory(resolvedPath);
	}

	size_t FileSystem::GetFileSize(const std::string& path) const
	{
		if (!m_impl) return 0;
		std::string resolvedPath = m_impl->ResolvePath(path);
		try
		{
			return std::filesystem::file_size(resolvedPath);
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return 0;
		}
	}

	std::chrono::system_clock::time_point FileSystem::GetFileModifiedTime(const std::string& path) const
	{
		if (!m_impl) return {};
		std::string resolvedPath = m_impl->ResolvePath(path);
		try
		{
			auto ftime = std::filesystem::last_write_time(resolvedPath);
			return std::chrono::system_clock::from_time_t(
				std::chrono::duration_cast<std::chrono::seconds>(ftime.time_since_epoch()).count()
			);
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return {};
		}
	}

	// Convenience I/O
	std::optional<std::vector<uint8_t>> FileSystem::ReadFile(const std::string& path)
	{
		auto file = OpenFile(path, FileMode::Read);
		if (file)
		{
			return file->ReadAll();
		}
		return std::nullopt;
	}

	std::optional<std::string> FileSystem::ReadTextFile(const std::string& path)
	{
		auto file = OpenFile(path, FileMode::Read);
		if (file)
		{
			return file->ReadAllText();
		}
		return std::nullopt;
	}

	bool FileSystem::WriteFile(const std::string& path, const void* data, size_t size)
	{
		auto file = OpenFile(path, FileMode::Write);
		if (file)
		{
			return file->Write(data, size) == size;
		}
		return false;
	}

	bool FileSystem::WriteTextFile(const std::string& path, const std::string& content)
	{
		return WriteFile(path, content.data(), content.size());
	}

	// Directory operations
	bool FileSystem::EngineCreateDirectory(const std::string& path)
	{
		if (!m_impl) return false;
		std::string resolvedPath = m_impl->ResolvePath(path);
		try
		{
			return std::filesystem::create_directories(resolvedPath);
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return false;
		}
	}

	bool FileSystem::EngineDeleteFile(const std::string& path)
	{
		if (!m_impl) return false;
		std::string resolvedPath = m_impl->ResolvePath(path);
		try
		{
			return std::filesystem::remove(resolvedPath);
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return false;
		}
	}

	bool FileSystem::EngineDeleteDirectory(const std::string& path, bool recursive)
	{
		if (!m_impl) return false;
		std::string resolvedPath = m_impl->ResolvePath(path);
		try
		{
			if (recursive)
			{
				return std::filesystem::remove_all(resolvedPath) > 0;
			}
			else
			{
				return std::filesystem::remove(resolvedPath);
			}
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return false;
		}
	}

	bool FileSystem::EngineCopyFile(const std::string& source, const std::string& dest)
	{
		if (!m_impl) return false;
		std::string resolvedSource = m_impl->ResolvePath(source);
		std::string resolvedDest = m_impl->ResolvePath(dest);
		try
		{
			std::filesystem::copy_file(resolvedSource, resolvedDest, std::filesystem::copy_options::overwrite_existing);
			return true;
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return false;
		}
	}

	bool FileSystem::EngineMoveFile(const std::string& source, const std::string& dest)
	{
		if (!m_impl) return false;
		std::string resolvedSource = m_impl->ResolvePath(source);
		std::string resolvedDest = m_impl->ResolvePath(dest);
		try
		{
			std::filesystem::rename(resolvedSource, resolvedDest);
			return true;
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return false;
		}
	}

	// Directory listing
	std::vector<std::string> FileSystem::ListFiles(const std::string& directory, bool recursive)
	{
		std::vector<std::string> files;
		if (!m_impl) return files;

		std::string resolvedPath = m_impl->ResolvePath(directory);
		try
		{
			if (recursive)
			{
				for (const auto& entry : std::filesystem::recursive_directory_iterator(resolvedPath))
				{
					if (entry.is_regular_file())
					{
						files.push_back(entry.path().string());
					}
				}
			}
			else
			{
				for (const auto& entry : std::filesystem::directory_iterator(resolvedPath))
				{
					if (entry.is_regular_file())
					{
						files.push_back(entry.path().string());
					}
				}
			}
		}
		catch (const std::filesystem::filesystem_error&)
		{
			// Directory doesn't exist or access denied
		}

		return files;
	}

	std::vector<std::string> FileSystem::ListDirectories(const std::string& directory)
	{
		std::vector<std::string> directories;
		if (!m_impl) return directories;

		std::string resolvedPath = m_impl->ResolvePath(directory);
		try
		{
			for (const auto& entry : std::filesystem::directory_iterator(resolvedPath))
			{
				if (entry.is_directory())
				{
					directories.push_back(entry.path().string());
				}
			}
		}
		catch (const std::filesystem::filesystem_error&)
		{
			// Directory doesn't exist or access denied
		}

		return directories;
	}

	std::vector<std::string> FileSystem::FindFiles(const std::string& directory, const std::string& pattern, bool recursive)
	{
		std::vector<std::string> matches;
		if (!m_impl) return matches;

		std::string resolvedPath = m_impl->ResolvePath(directory);
		std::regex regexPattern(pattern);

		try
		{
			if (recursive)
			{
				for (const auto& entry : std::filesystem::recursive_directory_iterator(resolvedPath))
				{
					if (entry.is_regular_file())
					{
						std::string filename = entry.path().filename().string();
						if (std::regex_match(filename, regexPattern))
						{
							matches.push_back(entry.path().string());
						}
					}
				}
			}
			else
			{
				for (const auto& entry : std::filesystem::directory_iterator(resolvedPath))
				{
					if (entry.is_regular_file())
					{
						std::string filename = entry.path().filename().string();
						if (std::regex_match(filename, regexPattern))
						{
							matches.push_back(entry.path().string());
						}
					}
				}
			}
		}
		catch (const std::filesystem::filesystem_error&)
		{
			// Directory doesn't exist or access denied
		}

		return matches;
	}

	// Path utilities
	std::string FileSystem::GetAbsolutePath(const std::string& path) const
	{
		if (!m_impl) return path;
		return std::filesystem::absolute(m_impl->ResolvePath(path)).string();
	}

	std::string FileSystem::GetRelativePath(const std::string& path, const std::string& base) const
	{
		try
		{
			return std::filesystem::relative(path, base).string();
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return path;
		}
	}

	std::string FileSystem::GetDirectory(const std::string& path) const
	{
		return std::filesystem::path(path).parent_path().string();
	}

	std::string FileSystem::GetFilename(const std::string& path) const
	{
		return std::filesystem::path(path).filename().string();
	}

	std::string FileSystem::GetExtension(const std::string& path) const
	{
		auto ext = std::filesystem::path(path).extension().string();
		if (!ext.empty() && ext[0] == '.')
		{
			return ext.substr(1);
		}
		return ext;
	}

	std::string FileSystem::GetStem(const std::string& path) const
	{
		return std::filesystem::path(path).stem().string();
	}

	std::string FileSystem::JoinPaths(const std::string& a, const std::string& b) const
	{
		return (std::filesystem::path(a) / b).string();
	}

	std::string FileSystem::NormalizePath(const std::string& path) const
	{
		return std::filesystem::path(path).lexically_normal().string();
	}

	// Special directories
	std::string FileSystem::GetBaseDirectory() const
	{
		return m_impl ? m_impl->m_baseDirectory : "";
	}

	std::string FileSystem::GetUserDirectory() const
	{
		return m_impl ? m_impl->GetUserDirectory() : "";
	}

	std::string FileSystem::GetSaveDirectory() const
	{
		if (!m_impl) return "";
		return JoinPaths(GetUserDirectory(), "VoxelEngine/Save");
	}

	std::string FileSystem::GetTempDirectory() const
	{
		return m_impl ? m_impl->GetTempDirectory() : "";
	}

	std::string FileSystem::GetModsDirectory() const
	{
		if (!m_impl) return "";
		return JoinPaths(GetBaseDirectory(), "Mods");
	}

	// File watching
	void FileSystem::WatchFile(const std::string& path, FileWatchCallback callback)
	{
		if (!m_impl) return;

		std::string resolvedPath = m_impl->ResolvePath(path);
		auto& watcher = m_impl->m_watchers[resolvedPath];
		watcher.path = resolvedPath;
		watcher.callback = callback;
		watcher.isDirectory = false;
		watcher.recursive = false;
		watcher.lastModified = GetFileModifiedTime(path);

		m_impl->SetupFileWatcher(resolvedPath, false, false);
	}

	void FileSystem::WatchDirectory(const std::string& path, FileWatchCallback callback, bool recursive)
	{
		if (!m_impl) return;

		std::string resolvedPath = m_impl->ResolvePath(path);
		auto& watcher = m_impl->m_watchers[resolvedPath];
		watcher.path = resolvedPath;
		watcher.callback = callback;
		watcher.isDirectory = true;
		watcher.recursive = recursive;
		watcher.lastModified = std::chrono::system_clock::now();

		m_impl->SetupFileWatcher(resolvedPath, true, recursive);
	}

	void FileSystem::UnwatchFile(const std::string& path)
	{
		if (!m_impl) return;

		std::string resolvedPath = m_impl->ResolvePath(path);
		auto it = m_impl->m_watchers.find(resolvedPath);
		if (it != m_impl->m_watchers.end())
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			if (it->second.handle != INVALID_HANDLE_VALUE)
			{
				CloseHandle(it->second.handle);
			}
#elif defined(VOXEL_PLATFORM_LINUX)
			if (it->second.watchDescriptor != -1 && m_impl->m_inotifyFd != -1)
			{
				inotify_rm_watch(m_impl->m_inotifyFd, it->second.watchDescriptor);
			}
#endif
			m_impl->m_watchers.erase(it);
		}
	}

	void FileSystem::UnwatchDirectory(const std::string& path)
	{
		UnwatchFile(path); // Same implementation
	}

	void FileSystem::PollFileWatchers()
	{
		if (m_impl)
		{
			m_impl->PollFileWatchers();
		}
	}

	// Platform file dialogs
	std::optional<std::string> FileSystem::OpenFileDialog(const std::string& title, const std::vector<std::string>& filters, const std::string& defaultPath)
	{
		return m_impl ? m_impl->OpenFileDialog(title, filters, defaultPath) : std::nullopt;
	}

	std::optional<std::string> FileSystem::SaveFileDialog(const std::string& title, const std::vector<std::string>& filters, const std::string& defaultPath)
	{
		return m_impl ? m_impl->SaveFileDialog(title, filters, defaultPath) : std::nullopt;
	}

	std::optional<std::string> FileSystem::SelectFolderDialog(const std::string& title, const std::string& defaultPath)
	{
		return m_impl ? m_impl->SelectFolderDialog(title, defaultPath) : std::nullopt;
	}

} // namespace VoxelEngine