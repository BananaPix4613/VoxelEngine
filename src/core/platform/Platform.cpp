#include "Platform.h"
#include <sstream>
#include <thread>

// Platform-specific includes
#ifdef VOXEL_PLATFORM_WINDOWS
#include <Windows.h>
#include <comdef.h>
#include <WbemIdl.h>
#include <shellapi.h>
#include <Psapi.h>
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#pragma comment(lib, "wbemuuid.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")
#elif defined(VOXEL_PLATFORM_MACOS)
#include <sys/sysctl.h>
#include <mach/mach.h>
#include <CoreFoundation/CoreFoundation.h>
#include <ApplicationServices/ApplicationServices.h>
#include <unistd.h>
#elif defined(VOXEL_PLATFORM_LINUX)
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <unistd.h>
#include <fstream>
#include <cstdlib>
#endif

namespace VoxelEngine
{

	class Platform::Impl
	{
	public:
		void Initialize()
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			// Initialize COM for WMI queries
            CoInitializeEx(0, COINIT_MULTITHREADED);

			// Initialize GLFW
			if (!glfwInit())
			{
				// Handle GLFW initialization failure
				return;
			}

			// Query system information
			QuerySystemInfo();
			QueryDisplayInfo();
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			QuerySystemInfo();
			QueryDisplayInfo();
#endif
		}

		void Shutdown()
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			glfwTerminate();
			CoUninitialize();
#endif
		}

		PlatformType GetType() const
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			return PlatformType::Windows;
#elif defined(VOXEL_PLATFORM_MACOS)
			return PlatformType::MacOS;
#elif defined(VOXEL_PLATFORM_LINUX)
			return PlatformType::Linux;
#endif
		}

		std::string GetName() const
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			return "Windows";
#elif defined(VOXEL_PLATFORM_MACOS)
			return "macOS";
#elif defined(VOXEL_PLATFORM_LINUX)
			return "Linux";
#endif
		}

		std::string GetVersion() const
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			// Use VerifyVersionInfo to detect Windows version
			OSVERSIONINFOEXW osvi = {};
			osvi.dwOSVersionInfoSize = sizeof(osvi);

			// Test for Windows 11 (10.0.22000+)
			osvi.dwMajorVersion = 10;
			osvi.dwMinorVersion = 0;
			osvi.dwBuildNumber = 22000;
			DWORDLONG conditionMask = 0;
			VER_SET_CONDITION(conditionMask, VER_MAJORVERSION, VER_GREATER_EQUAL);
			VER_SET_CONDITION(conditionMask, VER_MINORVERSION, VER_GREATER_EQUAL);
			VER_SET_CONDITION(conditionMask, VER_BUILDNUMBER, VER_GREATER_EQUAL);

			if (VerifyVersionInfoW(&osvi, VER_MAJORVERSION | VER_MINORVERSION | VER_BUILDNUMBER, conditionMask))
			{
				return "10.0.22000+"; // Windows 11
			}

			// Test for Windows 10 (10.0.10240+)
			osvi.dwBuildNumber = 10240;
			if (VerifyVersionInfoW(&osvi, VER_MAJORVERSION | VER_MINORVERSION | VER_BUILDNUMBER, conditionMask))
			{
				return "10.0.10240+"; // Windows 10
			}

			// Test for Windows 8.1 (6.3)
			osvi.dwMajorVersion = 6;
			osvi.dwMinorVersion = 3;
			osvi.dwBuildNumber = 0;
			conditionMask = 0;
			VER_SET_CONDITION(conditionMask, VER_MAJORVERSION, VER_GREATER_EQUAL);
			VER_SET_CONDITION(conditionMask, VER_MINORVERSION, VER_GREATER_EQUAL);

			if (VerifyVersionInfoW(&osvi, VER_MAJORVERSION | VER_MINORVERSION, conditionMask))
			{
				return "6.3+"; // Windows 8.1
			}

			// Test for Windows 8 (6.2)
			osvi.dwMinorVersion = 2;
			if (VerifyVersionInfoW(&osvi, VER_MAJORVERSION | VER_MINORVERSION, conditionMask))
			{
				return "6.2+"; // Windows 8
			}

			// Test for Windows 7 (6.1)
			osvi.dwMinorVersion = 1;
			if (VerifyVersionInfoW(&osvi, VER_MAJORVERSION | VER_MINORVERSION, conditionMask))
			{
				return "6.1+"; // Windows 7
			}

			return "Unknown";
