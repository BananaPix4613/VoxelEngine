#include "ChunkLoader.h"
#include <queue>
#include <algorithm>
#include <chrono>
#include <random>

namespace VoxelEngine
{

	namespace World
	{

		// ============================================================================
		// ChunkLoader Implementation  
		// ============================================================================

		ChunkLoader::ChunkLoader(VoxelStorage* storage,
								 OrthoCamera* camera,
								 std::unique_ptr<IChunkGenerator> generator,
								 const Config& config)
			: storage(storage)
			, camera(camera)
			, generator(std::move(generator))
			, config(config)
			, lastViewCenter(0, 0, 0)
		{
			if (this->config.useThreadedLoading && this->config.workerThreadCount > 0)
			{
				threadPool = std::make_unique<ThreadPool>(this->config.workerThreadCount);
			}

			// Initialize camera tracking
			if (camera)
			{
				glm::vec2 center = camera->getTarget();
				lastViewCenter = ChunkPos(static_cast<int32_t>(center.x) >> CHUNK_SIZE_SHIFT,
										  static_cast<int32_t>(camera->getViewY()) >> CHUNK_SIZE_SHIFT,
										  static_cast<int32_t>(center.y) >> CHUNK_SIZE_SHIFT);
				lastZoom = camera->getZoom();
			}
		}

		ChunkLoader::~ChunkLoader()
		{
			// Signal shutdown and wait for workers to finish
			isPaused.Store(true);

			if (threadPool)
			{
				threadPool.reset(); // This will wait for all tasks to complete
			}

			// Clear all pending requests
			{
				LockGuard lock(requestMutex);
				std::priority_queue<LoadRequest> empty;
				pendingRequests.swap(empty);
			}

			// Clear chunk states
			{
				LockGuard lock(stateMutex);
				chunkStates.clear();
			}
		}

		void ChunkLoader::update(float deltaTime)
		{
			if (!camera || !storage || isPaused.Load()) return;

			// Check if view has changed significantly
			glm::vec2 currentCenter = camera->getTarget();
			float currentZoom = camera->getZoom();

			ChunkPos currentViewCenter(static_cast<int32_t>(currentCenter.x) >> CHUNK_SIZE_SHIFT,
									   static_cast<int32_t>(camera->getViewY()) >> CHUNK_SIZE_SHIFT,
									   static_cast<int32_t>(currentCenter.y) >> CHUNK_SIZE_SHIFT);

			bool viewChanged = (currentViewCenter.manhattanDistance(lastViewCenter) > 0) ||
				std::abs(currentZoom - lastZoom) > 0.01f;

			if (viewChanged)
			{
				updateLoadQueues();
				lastViewCenter = currentViewCenter;
				lastZoom = currentZoom;
			}

			// Process completed tasks
			processCompletedTasks();

			// Submit new load tasks (limited per frame)
			submitPendingTasks();

			// Check memory limits and unload if necessary
			enforceMemoryLimits();
		}

		void ChunkLoader::updateLoadQueues()
		{
			if (!camera) return;

			glm::vec2 center = camera->getTarget();
			ChunkPos viewCenter(static_cast<int32_t>(center.x) >> CHUNK_SIZE_SHIFT,
								static_cast<int32_t>(camera->getViewY()) >> CHUNK_SIZE_SHIFT,
								static_cast<int32_t>(center.y) >> CHUNK_SIZE_SHIFT);

			int loadDist = getEffectiveLoadDistance();
			int unloadDist = config.unloadDistance;

			// Get chunks that should be loaded using diamond pattern
			std::vector<ChunkPos> chunksToLoad = getChunksInDiamond(viewCenter, loadDist);

			// Queue load requests for chunks that should be loaded
			for (const ChunkPos& pos : chunksToLoad)
			{
				if (shouldLoadChunk(pos))
				{
					queueLoadRequest(pos, false);
				}
			}

			// Check existing chunks for unloading
			std::vector<ChunkPos> chunksToUnload;
			{
				LockGuard lock(stateMutex);
				for (const auto& pair : chunkStates)
				{
					const ChunkPos& pos = pair.first;
					if (pos.manhattanDistance(viewCenter) > unloadDist &&
						pair.second.state == ChunkState::LOADED)
					{
						chunksToUnload.push_back(pos);
					}
				}
			}

			for (const ChunkPos& pos : chunksToUnload)
			{
				queueLoadRequest(pos, true);
			}
		}

