#include "Threading.h"
#include "Platform.h"
#include <thread>
#include <mutex>
#include <shared_mutex>
#include <condition_variable>
#include <queue>
#include <stack>
#include <atomic>
#include <chrono>
#include <algorithm>
#include <unordered_map>
#include <cassert>
#include <functional>
#include <future>
#include <type_traits>

#ifdef VOXEL_PLATFORM_WINDOWS
#include <Windows.h>
#include <processthreadsapi.h>
#elif defined(VOXEL_PLATFORM_MACOS)
#include <pthread.h>
#include <dispatch/dispatch.h>
#elif defined(VOXEL_PLATFORM_LINUX)
#include <pthread.h>
#include <sys/prctl.h>
#include <semaphore.h>
#endif

namespace VoxelEngine
{

	class Thread::Impl
	{
	public:
		std::thread m_thread;
		std::string m_name;
		ThreadPriority m_priority = ThreadPriority::Normal;
		std::atomic<ThreadState> m_state{ ThreadState::Created };
		TaskFunction m_task;

		void SetPlatformThreadName(const std::string& name)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			if (!name.empty())
			{
				std::wstring wname(name.begin(), name.end());
				SetThreadDescription(GetCurrentThread(), wname.c_str());
			}
#elif defined(VOXEL_PLATFORM_MACOS)
			if (!name.empty())
			{
				pthread_setname_np(name.c_str());
			}
#elif defined(VOXEL_PLATFORM_LINUX)
			if (!name.empty())
			{
				prctl(PR_SET_NAME, name.c_str(), 0, 0, 0);
			}
#endif
		}

		void SetPlatformThreadPriority(ThreadPriority priority)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			HANDLE handle = m_thread.native_handle();
			int winPriority = THREAD_PRIORITY_NORMAL;
			switch (priority)
			{
				case ThreadPriority::Low: winPriority = THREAD_PRIORITY_BELOW_NORMAL; break;
				case ThreadPriority::Normal: winPriority = THREAD_PRIORITY_NORMAL; break;
				case ThreadPriority::High: winPriority = THREAD_PRIORITY_ABOVE_NORMAL; break;
				case ThreadPriority::Critical: winPriority = THREAD_PRIORITY_HIGHEST; break;
			}
			SetThreadPriority(handle, winPriority);
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			pthread_t handle = m_thread.native_handle();
			int policy = SCHED_OTHER;
			struct sched_param param;
			pthread_getschedparam(handle, &policy, &param);

			switch (priority)
			{
				case ThreadPriority::Low: param.sched_priority = sched_get_priority_min(policy); break;
				case ThreadPriority::Normal: param.sched_priority = (sched_get_priority_min(policy) + sched_get_priority_max(policy)) / 2; break;
				case ThreadPriority::High: param.sched_priority = sched_get_priority_max(policy) - 1; break;
				case ThreadPriority::Critical: param.sched_priority = sched_get_priority_max(policy); break;
			}
			pthread_setschedparam(handle, policy, &param);
#endif
			m_priority = priority;
		}
	};

	Thread::Thread() : m_impl(std::make_unique<Impl>())
	{
	}

	Thread::Thread(TaskFunction task, const std::string& name) : m_impl(std::make_unique<Impl>())
	{
		Start(std::move(task), name);
	}

	Thread::~Thread()
	{
		if (m_impl && m_impl->m_thread.joinable())
		{
			m_impl->m_thread.join();
		}
	}

	bool Thread::Start(TaskFunction task, const std::string& name)
	{
		if (m_impl->m_state.load() != ThreadState::Created)
			return false;

		m_impl->m_task = std::move(task);
		m_impl->m_name = name;

		try
		{
			m_impl->m_thread = std::thread([this]()
										   {
											   m_impl->m_state.store(ThreadState::Running);

											   if (!m_impl->m_name.empty())
											   {
												   m_impl->SetPlatformThreadName(m_impl->m_name);
											   }

											   try
											   {
												   if (m_impl->m_task)
												   {
													   m_impl->m_task();
												   }
												   m_impl->m_state.store(ThreadState::Finished);
											   }
											   catch (...)
											   {
												   m_impl->m_state.store(ThreadState::Error);
											   }
										   });

			if (m_impl->m_priority != ThreadPriority::Normal)
			{
				m_impl->SetPlatformThreadPriority(m_impl->m_priority);
			}

			return true;
		}
		catch (...)
		{
			m_impl->m_state.store(ThreadState::Error);
			return false;
		}
	}

	void Thread::Join()
	{
		if (m_impl->m_thread.joinable())
		{
			m_impl->m_thread.join();
		}
	}

	void Thread::Detach()
	{
		if (m_impl->m_thread.joinable())
		{
			m_impl->m_thread.detach();
		}
	}

	bool Thread::IsJoinable() const
	{
		return m_impl->m_thread.joinable();
	}

	void Thread::SetName(const std::string& name)
	{
		m_impl->m_name = name;
	}

	std::string Thread::GetName() const
	{
		return m_impl->m_name;
	}

	void Thread::SetPriority(ThreadPriority priority)
	{
		m_impl->SetPlatformThreadPriority(priority);
	}

	ThreadPriority Thread::GetPriority() const
	{
		return m_impl->m_priority;
	}

	ThreadState Thread::GetState() const
	{
		return m_impl->m_state.load();
	}

	// Static methods
	void Thread::Sleep(uint32_t milliseconds)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
	}

	void Thread::YieldThread()
	{
		std::this_thread::yield();
	}

	uint32_t Thread::GetCurrentThreadId()
	{
		return static_cast<uint32_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
	}

	void Thread::SetCurrentThreadName(const std::string& name)
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		std::wstring wname(name.begin(), name.end());
		SetThreadDescription(GetCurrentThread(), wname.c_str());
