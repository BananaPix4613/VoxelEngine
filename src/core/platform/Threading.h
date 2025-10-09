#pragma once
#include <string>
#include <memory>
#include <vector>
#include <functional>
#include <future>
#include <chrono>
#include <atomic>
#include <stack>
#include <queue>
#include <shared_mutex>

namespace VoxelEngine
{

	// Forward declarations
	class Thread;
	class ThreadPool;
	class Mutex;
	class ConditionVariable;
	class Semaphore;

	enum class ThreadPriority
	{
		Low,
		Normal,
		High,
		Critical
	};

	enum class ThreadState
	{
		Created,
		Running,
		Suspended,
		Finished,
		Error
	};

	// Task function types
	using TaskFunction = std::function<void()>;
	using TaskFunctionWithResult = std::function<void()>;

	// Thread wrapper class
	class Thread
	{
	public:
		Thread();
		Thread(TaskFunction task, const std::string& name = "");
		~Thread();

		// Thread control
		bool Start(TaskFunction task, const std::string& name = "");
		void Join();
		void Detach();
		bool IsJoinable() const;

		// Thread properties
		void SetName(const std::string& name);
		std::string GetName() const;
		void SetPriority(ThreadPriority priority);
		ThreadPriority GetPriority() const;
		ThreadState GetState() const;

		// Static thread utilities
		static void Sleep(uint32_t milliseconds);
		static void YieldThread();
		static uint32_t GetCurrentThreadId();
		static void SetCurrentThreadName(const std::string& name);
		static uint32_t GetHardwareConcurrency();

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

	// Mutex for thread synchronization
	class Mutex
	{
	public:
		Mutex();
		~Mutex();

		void Lock();
		void Unlock();
		bool TryLock();
		bool TryLockFor(uint32_t timeoutMs);

		friend class LockGuard;

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

	// Recursive mutex
	class RecursiveMutex
	{
	public:
		RecursiveMutex();
		~RecursiveMutex();

		void Lock();
		void Unlock();
		bool TryLock();

		friend class LockGuard;

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

	// Read-Write lock
	class ReadWriteLock
	{
	public:
		ReadWriteLock();
		~ReadWriteLock();

		void LockRead();
		void UnlockRead();
		void LockWrite();
		void UnlockWrite();
		bool TryLockRead();
		bool TryLockWrite();

	private:
		std::shared_mutex m_mutex;
	};

	// RAII lock guards
	class LockGuard
	{
		friend class ConditionVariable;
	public:
		explicit LockGuard(Mutex& mutex);
		explicit LockGuard(RecursiveMutex& mutex);
		~LockGuard();

		LockGuard(const LockGuard&) = delete;
		LockGuard& operator=(const LockGuard&) = delete;

	private:
		std::unique_ptr<std::lock_guard<std::mutex>> m_mutexLock;
		std::unique_ptr<std::lock_guard<std::recursive_mutex>> m_recursiveLock;
		std::mutex* m_rawMutex = nullptr;
	};

	class ReadLockGuard
	{
	public:
		explicit ReadLockGuard(ReadWriteLock& lock);
		~ReadLockGuard();

		ReadLockGuard(const ReadLockGuard&) = delete;
		ReadLockGuard& operator=(const ReadLockGuard&) = delete;

	private:
		ReadWriteLock& m_lock;
	};

	class WriteLockGuard
	{
	public:
		explicit WriteLockGuard(ReadWriteLock& lock);
		~WriteLockGuard();

		WriteLockGuard(const WriteLockGuard&) = delete;
		WriteLockGuard& operator=(const WriteLockGuard&) = delete;

	private:
		ReadWriteLock& m_lock;
	};

	// Condition variable for thread coordination
	class ConditionVariable
	{
	public:
		ConditionVariable();
		~ConditionVariable();

		void Wait(LockGuard& lock);
		bool WaitFor(LockGuard& lock, uint32_t timeoutMs);
		template<typename Predicate>
		void WaitUntil(LockGuard& lock, Predicate pred);