#elif defined(VOXEL_PLATFORM_MACOS)
			// Minimal implementation - could use NSProcessInfo for better version info
			return "Unknown";
#elif defined(VOXEL_PLATFORM_LINUX)
			struct utsname unameData;
			if (uname(&unameData) == 0)
			{
				return std::string(unameData.release);
			}
			return "Unknown";
#endif
		}

		int GetCPUCount() const
		{
			return m_cpuCount;
		}

		size_t GetSystemMemory() const
		{
			return m_systemMemory;
		}

		size_t GetAvailableMemory() const
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			MEMORYSTATUSEX memInfo;
			memInfo.dwLength = sizeof(MEMORYSTATUSEX);
			if (GlobalMemoryStatusEx(&memInfo))
			{
				return static_cast<size_t>(memInfo.ullAvailPhys);
			}
			return 0;
#elif defined(VOXEL_PLATFORM_MACOS)
			vm_size_t page_size;
			vm_statistics64_data_t vm_stat;
			mach_msg_type_number_t host_size = sizeof(vm_stat) / sizeof(natural_t);

			host_page_size(mach_host_self(), &page_size);
			host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm_stat, &host_size);

			return static_cast<size_t>(vm_stat.free_count * page_size);
#elif defined(VOXEL_PLATFORM_LINUX)
			struct sysinfo info;
			if (sysinfo(&info) == 0)
			{
				return static_cast<size_t>(info.freeram * info.mem_unit);
			}
			return 0;
#endif
		}

		std::string GetCPUName() const
		{
			return m_cpuName;
		}

		std::string GetGPUName() const
		{
			return m_gpuName;
		}

		std::vector<Platform::DisplayInfo> GetDisplays() const
		{
			return m_displays;
		}

		int GetPrimaryDisplayIndex() const
		{
			return m_primaryDisplayIndex;
		}

		void ShowMessageBox(const std::string& title, const std::string& message, bool error)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			UINT type = error ? MB_ICONERROR : MB_ICONINFORMATION;
			MessageBoxA(nullptr, message.c_str(), title.c_str(), type | MB_OK);
#elif defined(VOXEL_PLATFORM_MACOS)
			// Minimal implementation - could use NSAlert for proper native dialogs
			std::cout << "[" << title << "] " << message << std::endl;
#elif defined(VOXEL_PLATFORM_LINUX)
			// Minimal implementation - could use zenity or similar for GUI dialogs
			std::cout << "[" << title << "] " << message << std::endl;
#endif
		}

		void OpenURL(const std::string& url)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(VOXEL_PLATFORM_MACOS)
			std::string command = "open " + url;
			system(command.c_str());
#elif defined(VOXEL_PLATFORM_LINUX)
			std::string command = "xdg-open " + url;
			system(command.c_str());
#endif
		}

		void SetClipboardText(const std::string& text)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			if (OpenClipboard(nullptr))
			{
				EmptyClipboard();
				HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, text.length() + 1);
				if (hMem)
				{
					memcpy(GlobalLock(hMem), text.c_str(), text.length() + 1);
					GlobalUnlock(hMem);
					SetClipboardData(CF_TEXT, hMem);
				}
				CloseClipboard();
			}
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			// Minimal implementation - could use pasteboard/X11 clipboard APIs
			// For now, just store locally
			m_clipboardText = text;