		void ChunkLoader::queueLoadRequest(const ChunkPos& pos, bool isUnload)
		{
			float priority = calculatePriority(pos);

			LoadRequest request;
			request.position = pos;
			request.priority = priority;
			request.isUnload = isUnload;

			{
				LockGuard lock(requestMutex);
				pendingRequests.push(request);
			}

			// Update state tracking
			{
				LockGuard lock(stateMutex);
				auto& info = chunkStates[pos];
				info.position = pos;
				info.priority = priority;
				info.state = isUnload ? ChunkState::UNLOADING : ChunkState::QUEUED;
				info.queueTime = std::chrono::steady_clock::now();
			}

			stats.chunksInQueue.FetchAdd(1);
		}

		void ChunkLoader::submitPendingTasks()
		{
			int tasksSubmitted = 0;
			int maxTasks = config.maxChunksPerFrame;

			while (tasksSubmitted < maxTasks)
			{
				LoadRequest request;
				bool hasRequest = false;

				{
					LockGuard lock(requestMutex);
					if (!pendingRequests.empty())
					{
						request = pendingRequests.top();
						pendingRequests.pop();
						hasRequest = true;
					}
				}

				if (!hasRequest) break;

				if (request.isUnload)
				{
					submitUnloadTask(request.position);
				}
				else
				{
					submitLoadTask(request.position);
				}
				
				tasksSubmitted++;
				stats.chunksInQueue.FetchSub(1);
			}
		}

		void ChunkLoader::submitLoadTask(const ChunkPos& pos)
		{
			// Update state to loading
			{
				LockGuard lock(stateMutex);
				auto it = chunkStates.find(pos);
				if (it != chunkStates.end())
				{
					it->second.state = ChunkState::LOADING;
				}
			}

			if (threadPool)
			{
				// Submit to thread pool
				auto future = threadPool->SubmitTask([this, pos]() {
					processLoadRequest(pos);
													 });

				// Store future for completion tracking
				LockGuard lock(stateMutex);
				auto it = chunkStates.find(pos);
				if (it != chunkStates.end())
				{
					it->second.loadFuture = std::move(future);
				}
			}
			else
			{
				// Process immediately on main thread
				processLoadRequest(pos);
			}
		}

		void ChunkLoader::submitUnloadTask(const ChunkPos& pos)
		{
			// Unloading is typically fast enough to do on main thread
			processUnloadRequest(pos);
		}

		void ChunkLoader::processLoadRequest(const ChunkPos& pos)
		{
			auto startTime = std::chrono::high_resolution_clock::now();

			try
			{
				// Check if chunk already exists in storage
				Chunk* chunk = storage->getChunk(pos);
				if (!chunk)
				{
					// Create new chunk
					chunk = storage->createChunk(pos);
					if (!chunk)
					{
						// Failed to create chunk
						LockGuard lock(stateMutex);
						chunkStates.erase(pos);
						return;
					}

					// Generate chunk if we have a generator
					if (generator && !chunk->hasFlag(Chunk::GENERATED))
					{
						{
							LockGuard lock(stateMutex);
							auto it = chunkStates.find(pos);
							if (it != chunkStates.end())
							{
								it->second.state = ChunkState::GENERATING;
							}
						}

						generator->generateChunk(chunk);
						stats.chunksGenerated.FetchAdd(1);
					}

					// Update neighbors
					storage->updateChunkNeighbors(pos);
				}

				// Mark as loaded
				{
					LockGuard lock(stateMutex);
					auto it = chunkStates.find(pos);
					if (it != chunkStates.end())
					{
						it->second.state = ChunkState::LOADED;
					}
				}

				stats.chunksLoaded.FetchAdd(1);
			}
			catch (const std::exception& e)
			{
				// Handle loading error
				LockGuard lock(stateMutex);
				chunkStates.erase(pos);
			}

			// Update timing statistics
			auto endTime = std::chrono::high_resolution_clock::now();
			auto duration = std::chrono::duration<double, std::milli>(endTime - startTime).count();

			// Simple moving average for load time
			double currentAvg = stats.averageLoadTime.Load();
			double newAvg = currentAvg * 0.9 + duration * 0.1;
			stats.averageLoadTime.Store(newAvg);
		}

		void ChunkLoader::processUnloadRequest(const ChunkPos& pos)
		{
			// Remove from storage
			storage->removeChunk(pos);

			// Remove from state tracking
			{
				LockGuard lock(stateMutex);
				chunkStates.erase(pos);
			}

			stats.chunksUnloaded.FetchAdd(1);
		}

