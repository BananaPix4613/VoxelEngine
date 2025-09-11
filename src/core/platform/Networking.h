#pragma once
#include <string>
#include <memory>
#include <vector>
#include <functional>
#include <cstdint>

namespace VoxelEngine
{

	// Forward declarations
	class Buffer;
	class NetworkMessage;

	enum class NetworkProtocol
	{
		TCP,
		UDP
	};

	enum class ConnectionState
	{
		Disconnected,
		Connecting,
		Connected,
		Reconnecting,
		Failed
	};

	enum class NetworkResult
	{
		Success,
		Failed,
		Timeout,
		ConnectionLost,
		InvalidData,
		BufferFull
	};

	struct NetworkEndpoint
	{
		std::string address;
		uint16_t port;
		NetworkProtocol protocol;

		NetworkEndpoint(const std::string& addr = "", uint16_t p = 0, NetworkProtocol proto = NetworkProtocol::TCP)
			: address(addr), port(p), protocol(proto)
		{
		}
	};

	struct NetworkStats
	{
		uint64_t bytesSent = 0;
		uint64_t bytesReceived = 0;
		uint64_t packetsSent = 0;
		uint64_t packetsReceived = 0;
		uint64_t packetsLost = 0;
		float latency = 0.0f;
		float bandwidth = 0.0f;
	};

	// Callback function types
	using OnConnectedCallback = std::function<void(uint32_t clientId)>;
	using OnDisconnectedCallback = std::function<void(uint32_t clientId)>;
	using OnDataReceivedCallback = std::function<void(uint32_t clientId, const std::vector<uint8_t>& data)>;
	using OnErrorCallback = std::function<void(NetworkResult error, const std::string& message)>;

	class NetworkClient
	{
	public:
		NetworkClient();
		~NetworkClient();

		// Connection management
		NetworkResult Connect(const NetworkEndpoint& endpoint, uint32_t timeoutMs = 5000);
		void Disconnect();
		bool IsConnected() const;
		ConnectionState GetConnectionState() const;

		// Data transmission
		NetworkResult Send(const std::vector<uint8_t>& data);
		NetworkResult Send(const NetworkMessage& message);
		NetworkResult SendReliable(const std::vector<uint8_t>& data);

		// Receiving data (polling mode)
		NetworkResult Receive(std::vector<uint8_t>& data);
		NetworkResult Receive(NetworkMessage& message);

		// Callback-based receiving
		void SetOnConnectedCallback(OnConnectedCallback callback);
		void SetOnDisconnectedCallback(OnDisconnectedCallback callback);
		void SetOnDataReceivedCallback(OnDataReceivedCallback callback);
		void SetOnErrorCallback(OnErrorCallback callback);

		// Network statistics
		NetworkStats GetStats() const;
		float GetLatency() const;

		// Configuration
		void SetTimeout(uint32_t timeoutMs);
		void SetBufferSize(size_t size);
		void EnableEncryption(bool enable);

		// Update (call each frame)
		void Update();

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

	class NetworkServer
	{
	public:
		NetworkServer();
		~NetworkServer();

		// Server management
		NetworkResult Start(const NetworkEndpoint& endpoint, uint32_t maxClients = 100);
		void Stop();
		bool IsRunning() const;

		// Client management
		void DisconnectClient(uint32_t clientId);
		std::vector<uint32_t> GetConnectedClients() const;
		uint32_t GetClientCount() const;
		NetworkEndpoint GetClientEndpoint(uint32_t clientId) const;

		// Data transmission
		NetworkResult SendToClient(uint32_t clientId, const std::vector<uint8_t>& data);
		NetworkResult SendToClient(uint32_t clientId, const NetworkMessage& message);
		NetworkResult SendToAll(const std::vector<uint8_t>& data);
		NetworkResult SendToAll(const NetworkMessage& message);
		NetworkResult SendToAllExcept(uint32_t excludeClientId, const std::vector<uint8_t>& data);