#endif
		}

		std::string GetClipboardText() const
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			if (OpenClipboard(nullptr))
			{
				HANDLE hData = GetClipboardData(CF_TEXT);
				if (hData)
				{
					char* pszText = static_cast<char*>(GlobalLock(hData));
					if (pszText)
					{
						std::string result(pszText);
						GlobalUnlock(hData);
						CloseClipboard();
						return result;
					}
				}
				CloseClipboard();
			}
			return "";
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			// Return locally stored clipboard text
			return m_clipboardText;
#endif
		}

		void SetThreadName(const std::string& name)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			// Use SetThreadDescription (Windows 10 version 1607+)
			typedef HRESULT(WINAPI* SetThreadDescriptionFunc)(HANDLE, PCWSTR);
			static SetThreadDescriptionFunc setThreadDescription = nullptr;

			if (!setThreadDescription)
			{
				HMODULE kernel32 = GetModuleHandleW(L"Kernel32.dll");
				if (kernel32)
				{
					setThreadDescription = (SetThreadDescriptionFunc)GetProcAddress(kernel32, "SetThreadDescription");
				}
			}

			if (setThreadDescription)
			{
				std::wstring wname(name.begin(), name.end());
				SetThreadDescription(GetCurrentThread(), wname.c_str());
			}
#elif defined(VOXEL_PLATFORM_MACOS)
			pthread_setname_np(name.c_str());
#elif defined(VOXEL_PLATFORM_LINUX)
			pthread_setname_np(pthread_self(), name.c_str());
#endif
		}

		void SetProcessPriority(bool high)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			DWORD priority = high ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS;
			SetPriorityClass(GetCurrentProcess(), priority);
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			// Minimal implementation - could use setpriority() for more control
			int priority = high ? -10 : 0;
			nice(priority);
#endif
		}

	private:
		void QuerySystemInfo()
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			// CPU Count
			SYSTEM_INFO sysInfo;
			GetSystemInfo(&sysInfo);
			m_cpuCount = static_cast<int>(sysInfo.dwNumberOfProcessors);

			// System Memory
			MEMORYSTATUSEX memInfo;
			memInfo.dwLength = sizeof(MEMORYSTATUSEX);
			if (GlobalMemoryStatusEx(&memInfo))
			{
				m_systemMemory = static_cast<size_t>(memInfo.ullTotalPhys);
			}

			// CPU Name via WMI
			QueryCPUName();

			// GPU Name via WMI
			QueryGPUName();

#elif defined(VOXEL_PLATFORM_MACOS)
			// CPU Count
			m_cpuCount = static_cast<int>(std::thread::hardware_concurrency());

			// System Memory
			int mib[2];
			mib[0] = CTL_HW;
			mib[1] = HW_MEMSIZE;
			uint64_t size = 0;
			size_t len = sizeof(size);
			if (sysctl(mib, 2, &size, &len, nullptr, 0) == 0)
			{
				m_systemMemory = static_cast<size_t>(size);
			}

			// CPU Name - minimal implementation
			m_cpuName = "Apple CPU"; // Could query actual CPU info via sysctl
			m_gpuName = "Apple GPU"; // Could query GPU info via Metal

#elif defined(VOXEL_PLATFORM_LINUX)
			// CPU Count
			m_cpuCount = static_cast<int>(std::thread::hardware_concurrency());

			// System Memory
			struct sysinfo info;
			if (sysinfo(&info) == 0)
			{
				m_systemMemory = static_cast<size_t>(info.totalram * info.mem_unit);
			}

			// CPU Name from /proc/cpuinfo
			std::ifstream cpuinfo("/proc/cpuinfo");
			std::string line;
			while (std::getline(cpuinfo, line))
			{
				if (line.find("model name") != std::string::npos)
				{
					size_t pos = line.find(':');
					if (pos != std::string::npos)
					{
						m_cpuName = line.substr(pos + 2);
						break;
					}
				}
			}
			if (m_cpuName.empty())
				m_cpuName = "Unknown CPU";

			m_gpuName = "Unknown GPU"; // Could query via OpenGL or Vulkan