		void ChunkLoader::processCompletedTasks()
		{
			std::vector<ChunkPos> completedTasks;

			{
				LockGuard lock(stateMutex);
				for (auto it = chunkStates.begin(); it != chunkStates.end();)
				{
					if (it->second.loadFuture.valid())
					{
						auto status = it->second.loadFuture.wait_for(std::chrono::seconds(0));
						if (status == std::future_status::ready)
						{
							completedTasks.push_back(it->first);
							++it;
						}
						else
						{
							++it;
						}
					}
					else
					{
						++it;
					}
				}
			}
		}

		float ChunkLoader::calculatePriority(const ChunkPos& pos) const
		{
			if (!camera) return 1000.0f; // Low priority if no view

			glm::vec2 center = camera->getTarget();
			ChunkPos viewCenter(glm::vec3(
				static_cast<int32_t>(center.x) >> CHUNK_SIZE_SHIFT,
				static_cast<int32_t>(camera->getViewY()) >> CHUNK_SIZE_SHIFT,
				static_cast<int32_t>(center.y) >> CHUNK_SIZE_SHIFT));

			// Use manhattan distance for diamond pattern
			float distance = static_cast<float>(pos.manhattanDistance(viewCenter));

			// Adjust priority based on zoom (closer zoom = higher priority for nearby chunks)
			float zoom = camera->getZoom();
			float zoomFactor = 1.0f / (zoom + 0.1f); // Prevent division by zero

			// Lower values = higher priority
			return distance * zoomFactor;
		}

		int ChunkLoader::getEffectiveLoadDistance() const
		{
			if (!config.zoomAwareLoading || !camera)
				return config.loadDistance;

			float zoom = camera->getZoom();
			float adjustedDistance = config.loadDistance * (1.0f - config.zoomLoadMultiplier * (1.0f - 1.0f / zoom));
			return std::max(1, static_cast<int>(adjustedDistance));
		}

		bool ChunkLoader::shouldLoadChunk(const ChunkPos& pos) const
		{
			// Check if already loaded or in process
			{
				LockGuard lock(stateMutex);
				auto it = chunkStates.find(pos);
				if (it != chunkStates.end() &&
					(it->second.state == ChunkState::LOADED ||
					 it->second.state == ChunkState::LOADING ||
					 it->second.state == ChunkState::GENERATING))
				{
					return false;
				}
			}

			// Check if within load distance
			if (!camera) return false;

			glm::vec2 center = camera->getTarget();
			ChunkPos viewCenter(static_cast<int32_t>(center.x) >> CHUNK_SIZE_SHIFT,
								static_cast<int32_t>(camera->getViewY()) >> CHUNK_SIZE_SHIFT,
								static_cast<int32_t>(center.y) >> CHUNK_SIZE_SHIFT);

			return pos.manhattanDistance(viewCenter) <= getEffectiveLoadDistance();
		}

		bool ChunkLoader::shouldUnloadChunk(const ChunkPos& pos) const
		{
			if (!camera) return true;

			glm::vec2 center = camera->getTarget();
			ChunkPos viewCenter(static_cast<int32_t>(center.x) >> CHUNK_SIZE_SHIFT,
								static_cast<int32_t>(camera->getViewY()) >> CHUNK_SIZE_SHIFT,
								static_cast<int32_t>(center.y) >> CHUNK_SIZE_SHIFT);

			return pos.manhattanDistance(viewCenter) > config.unloadDistance;
		}

		std::vector<ChunkPos> ChunkLoader::getChunksInDiamond(const ChunkPos& center, int radius) const
		{
			std::vector<ChunkPos> chunks;
			chunks.reserve((radius * 2 + 1) * (radius * 2 + 1) * config.verticalLoadDistance);

			// Diamond pattern for X-Z plane
			for (int dx = -radius; dx <= radius; ++dx)
			{
				for (int dz = -radius; dz <= radius; ++dz)
				{
					// Manhattan distance check for diamond shape
					if (std::abs(dx) + std::abs(dz) <= radius)
					{
						// Add chunks for vertical range
						for (int dy = -config.verticalLoadDistance / 2;
							 dy <= config.verticalLoadDistance / 2; ++dy)
						{
							chunks.emplace_back(center.pos.x + dx,
												center.pos.y + dy,
												center.pos.z + dz);
						}
					}
				}
			}

			return chunks;
		}