		void NotifyOne();
		void NotifyAll();

	private:
		std::condition_variable m_cv;
	};

	// Semaphore for counting resources
	class Semaphore
	{
	public:
		explicit Semaphore(uint32_t initialCount = 0);
		~Semaphore();

		void Acquire();
		bool TryAcquire();
		bool TryAcquireFor(uint32_t timeoutMs);
		void Release(uint32_t count = 1);

		uint32_t GetCount() const;

	private:
		std::unique_ptr< std::mutex> m_mutex;
		std::condition_variable m_cv;
		uint32_t m_count;
	};

	// Barrier for synchronizing multiple threads
	class Barrier
	{
	public:
		explicit Barrier(uint32_t threadCount);
		~Barrier();

		void Wait();
		bool TryWait(uint32_t timeoutMs);

	private:
		std::mutex m_mutex;
		std::condition_variable m_cv;
		uint32_t m_threadCount;
		uint32_t m_waitingCount = 0;
		uint32_t m_generation = 0;
	};

	// Task for thread pool execution
	template<typename T>
	class Task
	{
	public:
		using ResultType = T;

		Task() = default;
		template<typename F>
		Task(F&& function) : m_function(std::forward<F>(function))
		{
		}

		std::future<T> GetFuture()
		{
			return m_promise.get_future();
		}

		void Execute()
		{
			try
			{
				if constexpr (std::is_void_v<T>)
				{
					m_function();
					m_promise.set_value();
				}
				else
				{
					auto result = m_function();
					m_promise.set_value(result);
				}
			}
			catch (...)
			{
				m_promise.set_exception(std::current_exception());
			}
		}

	private:
		std::function<T()> m_function;
		std::promise<T> m_promise;
	};

	// Thread pool for efficient task management
	class ThreadPool
	{
	public:
		explicit ThreadPool(uint32_t threadCount = 0); // 0 = hardware concurrency
		~ThreadPool();

		// Worker loop
		void WorkerLoop();

		// Task submission
		template<typename F, typename... Args>
		auto SubmitTask(F&& f, Args&&... args) -> std::future<typename std::invoke_result_t<F, Args...>>;

		void SubmitTask(TaskFunction task);
		void SubmitTasks(const std::vector<TaskFunction>& tasks);

		// Thread pool control
		void Start();
		void Stop();
		void WaitForAll();
		bool IsRunning() const;

		// Configuration
		void SetThreadCount(uint32_t count);
		uint32_t GetThreadCount() const;
		uint32_t GetActiveThreads() const;
		uint32_t GetQueueSize() const;
		void ClearQueue();

		// Thread priority
		void SetThreadPriority(ThreadPriority priority);

	private:
		std::vector<std::thread> m_workers;
		std::queue<TaskFunction> m_tasks;
		mutable std::mutex m_queueMutex;
		std::condition_variable m_condition;
		std::atomic<bool> m_stop{ false };
		std::atomic<uint32_t> m_activeThreads{ 0 };
		ThreadPriority m_threadPriority = ThreadPriority::Normal;
	};

	// Worker thread pattern
	class WorkerThread
	{
	public:
		explicit WorkerThread(const std::string& name = "WorkerThread");
		~WorkerThread();

		void Start();
		void Stop();
		void StopImmediate();

		void QueueTask(TaskFunction task);
		void QueueTasks(const std::vector<TaskFunction>& tasks);

		bool IsRunning() const;
		uint32_t GetQueueSize() const;
		void ClearQueue();

		void SetPriority(ThreadPriority priority);

	protected:
		virtual void OnStart() {}
		virtual void OnStop() {}
		virtual void OnIdle() {} // Called when no tasks are queued

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

	// Thread-safe containers
	template<typename T>
	class ThreadSafeQueue
	{
	public:
		ThreadSafeQueue() = default;
		~ThreadSafeQueue() = default;