#endif
		}

		void QueryDisplayInfo()
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			// Use GLFW to enumerate monitors
			int monitorCount;
			GLFWmonitor** monitors = glfwGetMonitors(&monitorCount);

			m_displays.clear();
			m_displays.reserve(monitorCount);

			GLFWmonitor* primaryMonitor = glfwGetPrimaryMonitor();
			m_primaryDisplayIndex = 0;

			for (int i = 0; i < monitorCount; ++i)
			{
				const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
				const char* name = glfwGetMonitorName(monitors[i]);

				float xscale, yscale;
				glfwGetMonitorContentScale(monitors[i], &xscale, &yscale);

				Platform::DisplayInfo info;
				info.width = mode->width;
				info.height = mode->height;
				info.refreshRate = mode->refreshRate;
				info.dpiScale = xscale;
				info.name = name ? name : "Unknown Display";

				m_displays.push_back(info);

				if (monitors[i] == primaryMonitor)
				{
					m_primaryDisplayIndex = i;
				}
			}
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			// Minimal implementation - single display
			Platform::DisplayInfo info;
			info.width = 1920;
			info.height = 1080;
			info.refreshRate = 60;
			info.dpiScale = 1.0f;
			info.name = "Primary Display";

			m_displays.clear();
			m_displays.push_back(info);
			m_primaryDisplayIndex = 0;
#endif
		}

#ifdef VOXEL_PLATFORM_WINDOWS
		void QueryCPUName()
		{
			IWbemLocator* pLoc = nullptr;
			IWbemServices* pSvc = nullptr;

			HRESULT hres = CoCreateInstance(CLSID_WbemLocator, 0, CLSCTX_INPROC_SERVER, IID_IWbemLocator, (LPVOID*)&pLoc);
			if (FAILED(hres)) return;

			hres = pLoc->ConnectServer(_bstr_t(L"ROOT\\CIMV2"), nullptr, nullptr, 0, NULL, 0, 0, &pSvc);
			if (SUCCEEDED(hres))
			{
				CoSetProxyBlanket(pSvc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);

				IEnumWbemClassObject* pEnumerator = nullptr;
				hres = pSvc->ExecQuery(bstr_t("WQL"), bstr_t("SELECT Name FROM Win32_Processor"), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &pEnumerator);

				if (SUCCEEDED(hres))
				{
					IWbemClassObject* pclsObj = nullptr;
					ULONG uReturn = 0;

					if (pEnumerator->Next(WBEM_INFINITE, 1, &pclsObj, &uReturn) == WBEM_S_NO_ERROR)
					{
						VARIANT vtProp;
						pclsObj->Get(L"Name", 0, &vtProp, 0, 0);

						if (vtProp.vt == VT_BSTR)
						{
							_bstr_t bstrName(vtProp.bstrVal);
							m_cpuName = std::string(bstrName);
						}

						VariantClear(&vtProp);
						pclsObj->Release();
					}
					pEnumerator->Release();
				}
				pSvc->Release();
			}
			pLoc->Release();

			if (m_cpuName.empty())
				m_cpuName = "Unknown CPU";
		}

		void QueryGPUName()
		{
			IWbemLocator* pLoc = nullptr;
			IWbemServices* pSvc = nullptr;

			HRESULT hres = CoCreateInstance(CLSID_WbemLocator, 0, CLSCTX_INPROC_SERVER, IID_IWbemLocator, (LPVOID*)&pLoc);
			if (FAILED(hres)) return;

			hres = pLoc->ConnectServer(_bstr_t(L"ROOT\\CIMV2"), nullptr, nullptr, 0, NULL, 0, 0, &pSvc);
			if (SUCCEEDED(hres))
			{
				CoSetProxyBlanket(pSvc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);

				IEnumWbemClassObject* pEnumerator = nullptr;
				hres = pSvc->ExecQuery(bstr_t("WQL"), bstr_t("SELECT Name FROM Win32_VideoController"), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &pEnumerator);

				if (SUCCEEDED(hres))
				{
					IWbemClassObject* pclsObj = nullptr;
					ULONG uReturn = 0;

					if (pEnumerator->Next(WBEM_INFINITE, 1, &pclsObj, &uReturn) == WBEM_S_NO_ERROR)
					{
						VARIANT vtProp;
						pclsObj->Get(L"Name", 0, &vtProp, 0, 0);

						if (vtProp.vt == VT_BSTR)
						{
							_bstr_t bstrName(vtProp.bstrVal);
							m_gpuName = std::string(bstrName);
						}

						VariantClear(&vtProp);
						pclsObj->Release();
					}
					pEnumerator->Release();
				}
				pSvc->Release();
			}
			pLoc->Release();

			if (m_gpuName.empty())
				m_gpuName = "Unknown GPU";
		}