		void ChunkLoader::enforceMemoryLimits()
		{
			size_t loadedCount = getLoadedChunkCount();
			if (loadedCount <= config.maxLoadedChunks) return;

			// Get chunks sorted by distance from view
			std::vector<std::pair<ChunkPos, float>> chunksWithDistance;

			{
				LockGuard lock(stateMutex);
				for (const auto& pair : chunkStates)
				{
					if (pair.second.state == ChunkState::LOADED)
					{
						float priority = calculatePriority(pair.first);
						chunksWithDistance.emplace_back(pair.first, priority);
					}
				}
			}

			// Sort by distance (highest priority value = furthest)
			std::sort(chunksWithDistance.begin(), chunksWithDistance.end(),
					  [](const auto& a, const auto& b) { return a.second > b.second; });

			// Unload furthest chunks
			size_t toUnload = loadedCount - config.maxLoadedChunks;
			for (size_t i = 0; i < std::min(toUnload, chunksWithDistance.size()); ++i)
			{
				queueLoadRequest(chunksWithDistance[i].first, true);
			}
		}

		// Public interface methods
		void ChunkLoader::loadChunk(const ChunkPos& pos, bool immediate)
		{
			if (immediate)
			{
				processLoadRequest(pos);
			}
			else
			{
				queueLoadRequest(pos, false);
			}
		}

		void ChunkLoader::unloadChunk(const ChunkPos& pos)
		{
			queueLoadRequest(pos, true);
		}

		ChunkLoader::ChunkState ChunkLoader::getChunkState(const ChunkPos& pos) const
		{
			LockGuard lock(stateMutex);
			auto it = chunkStates.find(pos);
			return it != chunkStates.end() ? it->second.state : ChunkState::UNLOADED;
		}

		bool ChunkLoader::isChunkLoaded(const ChunkPos& pos) const
		{
			return getChunkState(pos) == ChunkState::LOADED;
		}

		void ChunkLoader::pauseLoading()
		{
			isPaused.Store(true);
		}

		void ChunkLoader::resumeLoading()
		{
			isPaused.Store(false);
		}

		void ChunkLoader::clearAll()
		{
			// Pause loading first
			bool wasPaused = isPaused.Load();
			isPaused.Store(true);

			// Wait for all tasks to complete
			if (threadPool)
			{
				// Submit empty task to flush queue
				threadPool->SubmitTask([]() {});
			}

			// Clear all chunks from storage
			std::vector<ChunkPos> allChunks;
			{
				LockGuard lock(stateMutex);
				for (const auto& pair : chunkStates)
				{
					allChunks.push_back(pair.first);
				}
			}

			for (const ChunkPos& pos : allChunks)
			{
				storage->removeChunk(pos);
			}

			// Clear state tracking
			{
				LockGuard lock(stateMutex);
				chunkStates.clear();
			}

			// Clear request queue
			{
				LockGuard lock(requestMutex);
				std::priority_queue<LoadRequest> empty;
				pendingRequests.swap(empty);
			}

			// Reset statistics
			stats.chunksLoaded.Store(0);
			stats.chunksUnloaded.Store(0);
			stats.chunksInQueue.Store(0);

			// Restore pause state
			isPaused.Store(wasPaused);
		}

		void ChunkLoader::preloadArea(const ChunkPos& center, int radius)
		{
			std::vector<ChunkPos> chunks = getChunksInDiamond(center, radius);

			for (const ChunkPos& pos : chunks)
			{
				if (!storage->hasChunk(pos))
				{
					queueLoadRequest(pos, false);
				}
			}
		}

		ChunkLoader::StatsSnapshot ChunkLoader::getStatsSnapshot()
		{
			StatsSnapshot snapshot;
			snapshot.chunksLoaded = stats.chunksLoaded.Load();
			snapshot.chunksUnloaded = stats.chunksUnloaded.Load();
			snapshot.chunksGenerated = stats.chunksGenerated.Load();
			snapshot.chunksInQueue = stats.chunksInQueue.Load();
			snapshot.averageLoadTime = stats.averageLoadTime.Load();
			snapshot.averageGenerateTime = stats.averageGenerateTime.Load();
			return snapshot;
		}


		size_t ChunkLoader::getLoadedChunkCount() const
		{
			size_t count = 0;
			LockGuard lock(stateMutex);
			for (const auto& pair : chunkStates)
			{
				if (pair.second.state == ChunkState::LOADED)
				{
					count++;
				}
			}
			return count;
		}

		size_t ChunkLoader::getQueuedChunkCount() const
		{
			return stats.chunksInQueue.Load();
		}

	} // namespace World

} // namespace VoxelEngine