		void Push(const T& item);
		void Push(T&& item);
		bool TryPop(T& item);
		bool WaitPop(T& item, uint32_t timeoutMs = 0);

		bool Empty() const;
		size_t Size() const;
		void Clear();

	private:
		std::queue<T> m_queue;
		mutable std::mutex m_mutex;
		std::condition_variable m_condition;
	};

	template<typename T>
	class ThreadSafeStack
	{
	public:
		ThreadSafeStack() = default;
		~ThreadSafeStack() = default;

		void Push(const T& item);
		void Push(T&& item);
		bool TryPop(T& item);
		T* TryPop();

		bool Empty() const;
		size_t Size() const;
		void Clear();

	private:
		std::stack<T> m_stack;
		mutable std::mutex m_mutex;
	};

	// Lock-free atomic wrapper
	template<typename T>
	class Atomic
	{
	public:
		Atomic() : m_value{} {}
		Atomic(T value) : m_value(value) {}

		T Load() const { return m_value.load(); }
		void Store(T value) { m_value.store(value); }
		T Exchange(T value) { return m_value.exchange(value); }
		bool CompareExchange(T& expected, T desired) { return m_value.compare_exchange_weak(expected, desired); }

		T FetchAdd(T value) { return m_value.fetch_add(value); }
		T FetchOr(T value) { return m_value.fetch_or(value); }
		T FetchSub(T value) { return m_value.fetch_sub(value); }

		// Operators
		T operator++() { return m_value.fetch_add(1) + 1; }
		T operator++(int) { return m_value.fetch_add(1); }
		T operator--() { return m_value.fetch_sub(1) - 1; }
		T operator--(int) { return m_value.fetch_sub(1); }

		operator T() const { return Load(); }
		T operator=(T value) { Store(value); return value; }

	private:
		std::atomic<T> m_value;
	};

	// Spin lock for short critical sections
	class SpinLock
	{
	public:
		SpinLock() : m_flag(false) {}

		void Lock()
		{
			while (m_flag.exchange(true, std::memory_order_acquire))
			{
				Thread::YieldThread();
			}
		}

		void Unlock()
		{
			m_flag.store(false, std::memory_order_release);
		}

		bool TryLock()
		{
			return !m_flag.exchange(true, std::memory_order_acquire);
		}

	private:
		std::atomic<bool> m_flag;
	};

	// Threading manager singleton
	class ThreadingManager
	{
	public:
		static ThreadingManager& Get();

		void Initialize();
		void Shutdown();

		// Global thread pool
		ThreadPool& GetGlobalThreadPool();
		void SetGlobalThreadPoolSize(uint32_t size);

		// Thread management
		void RegisterThread(const std::string& name);
		void UnregisterThread();
		std::vector<std::string> GetActiveThreads() const;

		// Performance monitoring
		struct ThreadStats
		{
			std::string name;
			uint32_t id;
			ThreadPriority priority;
			ThreadState state;
			uint64_t cpuTime;
			uint32_t taskCount;
		};
		std::vector<ThreadStats> GetThreadStats() const;

		// Configuration
		void SetDefaultThreadPriority(ThreadPriority priority);
		ThreadPriority GetDefaultThreadPriority() const;

	private:
		ThreadingManager() = default;
		~ThreadingManager() = default;

		std::unique_ptr<ThreadPool> m_globalThreadPool;
		std::unordered_map<uint32_t, std::string> m_threadRegistry;
		mutable std::mutex m_registryMutex;
		ThreadPriority m_defaultPriority = ThreadPriority::Normal;
	};