#elif defined(VOXEL_PLATFORM_MACOS)
		pthread_setname_np(name.c_str());
#elif defined(VOXEL_PLATFORM_LINUX)
		prctl(PR_SET_NAME, name.c_str(), 0, 0, 0);
#endif
	}

	uint32_t Thread::GetHardwareConcurrency()
	{
		return std::thread::hardware_concurrency();
	}

	class Mutex::Impl
	{
	public:
		std::mutex m_mutex;
	};

	Mutex::Mutex() : m_impl(std::make_unique<Impl>())
	{
	}

	Mutex::~Mutex() = default;

	void Mutex::Lock()
	{
		m_impl->m_mutex.lock();
	}

	void Mutex::Unlock()
	{
		m_impl->m_mutex.unlock();
	}

	bool Mutex::TryLock()
	{
		return m_impl->m_mutex.try_lock();
	}

	bool Mutex::TryLockFor(uint32_t timeoutMs)
	{
		auto start = std::chrono::steady_clock::now();
		auto timeout = std::chrono::milliseconds(timeoutMs);

		while (std::chrono::steady_clock::now() - start < timeout)
		{
			if (TryLock())
			{
				return true;
			}
			std::this_thread::sleep_for(std::chrono::microseconds(100));
		}
		return false;
	}

	class RecursiveMutex::Impl
	{
	public:
		std::recursive_mutex m_mutex;
	};

	RecursiveMutex::RecursiveMutex() : m_impl(std::make_unique<Impl>())
	{
	}

	RecursiveMutex::~RecursiveMutex() = default;

	void RecursiveMutex::Lock()
	{
		m_impl->m_mutex.lock();
	}

	void RecursiveMutex::Unlock()
	{
		m_impl->m_mutex.unlock();
	}

	bool RecursiveMutex::TryLock()
	{
		return m_impl->m_mutex.try_lock();
	}

	ReadWriteLock::ReadWriteLock() = default;

	ReadWriteLock::~ReadWriteLock() = default;

	void ReadWriteLock::LockRead()
	{
		m_mutex.lock_shared();
	}

	void ReadWriteLock::UnlockRead()
	{
		m_mutex.unlock_shared();
	}

	void ReadWriteLock::LockWrite()
	{
		m_mutex.lock();
	}

	void ReadWriteLock::UnlockWrite()
	{
		m_mutex.unlock();
	}

	bool ReadWriteLock::TryLockRead()
	{
		return m_mutex.try_lock_shared();
	}

	bool ReadWriteLock::TryLockWrite()
	{
		return m_mutex.try_lock();
	}

	LockGuard::LockGuard(Mutex& mutex)
		: m_mutexLock(std::make_unique<std::lock_guard<std::mutex>>(mutex.m_impl->m_mutex))
		, m_rawMutex(&mutex.m_impl->m_mutex)
	{
	}

	LockGuard::LockGuard(RecursiveMutex& mutex)
		: m_recursiveLock(std::make_unique<std::lock_guard<std::recursive_mutex>>(mutex.m_impl->m_mutex))
	{
	}

	LockGuard::~LockGuard() = default;

	ReadLockGuard::ReadLockGuard(ReadWriteLock& lock) : m_lock(lock)
	{
		m_lock.LockRead();
	}

	ReadLockGuard::~ReadLockGuard()
	{
		m_lock.UnlockRead();
	}

	WriteLockGuard::WriteLockGuard(ReadWriteLock& lock) : m_lock(lock)
	{
		m_lock.LockWrite();
	}

	WriteLockGuard::~WriteLockGuard()
	{
		m_lock.UnlockWrite();
	}

	ConditionVariable::ConditionVariable() = default;

	ConditionVariable::~ConditionVariable() = default;

	void ConditionVariable::Wait(LockGuard& lock)
	{
		if (lock.m_rawMutex)
		{
			lock.m_mutexLock.reset();
			std::unique_lock<std::mutex> ul(*lock.m_rawMutex);
			m_cv.wait(ul);
			lock.m_mutexLock = std::make_unique<std::lock_guard<std::mutex>>(*lock.m_rawMutex);
		}
	}

	bool ConditionVariable::WaitFor(LockGuard& lock, uint32_t timeoutMs)
	{
		if (lock.m_rawMutex)
		{
			lock.m_mutexLock.reset();
			std::unique_lock<std::mutex> ul(*lock.m_rawMutex);
			auto result = m_cv.wait_for(ul, std::chrono::milliseconds(timeoutMs));
			lock.m_mutexLock = std::make_unique<std::lock_guard<std::mutex>>(*lock.m_rawMutex);
			return result == std::cv_status::no_timeout;
		}
		return false;
	}

	void ConditionVariable::NotifyOne()
	{
		m_cv.notify_one();
	}

	void ConditionVariable::NotifyAll()
	{
		m_cv.notify_all();
	}

	Semaphore::Semaphore(uint32_t initialCount)
		: m_count(initialCount)
	{
	}

	Semaphore::~Semaphore() = default;

	void Semaphore::Acquire()
	{
		std::unique_lock<std::mutex> lock(*m_mutex);
		m_cv.wait(lock, [this] { return m_count > 0; });
		--m_count;
	}

	bool Semaphore::TryAcquire()
	{
		std::lock_guard<std::mutex> lock(*m_mutex);
		if (m_count > 0)
		{
			--m_count;
			return true;
		}
		return false;
	}

	bool Semaphore::TryAcquireFor(uint32_t timeoutMs)
	{
		std::unique_lock<std::mutex> lock(*m_mutex);
		bool acquired =m_cv.wait_for(lock, std::chrono::milliseconds(timeoutMs),
											  [this] { return m_count > 0; });
		if (acquired)
		{
			--m_count;
		}
		return acquired;
	}

	void Semaphore::Release(uint32_t count)
	{
		std::lock_guard<std::mutex> lock(*m_mutex);
		m_count += count;
		for (uint32_t i = 0; i < count; ++i)
		{
			m_cv.notify_one();
		}
	}

	uint32_t Semaphore::GetCount() const
	{
		std::lock_guard<std::mutex> lock(*m_mutex);
		return m_count;
	}

	Barrier::Barrier(uint32_t threadCount)
		: m_threadCount(threadCount)
	{
		assert(threadCount > 0);
	}

	Barrier::~Barrier() = default;

	void Barrier::Wait()
	{
		std::unique_lock<std::mutex> lock(m_mutex);
		uint32_t currentGeneration = m_generation;

		if (++m_waitingCount == m_threadCount)
		{
			m_waitingCount = 0;
			++m_generation;
			m_cv.notify_all();
		}
		else
		{
			m_cv.wait(lock, [this, currentGeneration]
							  {
								  return m_generation != currentGeneration;
							  });
		}
	}

	bool Barrier::TryWait(uint32_t timeoutMs)
	{
		std::unique_lock<std::mutex> lock(m_mutex);
		uint32_t currentGeneration = m_generation;

		if (++m_waitingCount == m_threadCount)
		{
			m_waitingCount = 0;
			++m_generation;
			m_cv.notify_all();
			return true;
		}
		else
		{
			bool result = m_cv.wait_for(lock, std::chrono::milliseconds(timeoutMs),
												[this, currentGeneration]
												{
													return m_generation != currentGeneration;
												});
			if (!result)
			{
				--m_waitingCount;
			}
			return result;
		}
	}

	void ThreadPool::WorkerLoop()
	{
		m_activeThreads.fetch_add(1);

		while (true)
		{
			TaskFunction task;

			{
				std::unique_lock<std::mutex> lock(m_queueMutex);
				m_condition.wait(lock, [this] { return m_stop.load() || !m_tasks.empty(); });

				if (m_stop.load() && m_tasks.empty())
					break;

				if (!m_tasks.empty())
				{
					task = std::move(m_tasks.front());
					m_tasks.pop();
				}
			}

			if (task)
			{
				try
				{
					task();
				}
				catch (...)
				{
					// Log error or handle exception as needed
				}
			}
		}

		m_activeThreads.fetch_sub(1);
	}

	ThreadPool::ThreadPool(uint32_t threadCount)
	{
		if (threadCount == 0)
			threadCount = std::thread::hardware_concurrency();

		SetThreadCount(threadCount);
		Start();
	}

	ThreadPool::~ThreadPool()
	{
		Stop();
	}

	void ThreadPool::SubmitTask(TaskFunction task)
	{
		if (m_stop.load())
			return;

		{
			std::lock_guard<std::mutex> lock(m_queueMutex);
			m_tasks.emplace(std::move(task));
		}
		m_condition.notify_one();
	}

	void ThreadPool::SubmitTasks(const std::vector<TaskFunction>& tasks)
	{
		if (m_stop.load())
			return;

		{
			std::lock_guard<std::mutex> lock(m_queueMutex);
			for (const auto& task : tasks)
			{
				m_tasks.emplace(task);
			}
		}
		m_condition.notify_all();
	}

	void ThreadPool::Start()
	{
		m_stop.store(false);
	}

	void ThreadPool::Stop()
	{
		m_stop.store(true);
		m_condition.notify_all();

		for (auto& worker : m_workers)
		{
			if (worker.joinable())
				worker.join();
		}
		m_workers.clear();
	}

	void ThreadPool::WaitForAll()
	{
		while (true)
		{
			{
				std::lock_guard<std::mutex> lock(m_queueMutex);
				if (m_tasks.empty())
					break;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	bool ThreadPool::IsRunning() const
	{
		return !m_stop.load();
	}

	void ThreadPool::SetThreadCount(uint32_t count)
	{
		Stop();

		m_workers.clear();
		m_workers.reserve(count);

		for (uint32_t i = 0; i < count; ++i)
		{
			m_workers.emplace_back([this] { WorkerLoop(); });
		}

		Start();
	}

	uint32_t ThreadPool::GetThreadCount() const
	{
		return static_cast<uint32_t>(m_workers.size());
	}

	uint32_t ThreadPool::GetActiveThreads() const
	{
		return m_activeThreads.load();
	}

	uint32_t ThreadPool::GetQueueSize() const
	{
		std::lock_guard<std::mutex> lock(m_queueMutex);
		return static_cast<uint32_t>(m_tasks.size());
	}

	void ThreadPool::ClearQueue()
	{
		std::lock_guard<std::mutex> lock(m_queueMutex);
		std::queue<TaskFunction> empty;
		m_tasks.swap(empty);
	}

	void ThreadPool::SetThreadPriority(ThreadPriority priority)
	{
		m_threadPriority = priority;
	}

	class WorkerThread::Impl
	{
	public:
		std::thread m_thread;
		std::queue<TaskFunction> m_tasks;
		std::mutex m_queueMutex;
		std::condition_variable m_condition;
		std::atomic<bool> m_stop{ false };
		std::atomic<bool> m_running{ false };
		std::string m_name;
		ThreadPriority m_priority = ThreadPriority::Normal;

		explicit Impl(const std::string& name) : m_name(name)
		{
		}

		void WorkerLoop(WorkerThread* parent)
		{
			Thread::SetCurrentThreadName(m_name);
			m_running.store(true);

			parent->OnStart();

			while (!m_stop.load())
			{
				TaskFunction task;

				{
					std::unique_lock<std::mutex> lock(m_queueMutex);
					if (m_condition.wait_for(lock, std::chrono::milliseconds(100),
											 [this] { return m_stop.load() || !m_tasks.empty(); }))
					{
						if (m_stop.load())
							break;

						if (!m_tasks.empty())
						{
							task = std::move(m_tasks.front());
							m_tasks.pop();
						}
					}
				}

				if (task)
				{
					try
					{
						task();
					}
					catch (...)
					{
						// Handle exceptions
					}
				}
				else
				{
					parent->OnIdle();
				}
			}

			parent->OnStop();
			m_running.store(false);
		}
	};

	WorkerThread::WorkerThread(const std::string& name) : m_impl(std::make_unique<Impl>(name))
	{
	}

	WorkerThread::~WorkerThread()
	{
		Stop();
	}

	void WorkerThread::Start()
	{
		if (m_impl->m_running.load())
			return;

		m_impl->m_stop.store(false);
		m_impl->m_thread = std::thread([this] { m_impl->WorkerLoop(this); });
	}

	void WorkerThread::Stop()
	{
		m_impl->m_stop.store(true);
		m_impl->m_condition.notify_one();

		if (m_impl->m_thread.joinable())
			m_impl->m_thread.join();
	}

	void WorkerThread::StopImmediate()
	{
		ClearQueue();
		Stop();
	}

	void WorkerThread::QueueTask(TaskFunction task)
	{
		{
			std::lock_guard<std::mutex> lock(m_impl->m_queueMutex);
			m_impl->m_tasks.emplace(std::move(task));
		}
		m_impl->m_condition.notify_one();
	}

	void WorkerThread::QueueTasks(const std::vector<TaskFunction>& tasks)
	{
		{
			std::lock_guard<std::mutex> lock(m_impl->m_queueMutex);
			for (const auto& task : tasks)
			{
				m_impl->m_tasks.emplace(task);
			}
		}
		m_impl->m_condition.notify_one();
	}

	bool WorkerThread::IsRunning() const
	{
		return m_impl->m_running.load();
	}

	uint32_t WorkerThread::GetQueueSize() const
	{
		std::lock_guard<std::mutex> lock(m_impl->m_queueMutex);
		return static_cast<uint32_t>(m_impl->m_tasks.size());
	}

	void WorkerThread::ClearQueue()
	{
		std::lock_guard<std::mutex> lock(m_impl->m_queueMutex);
		std::queue<TaskFunction> empty;
		m_impl->m_tasks.swap(empty);
	}

	void WorkerThread::SetPriority(ThreadPriority priority)
	{
		m_impl->m_priority = priority;
	}

	ThreadingManager& ThreadingManager::Get()
	{
		static ThreadingManager instance;
		return instance;
	}

	void ThreadingManager::Initialize()
	{
		m_globalThreadPool = std::make_unique<ThreadPool>();
	}

	void ThreadingManager::Shutdown()
	{
		m_globalThreadPool.reset();
		std::lock_guard<std::mutex> lock(m_registryMutex);
		m_threadRegistry.clear();
	}

	ThreadPool& ThreadingManager::GetGlobalThreadPool()
	{
		assert(m_globalThreadPool);
		return *m_globalThreadPool;
	}

	void ThreadingManager::SetGlobalThreadPoolSize(uint32_t size)
	{
		if (m_globalThreadPool)
		{
			m_globalThreadPool->SetThreadCount(size);
		}
	}

	void ThreadingManager::RegisterThread(const std::string& name)
	{
		std::lock_guard<std::mutex> lock(m_registryMutex);
		m_threadRegistry[Thread::GetCurrentThreadId()] = name;
	}

	void ThreadingManager::UnregisterThread()
	{
		std::lock_guard<std::mutex> lock(m_registryMutex);
		m_threadRegistry.erase(Thread::GetCurrentThreadId());
	}

	std::vector<std::string> ThreadingManager::GetActiveThreads() const
	{
		std::lock_guard<std::mutex> lock(m_registryMutex);
		std::vector<std::string> result;
		result.reserve(m_threadRegistry.size());

		for (const auto& pair : m_threadRegistry)
		{
			result.push_back(pair.second);
		}

		return result;
	}

	std::vector<ThreadingManager::ThreadStats> ThreadingManager::GetThreadStats() const
	{
		// Implementation requires platform-specific code for thread statistics
		return {};
	}

	void ThreadingManager::SetDefaultThreadPriority(ThreadPriority priority)
	{
		m_defaultPriority = priority;
	}

	ThreadPriority ThreadingManager::GetDefaultThreadPriority() const
	{
		return m_defaultPriority;
	}

} // namespace VoxelEngine