#endif

		// Member variables
		int m_cpuCount = 0;
		size_t m_systemMemory = 0;
		std::string m_cpuName;
		std::string m_gpuName;
		std::vector<Platform::DisplayInfo> m_displays;
		int m_primaryDisplayIndex = 0;

#if defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
		std::string m_clipboardText; // For minimal clipboard implementation
#endif
	};

	// Platform singleton implementation
	Platform& Platform::Get()
	{
		static Platform instance;
		return instance;
	}

	void Platform::Initialize()
	{
		if (!m_impl)
		{
			m_impl = std::make_unique<Impl>();
		}
		m_impl->Initialize();
	}

	void Platform::Shutdown()
	{
		if (m_impl)
		{
			m_impl->Shutdown();
		}
	}

	PlatformType Platform::GetType() const
	{
		return m_impl ? m_impl->GetType() : PlatformType::Windows;
	}

	std::string Platform::GetName() const
	{
		return m_impl ? m_impl->GetName() : "Unknown";
	}

	std::string Platform::GetVersion() const
	{
		return m_impl ? m_impl->GetVersion() : "Unknown";
	}

	int Platform::GetCPUCount() const
	{
		return m_impl ? m_impl->GetCPUCount() : 0;
	}

	size_t Platform::GetSystemMemory() const
	{
		return m_impl ? m_impl->GetSystemMemory() : 0;
	}

	size_t Platform::GetAvailableMemory() const
	{
		return m_impl ? m_impl->GetAvailableMemory() : 0;
	}

	std::string Platform::GetCPUName() const
	{
		return m_impl ? m_impl->GetCPUName() : "Unknown";
	}

	std::string Platform::GetGPUName() const
	{
		return m_impl ? m_impl->GetGPUName() : "Unknown";
	}

	std::vector<Platform::DisplayInfo> Platform::GetDisplays() const
	{
		return m_impl ? m_impl->GetDisplays() : std::vector<DisplayInfo>();
	}

	int Platform::GetPrimaryDisplayIndex() const
	{
		return m_impl ? m_impl->GetPrimaryDisplayIndex() : 0;
	}

	void Platform::ShowMessageBox(const std::string& title, const std::string& message, bool error)
	{
		if (m_impl)
		{
			m_impl->ShowMessageBox(title, message, error);
		}
	}

	void Platform::OpenURL(const std::string& url)
	{
		if (m_impl)
		{
			m_impl->OpenURL(url);
		}
	}

	void Platform::SetClipboardText(const std::string& text)
	{
		if (m_impl)
		{
			m_impl->SetClipboardText(text);
		}
	}

	std::string Platform::GetClipboardText() const
	{
		return m_impl ? m_impl->GetClipboardText() : "";
	}

	void Platform::SetThreadName(const std::string& name)
	{
		if (m_impl)
		{
			m_impl->SetThreadName(name);
		}
	}

	void Platform::SetProcessPriority(bool high)
	{
		if (m_impl)
		{
			m_impl->SetProcessPriority(high);
		}
	}

} // namespace VoxelEngine