	// Template Implementations
	template<typename F, typename... Args>
	auto ThreadPool::SubmitTask(F&& f, Args&&... args) -> std::future<typename std::invoke_result_t<F, Args...>>
	{
		using ReturnType = typename std::invoke_result_t<F, Args...>;

		auto task = std::make_shared<std::packaged_task<ReturnType()>>(
			std::bind(std::forward<F>(f), std::forward<Args>(args)...)
		);

		std::future<ReturnType> result = task->get_future();

		if (m_stop.load())
		{
			throw std::runtime_error("ThreadPool is stopped");
		}

		{
			std::lock_guard<std::mutex> lock(m_queueMutex);
			m_tasks.emplace([task]() { (*task)(); });
		}

		m_condition.notify_one();
		return result;
	}

	template<typename Predicate>
	void ConditionVariable::WaitUntil(LockGuard& lock, Predicate pred)
	{
		if (lock.m_rawMutex)
		{
			lock.m_mutexLock.reset();
			std::unique_lock<std::mutex> ul(*lock.m_rawMutex);
			m_cv.wait(ul, pred);
			lock.m_mutexLock = std::make_unique<std::lock_guard<std::mutex>>(*lock.m_rawMutex);
		}
	}

	template<typename T>
	void ThreadSafeQueue<T>::Push(const T& item)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_queue.push(item);
		m_condition.notify_one();
	}

	template<typename T>
	void ThreadSafeQueue<T>::Push(T&& item)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_queue.push(std::move(item));
		m_condition.notify_one();
	}

	template<typename T>
	bool ThreadSafeQueue<T>::TryPop(T& item)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (m_queue.empty())
			return false;

		item = std::move(m_queue.front());
		m_queue.pop();
		return true;
	}

	template<typename T>
	bool ThreadSafeQueue<T>::WaitPop(T& item, uint32_t timeoutMs)
	{
		std::unique_lock<std::mutex> lock(m_mutex);

		if (timeoutMs == 0)
		{
			m_condition.wait(lock, [this] { return !m_queue.empty(); });
		}
		else
		{
			if (!m_condition.wait_for(lock, std::chrono::milliseconds(timeoutMs),
									  [this] { return !m_queue.empty(); }))
			{
				return false;
			}
		}

		item = std::move(m_queue.front());
		m_queue.pop();
		return true;
	}

	template<typename T>
	bool ThreadSafeQueue<T>::Empty() const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return m_queue.empty();
	}

	template<typename T>
	size_t ThreadSafeQueue<T>::Size() const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return m_queue.size();
	}

	template<typename T>
	void ThreadSafeQueue<T>::Clear()
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		std::queue<T> empty;
		m_queue.swap(empty);
	}

	template<typename T>
	void ThreadSafeStack<T>::Push(const T& item)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_stack.push(item);
	}

	template<typename T>
	void ThreadSafeStack<T>::Push(T&& item)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_stack.push(std::move(item));
	}

	template<typename T>
	bool ThreadSafeStack<T>::TryPop(T& item)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (m_stack.empty())
			return false;

		item = std::move(m_stack.top());
		m_stack.pop();
		return true;
	}

	template<typename T>
	T* ThreadSafeStack<T>::TryPop()
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (m_stack.empty())
			return nullptr;

		static thread_local T result;
		result = std::move(m_stack.top());
		m_stack.pop();
		return &result;
	}

	template<typename T>
	bool ThreadSafeStack<T>::Empty() const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return m_stack.empty();
	}

	template<typename T>
	size_t ThreadSafeStack<T>::Size() const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return m_stack.size();
	}

	template<typename T>
	void ThreadSafeStack<T>::Clear()
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		std::stack<T> empty;
		m_stack.swap(empty);
	}

	// Utility macros for easier usage
#define VOXEL_LOCK_GUARD(mutex) VoxelEngine::LockGuard lock_##__LINE__(mutex)
#define VOXEL_READ_LOCK(rwlock) VoxelEngine::ReadLockGuard rlock_##__LINE__(rwlock)
#define VOXEL_WRITE_LOCK(rwlock) VoxelEngine::WriteLockGuard wlock##__LINE__(rwlock)

} // namespace VoxelEngine