		// Callbacks
		void SetOnClientConnectedCallback(OnConnectedCallback callback);
		void SetOnClientDisconnectedCallback(OnDisconnectedCallback callback);
		void SetOnDataReceivedCallback(OnDataReceivedCallback callback);
		void SetOnErrorCallback(OnErrorCallback callback);

		// Network statistics
		NetworkStats GetStats() const;
		NetworkStats GetClientStats(uint32_t clientId) const;

		// Configuration
		void SetMaxClients(uint32_t maxClients);
		void SetTimeout(uint32_t timeoutMs);
		void SetBufferSize(size_t size);
		void EnableEncryption(bool enable);

		// Update (call each frame)
		void Update();

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

	class NetworkMessage
	{
	public:
		enum class Type : uint8_t
		{
			UserData = 0,
			Ping,
			Pong,
			KeepAlive,
			Disconnect,
			Custom = 100
		};

		NetworkMessage(Type type = Type::UserData);
		~NetworkMessage();

		// Message type
		Type GetType() const;
		void SetType(Type type);

		// Data serialization
		void WriteUInt8(uint8_t value);
		void WriteUInt16(uint16_t value);
		void WriteUInt32(uint32_t value);
		void WriteUInt64(uint64_t value);
		void WriteFloat(float value);
		void WriteDouble(double value);
		void WriteString(const std::string& value);
		void WriteBytes(const std::vector<uint8_t>& data);

		// Data deserialization
		uint8_t ReadUInt8();
		uint16_t ReadUInt16();
		uint32_t ReadUInt32();
		uint64_t ReadUInt64();
		float ReadFloat();
		double ReadDouble();
		std::string ReadString();
		std::vector<uint8_t> ReadBytes(size_t count);

		// Buffer management
		const std::vector<uint8_t>& GetBuffer() const;
		void SetBuffer(const std::vector<uint8_t>& buffer);
		size_t GetSize() const;
		void Clear();
		void Reset(); // Reset read position

		// Validation
		bool IsValid() const;
		bool HasMoreData() const;

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

	// Utility class for network operations
	class NetworkUtil
	{
	public:
		// Address resolution
		static std::vector<std::string> ResolveHostname(const std::string& hostname);
		static bool IsValidIPAddress(const std::string& address);
		static bool IsLocalAddress(const std::string& address);

		// Network interface information
		static std::vector<std::string> GetLocalIPAddresses();
		static std::string GetLocalHostname();

		// Port utilities
		static bool IsPortAvailable(uint16_t port, NetworkProtocol protocol = NetworkProtocol::TCP);
		static uint16_t FindAvailablePort(uint16_t startPort = 8000, NetworkProtocol protocol = NetworkProtocol::TCP);

		// Data compression/decompression
		static std::vector<uint8_t> Compress(const std::vector<uint8_t>& data);
		static std::vector<uint8_t> Decompress(const std::vector<uint8_t>& compressedData);

		// Encryption/decryption (basic XOR for now)
		static std::vector<uint8_t> Encrypt(const std::vector<uint8_t>& data, const std::string& key);
		static std::vector<uint8_t> Decrypt(const std::vector<uint8_t>& encryptedData, const std::string& key);
	};

	// Network manager singleton
	class NetworkManager
	{
	public:
		static NetworkManager& Get();

		void Initialize();
		void Shutdown();
		void Update();

		// Factory methods
		std::unique_ptr<NetworkClient> CreateClient();
		std::unique_ptr<NetworkServer> CreateServer();

		// Global configuration
		void SetGlobalTimeout(uint32_t timeoutMs);
		void SetGlobalBufferSize(size_t size);
		void EnableGlobalEncryption(bool enable);

		// Network discovery
		struct NetworkService
		{
			std::string name;
			NetworkEndpoint endpoint;
			std::string description;
			uint64_t lastSeen;
		};

		void StartServiceDiscovery();
		void StopServiceDiscovery();
		void AdvertiseService(const std::string& name, const NetworkEndpoint& endpoint, const std::string& description = "");
		std::vector<NetworkService> GetDiscoveredServices() const;

	private:
		NetworkManager() = default;
		~NetworkManager() = default;

		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

} // namespace VoxelEngine