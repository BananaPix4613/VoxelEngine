#include "Networking.h"
#include "Platform.h"
#include "Threading.h"
#include <chrono>
#include <algorithm>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <map>

#define _WINSOCK_DEPRECATED_NO_WARNINGS

// Platform-specific includes
#ifdef VOXEL_PLATFORM_WINDOWS
#include <WinSock2.h>
#include <WS2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
typedef int socklen_t;
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
typedef int SOCKET;
#define INVALID_SOCKET -1
#define SOCKET_ERROR -1
#define closesocket close
#endif

namespace VoxelEngine
{

	namespace
	{
		// Helper function to initialize sockets on Windows
		void InitializeSockets()
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			static bool initialized = false;
			if (!initialized)
			{
				WSADATA wsaData;
				WSAStartup(MAKEWORD(2, 2), &wsaData);
				initialized = true;
			}
#endif
		}

		void CleanupSockets()
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			WSACleanup();
#endif
		}

		// Convert NetworkResult to string for logging
		std::string NetworkResultToString(NetworkResult result)
		{
			switch (result)
			{
				case NetworkResult::Success: return "Success";
				case NetworkResult::Failed: return "Failed";
				case NetworkResult::Timeout: return "Timeout";
				case NetworkResult::ConnectionLost: return "ConnectionLost";
				case NetworkResult::InvalidData: return "InvalidData";
				case NetworkResult::BufferFull: return "BufferFull";
				default: return "Unknown";
			}
		}

		// Set socket to non-blocking mode
		bool SetSocketNonBlocking(SOCKET socket)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			u_long mode = 1;
			return ioctlsocket(socket, FIONBIO, &mode) == 0;
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			int flags = fcntl(socket, F_GETFL, 0);
			return fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
		}

		// Get last socket error
		int GetLastSocketError()
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			return WSAGetLastError();
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			return errno;
#endif
		}

		// Check if error indicates operation would block
		bool WouldBlock(int error)
		{
#ifdef VOXEL_PLATFORM_WINDOWS
			return error == WSAEWOULDBLOCK;
#elif defined(VOXEL_PLATFORM_MACOS) || defined(VOXEL_PLATFORM_LINUX)
			return error == EWOULDBLOCK || error == EAGAIN;
#endif
		}
	}

	// NetworkMessage Implementation
	class NetworkMessage::Impl
	{
	public:
		Type type = Type::UserData;
		std::vector<uint8_t> buffer;
		size_t readPosition = 0;
		
		void WriteData(const void* data, size_t size)
		{
			const uint8_t* bytes = static_cast<const uint8_t*>(data);
			buffer.insert(buffer.end(), bytes, bytes + size);
		}

		template<typename T>
		void ReadData(T& value)
		{
			if (readPosition + sizeof(T) > buffer.size())
			{
				throw std::runtime_error("Attempt to read beyond buffer bounds");
			}

			std::memcpy(&value, buffer.data() + readPosition, sizeof(T));
			readPosition += sizeof(T);
		}
	};

	NetworkMessage::NetworkMessage(Type type) : m_impl(std::make_unique<Impl>())
	{
		m_impl->type = type;
		WriteUInt8(static_cast<uint8_t>(type));
	}

	NetworkMessage::~NetworkMessage() = default;

	NetworkMessage::Type NetworkMessage::GetType() const
	{
		return m_impl->type;
	}

	void NetworkMessage::SetType(Type type)
	{
		m_impl->type = type;
		if (!m_impl->buffer.empty())
		{
			m_impl->buffer[0] = static_cast<uint8_t>(type);
		}
	}

	void NetworkMessage::WriteUInt8(uint8_t value)
	{
		m_impl->WriteData(&value, sizeof(value));
	}

	void NetworkMessage::WriteUInt16(uint16_t value)
	{
		// Convert to network byte order
		uint16_t networkValue = htons(value);
		m_impl->WriteData(&networkValue, sizeof(networkValue));
	}

	void NetworkMessage::WriteUInt32(uint32_t value)
	{
		uint32_t networkValue = htonl(value);
		m_impl->WriteData(&networkValue, sizeof(networkValue));
	}

	void NetworkMessage::WriteUInt64(uint64_t value)
	{
		// Split into two 32-bit values for proper byte order conversion
		WriteUInt32(static_cast<uint32_t>(value >> 32));
		WriteUInt32(static_cast<uint32_t>(value & 0xFFFFFFFF));
	}

	void NetworkMessage::WriteFloat(float value)
	{
		static_assert(sizeof(float) == 4, "Float must be 4 bytes");
		uint32_t intValue;
		std::memcpy(&intValue, &value, sizeof(intValue));
		WriteUInt32(intValue);
	}

	void NetworkMessage::WriteDouble(double value)
	{
		static_assert(sizeof(double) == 8, "Double must be 8 bytes");
		uint64_t intValue;
		std::memcpy(&intValue, &value, sizeof(intValue));
		WriteUInt64(intValue);
	}

	void NetworkMessage::WriteString(const std::string& value)
	{
		WriteUInt32(static_cast<uint32_t>(value.length()));
		if (!value.empty())
		{
			m_impl->WriteData(value.data(), value.length());
		}
	}

	void NetworkMessage::WriteBytes(const std::vector<uint8_t>& data)
	{
		WriteUInt32(static_cast<uint32_t>(data.size()));
		if (!data.empty())
		{
			m_impl->WriteData(data.data(), data.size());
		}
	}

	uint8_t NetworkMessage::ReadUInt8()
	{
		uint8_t value;
		m_impl->ReadData(value);
		return value;
	}

	uint16_t NetworkMessage::ReadUInt16()
	{
		uint16_t networkValue;
		m_impl->ReadData(networkValue);
		return ntohs(networkValue);
	}

	uint32_t NetworkMessage::ReadUInt32()
	{
		uint32_t networkValue;
		m_impl->ReadData(networkValue);
		return ntohl(networkValue);
	}

	uint64_t NetworkMessage::ReadUInt64()
	{
		uint32_t high = ReadUInt32();
		uint32_t low = ReadUInt32();
		return (static_cast<uint64_t>(high) << 32) | low;
	}

	float NetworkMessage::ReadFloat()
	{
		uint32_t intValue = ReadUInt32();
		float value;
		std::memcpy(&value, &intValue, sizeof(value));
		return value;
	}

	double NetworkMessage::ReadDouble()
	{
		uint64_t intValue = ReadUInt64();
		double value;
		std::memcpy(&value, &intValue, sizeof(value));
		return value;
	}

	std::string NetworkMessage::ReadString()
	{
		uint32_t length = ReadUInt32();
		if (length == 0) return "";

		if (m_impl->readPosition + length > m_impl->buffer.size())
		{
			throw std::runtime_error("Attempt to read beyond buffer bounds");
		}

		std::string value(reinterpret_cast<const char*>(m_impl->buffer.data() + m_impl->readPosition), length);
		m_impl->readPosition += length;
		return value;
	}

	std::vector<uint8_t> NetworkMessage::ReadBytes(size_t count)
	{
		if (count == 0)
		{
			count = ReadUInt32();
		}

		if (m_impl->readPosition + count > m_impl->buffer.size())
		{
			throw std::runtime_error("Attempt to read beyond buffer bounds");
		}

		std::vector<uint8_t> data(m_impl->buffer.begin() + m_impl->readPosition,
								  m_impl->buffer.begin() + m_impl->readPosition + count);
		m_impl->readPosition += count;
		return data;
	}

	const std::vector<uint8_t>& NetworkMessage::GetBuffer() const
	{
		return m_impl->buffer;
	}

	void NetworkMessage::SetBuffer(const std::vector<uint8_t>& buffer)
	{
		m_impl->buffer = buffer;
		m_impl->readPosition = 0;
		if (!buffer.empty())
		{
			m_impl->type = static_cast<Type>(buffer[0]);
			m_impl->readPosition = 1; // Skip type byte
		}
	}

	size_t NetworkMessage::GetSize() const
	{
		return m_impl->buffer.size();
	}

	void NetworkMessage::Clear()
	{
		m_impl->buffer.clear();
		m_impl->readPosition = 0;
		WriteUInt8(static_cast<uint8_t>(m_impl->type));
	}

	void NetworkMessage::Reset()
	{
		m_impl->readPosition = 1; // Skip type byte
	}

	bool NetworkMessage::IsValid() const
	{
		return !m_impl->buffer.empty() && m_impl->buffer[0] <= static_cast<uint8_t>(Type::Custom);
	}

	bool NetworkMessage::HasMoreData() const
	{
		return m_impl->readPosition < m_impl->buffer.size();
	}

	// NetworkClient Implementation
	class NetworkClient::Impl
	{
	public:
		SOCKET socket = INVALID_SOCKET;
		NetworkEndpoint endpoint;
		ConnectionState state = ConnectionState::Disconnected;
		NetworkStats stats;

		// Configuration
		uint32_t timeoutMs = 5000;
		size_t bufferSize = 65536;
		bool encryptionEnabled = false;

		// Callbacks
		OnConnectedCallback onConnected;
		OnDisconnectedCallback onDisconnected;
		OnDataReceivedCallback onDataReceived;
		OnErrorCallback onError;

		// Threading and synchronization
		Mutex stateMutex;
		ThreadSafeQueue<std::vector<uint8_t>> incomingMessages;
		Mutex messageQueueMutex;

		// Connection timing
		std::chrono::steady_clock::time_point lastPingTime;
		std::chrono::steady_clock::time_point connectStartTime;

		void UpdateStats(size_t bytes, bool sent)
		{
			if (sent)
			{
				stats.bytesSent += bytes;
				stats.packetsSent++;
			}
			else
			{
				stats.bytesReceived += bytes;
				stats.packetsReceived++;
			}
		}

		void SetState(ConnectionState newState)
		{
			LockGuard lock(stateMutex);
			state = newState;
		}

		void CloseSocket()
		{
			if (socket != INVALID_SOCKET)
			{
				closesocket(socket);
				socket = INVALID_SOCKET;
			}
		}

		NetworkResult CreateSocket()
		{
			socket = ::socket(AF_INET, endpoint.protocol == NetworkProtocol::TCP ? SOCK_STREAM : SOCK_DGRAM, 0);
			if (socket == INVALID_SOCKET)
			{
				return NetworkResult::Failed;
			}

			if (!SetSocketNonBlocking(socket))
			{
				CloseSocket();
				return NetworkResult::Failed;
			}

			return NetworkResult::Success;
		}
	};

	NetworkClient::NetworkClient() : m_impl(std::make_unique<Impl>())
	{
		InitializeSockets();
	}

	NetworkClient::~NetworkClient()
	{
		Disconnect();
	}

	NetworkResult NetworkClient::Connect(const NetworkEndpoint& endpoint, uint32_t timeoutMs)
	{
		if (m_impl->state == ConnectionState::Connected)
		{
			return NetworkResult::Success;
		}

		m_impl->endpoint = endpoint;
		m_impl->timeoutMs = timeoutMs;

		if (m_impl->CreateSocket() != NetworkResult::Success)
		{
			return NetworkResult::Failed;
		}

		// Set up address structure
		sockaddr_in addr;
		memset(&addr, 0, sizeof(addr));
		addr.sin_family = AF_INET;
		addr.sin_port = htons(endpoint.port);

		if (inet_pton(AF_INET, endpoint.address.c_str(), &addr.sin_addr) <= 0)
		{
			// Try to resolve hostname
			auto addresses = NetworkUtil::ResolveHostname(endpoint.address);
			if (addresses.empty())
			{
				m_impl->CloseSocket();
				return NetworkResult::Failed;
			}
			inet_pton(AF_INET, addresses[0].c_str(), &addr.sin_addr);
		}

		// Attempt connection
		m_impl->SetState(ConnectionState::Connecting);
		m_impl->connectStartTime = std::chrono::steady_clock::now();

		int result = connect(m_impl->socket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
		if (result == 0)
		{
			// Connected immediately
			m_impl->SetState(ConnectionState::Connected);
			if (m_impl->onConnected)
			{
				m_impl->onConnected(0);
			}
			return NetworkResult::Success;
		}

		int error = GetLastSocketError();
		if (!WouldBlock(error))
		{
			m_impl->CloseSocket();
			m_impl->SetState(ConnectionState::Failed);
			return NetworkResult::Failed;
		}

		// Connection is in progress
		return NetworkResult::Success;
	}

	void NetworkClient::Disconnect()
	{
		if (m_impl->socket != INVALID_SOCKET)
		{
			if (m_impl->state == ConnectionState::Connected && m_impl->onDisconnected)
			{
				m_impl->onDisconnected(0);
			}

			m_impl->CloseSocket();
			m_impl->SetState(ConnectionState::Disconnected);
		}
	}

	bool NetworkClient::IsConnected() const
	{
		LockGuard lock(m_impl->stateMutex);
		return m_impl->state == ConnectionState::Connected;
	}

	ConnectionState NetworkClient::GetConnectionState() const
	{
		LockGuard lock(m_impl->stateMutex);
		return m_impl->state;
	}

	NetworkResult NetworkClient::Send(const std::vector<uint8_t>& data)
	{
		if (!IsConnected() || data.empty())
		{
			return NetworkResult::Failed;
		}

		const char* buffer = reinterpret_cast<const char*>(data.data());
		size_t totalSent = 0;

		while (totalSent < data.size())
		{
			int sent = send(m_impl->socket, buffer + totalSent,
							static_cast<int>(data.size() - totalSent), 0);

			if (sent == SOCKET_ERROR)
			{
				int error = GetLastSocketError();
				if (WouldBlock(error))
				{
					continue;
				}

				if (m_impl->onError)
				{
					m_impl->onError(NetworkResult::ConnectionLost, "Send failed");
				}
				return NetworkResult::ConnectionLost;
			}

			totalSent += sent;
		}

		m_impl->UpdateStats(data.size(), true);
		return NetworkResult::Success;
	}

	NetworkResult NetworkClient::Send(const NetworkMessage& message)
	{
		return Send(message.GetBuffer());
	}

	NetworkResult NetworkClient::SendReliable(const std::vector<uint8_t>& data)
	{
		// For TCP, all sends are reliable. For UDP, we would implement acknowledgment
		return Send(data);
	}

	NetworkResult NetworkClient::Receive(std::vector<uint8_t>& data)
	{
		if (!IsConnected())
		{
			return NetworkResult::Failed;
		}

		data.resize(m_impl->bufferSize);
		int received = recv(m_impl->socket, reinterpret_cast<char*>(data.data()),
							static_cast<int>(data.size()), 0);

		if (received == SOCKET_ERROR)
		{
			int error = GetLastSocketError();
			if (WouldBlock(error))
			{
				data.clear();
				return NetworkResult::Success; // No data available
			}
			
			data.clear();
			return NetworkResult::ConnectionLost;
		}

		if (received == 0)
		{
			// Connection closed
			data.clear();
			return NetworkResult::ConnectionLost;
		}

		data.resize(received);
		m_impl->UpdateStats(received, false);
		return NetworkResult::Success;
	}

	NetworkResult NetworkClient::Receive(NetworkMessage& message)
	{
		std::vector<uint8_t> data;
		NetworkResult result = Receive(data);
		if (result == NetworkResult::Success && !data.empty())
		{
			message.SetBuffer(data);
		}
		return result;
	}

	void NetworkClient::SetOnConnectedCallback(OnConnectedCallback callback)
	{
		m_impl->onConnected = callback;
	}

	void NetworkClient::SetOnDisconnectedCallback(OnDisconnectedCallback callback)
	{
		m_impl->onDisconnected = callback;
	}

	void NetworkClient::SetOnDataReceivedCallback(OnDataReceivedCallback callback)
	{
		m_impl->onDataReceived = callback;
	}

	void NetworkClient::SetOnErrorCallback(OnErrorCallback callback)
	{
		m_impl->onError = callback;
	}

	NetworkStats NetworkClient::GetStats() const
	{
		return m_impl->stats;
	}

	float NetworkClient::GetLatency() const
	{
		return m_impl->stats.latency;
	}

	void NetworkClient::SetTimeout(uint32_t timeoutMs)
	{
		m_impl->timeoutMs = timeoutMs;
	}

	void NetworkClient::SetBufferSize(size_t size)
	{
		m_impl->bufferSize = size;
	}

	void NetworkClient::EnableEncryption(bool enable)
	{
		m_impl->encryptionEnabled = enable;
	}

	void NetworkClient::Update()
	{
		if (m_impl->state == ConnectionState::Connecting)
		{
			// Check if connection completed
			fd_set writeSet;
			FD_ZERO(&writeSet);
			FD_SET(m_impl->socket, &writeSet);

			timeval timeout;
			timeout.tv_sec = 0;
			timeout.tv_usec = 0;

			int result = select(static_cast<int>(m_impl->socket + 1), nullptr, &writeSet, nullptr, &timeout);
			if (result > 0)
			{
				// Check if connection succeeded
				int error;
				socklen_t len = sizeof(error);
				if (getsockopt(m_impl->socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &len) == 0 && error == 0)
				{
					m_impl->SetState(ConnectionState::Connected);
					if (m_impl->onConnected)
					{
						m_impl->onConnected(0);
					}
				}
				else
				{
					m_impl->CloseSocket();
					m_impl->SetState(ConnectionState::Failed);
					if (m_impl->onError)
					{
						m_impl->onError(NetworkResult::Failed, "Connection failed");
					}
				}
			}
			else if (std::chrono::steady_clock::now() - m_impl->connectStartTime >
					 std::chrono::milliseconds(m_impl->timeoutMs))
			{
				// Connection timed out
				m_impl->CloseSocket();
				m_impl->SetState(ConnectionState::Failed);
				if (m_impl->onError)
				{
					m_impl->onError(NetworkResult::Timeout, "Connection timed out");
				}
			}
		}

		// Process incoming data if connected
		if (IsConnected())
		{
			std::vector<uint8_t> data;
			NetworkResult result = Receive(data);
			if (result == NetworkResult::Success && !data.empty())
			{
				if (m_impl->onDataReceived)
				{
					m_impl->onDataReceived(0, data);
				}
			}
			else if (result == NetworkResult::ConnectionLost)
			{
				Disconnect();
			}
		}
	}

	// NetworkServer Implementation
	class NetworkServer::Impl
	{
	public:
		SOCKET listenSocket = INVALID_SOCKET;
		NetworkEndpoint endpoint;
		bool running = false;
		uint32_t maxClients = 100;
		uint32_t timeoutMs = 5000;
		size_t bufferSize = 65536;
		bool encryptionEnabled = false;

		struct ClientInfo
		{
			SOCKET socket;
			NetworkEndpoint endpoint;
			NetworkStats stats;
			std::chrono::steady_clock::time_point lastActivity;
		};

		std::map<uint32_t, ClientInfo> clients;
		uint32_t nextClientId = 1;
		Mutex clientsMutex;

		NetworkStats serverStats;

		// Callbacks
		OnConnectedCallback onClientConnected;
		OnDisconnectedCallback onClientDisconnected;
		OnDataReceivedCallback onDataReceived;
		OnErrorCallback onError;

		uint32_t AddClient(SOCKET socket, const sockaddr_in& addr)
		{
			LockGuard lock(clientsMutex);

			if (clients.size() >= maxClients)
			{
				closesocket(socket);
				return 0;
			}

			ClientInfo info;
			info.socket = socket;
			info.endpoint.address = inet_ntoa(addr.sin_addr);
			info.endpoint.port = ntohs(addr.sin_port);
			info.endpoint.protocol = endpoint.protocol;
			info.lastActivity = std::chrono::steady_clock::now();

			uint32_t clientId = nextClientId++;
			clients[clientId] = info;

			return clientId;
		}

		void RemoveClient(uint32_t clientId)
		{
			LockGuard lock(clientsMutex);
			auto it = clients.find(clientId);
			if (it != clients.end())
			{
				closesocket(it->second.socket);
				clients.erase(it);
			}
		}

		void CloseListenSocket()
		{
			if (listenSocket != INVALID_SOCKET)
			{
				closesocket(listenSocket);
				listenSocket = INVALID_SOCKET;
			}
		}
	};

	NetworkServer::NetworkServer() : m_impl(std::make_unique<Impl>())
	{
		InitializeSockets();
	}

	NetworkServer::~NetworkServer()
	{
		Stop();
	}

	NetworkResult NetworkServer::Start(const NetworkEndpoint& endpoint, uint32_t maxClients)
	{
		if (m_impl->running)
		{
			return NetworkResult::Success;
		}

		m_impl->endpoint = endpoint;
		m_impl->maxClients = maxClients;

		// Create listen socket
		m_impl->listenSocket = socket(AF_INET,
									  endpoint.protocol == NetworkProtocol::TCP ? SOCK_STREAM : SOCK_DGRAM, 0);

		if (m_impl->listenSocket == INVALID_SOCKET)
		{
			return NetworkResult::Failed;
		}

		// Set socket options
		int reuse = 1;
		setsockopt(m_impl->listenSocket, SOL_SOCKET, SO_REUSEADDR,
				   reinterpret_cast<char*>(&reuse), sizeof(reuse));

		if (!SetSocketNonBlocking(m_impl->listenSocket))
		{
			m_impl->CloseListenSocket();
			return NetworkResult::Failed;
		}

		// Bind to address
		sockaddr_in addr;
		memset(&addr, 0, sizeof(addr));
		addr.sin_family = AF_INET;
		addr.sin_port = htons(endpoint.port);

		if (endpoint.address.empty() || endpoint.address == "0.0.0.0")
		{
			addr.sin_addr.s_addr = INADDR_ANY;
		}
		else
		{
			inet_pton(AF_INET, endpoint.address.c_str(), &addr.sin_addr);
		}

		if (bind(m_impl->listenSocket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR)
		{
			m_impl->CloseListenSocket();
			return NetworkResult::Failed;
		}

		// Start listening (TCP only)
		if (endpoint.protocol == NetworkProtocol::TCP)
		{
			if (listen(m_impl->listenSocket, SOMAXCONN) == SOCKET_ERROR)
			{
				m_impl->CloseListenSocket();
				return NetworkResult::Failed;
			}
		}

		m_impl->running = true;
		return NetworkResult::Success;
	}

	void NetworkServer::Stop()
	{
		if (!m_impl->running)
		{
			return;
		}

		m_impl->running = false;

		// Disconnect all clients
		std::vector<uint32_t> clientIds = GetConnectedClients();
		for (uint32_t clientId : clientIds)
		{
			DisconnectClient(clientId);
		}

		m_impl->CloseListenSocket();
	}

	bool NetworkServer::IsRunning() const
	{
		return m_impl->running;
	}

	void NetworkServer::DisconnectClient(uint32_t clientId)
	{
		if (m_impl->onClientDisconnected)
		{
			m_impl->onClientDisconnected(clientId);
		}

		m_impl->RemoveClient(clientId);
	}

	std::vector<uint32_t> NetworkServer::GetConnectedClients() const
	{
		LockGuard lock(m_impl->clientsMutex);
		std::vector<uint32_t> clientIds;
		for (const auto& pair : m_impl->clients)
		{
			clientIds.push_back(pair.first);
		}
		return clientIds;
	}

	uint32_t NetworkServer::GetClientCount() const
	{
		LockGuard lock(m_impl->clientsMutex);
		return static_cast<uint32_t>(m_impl->clients.size());
	}

	NetworkEndpoint NetworkServer::GetClientEndpoint(uint32_t clientId) const
	{
		LockGuard lock(m_impl->clientsMutex);
		auto it = m_impl->clients.find(clientId);
		return it != m_impl->clients.end() ? it->second.endpoint : NetworkEndpoint{};
	}

	NetworkResult NetworkServer::SendToClient(uint32_t clientId, const std::vector<uint8_t>& data)
	{
		LockGuard lock(m_impl->clientsMutex);
		auto it = m_impl->clients.find(clientId);
		if (it == m_impl->clients.end() || data.empty())
		{
			return NetworkResult::Failed;
		}

		const char* buffer = reinterpret_cast<const char*>(data.data());
		size_t totalSent = 0;

		while (totalSent < data.size())
		{
			int sent = send(it->second.socket, buffer + totalSent,
							static_cast<int>(data.size() - totalSent), 0);

			if (sent == SOCKET_ERROR)
			{
				int error = GetLastSocketError();
				if (WouldBlock(error))
				{
					continue;
				}

				// Client disconnected
				DisconnectClient(clientId);
				return NetworkResult::ConnectionLost;
			}

			totalSent += sent;
		}

		it->second.stats.bytesSent += data.size();
		it->second.stats.packetsSent++;
		m_impl->serverStats.bytesSent += data.size();
		m_impl->serverStats.packetsSent++;

		return NetworkResult::Success;
	}

	NetworkResult NetworkServer::SendToClient(uint32_t clientId, const NetworkMessage& message)
	{
		return SendToClient(clientId, message.GetBuffer());
	}

	NetworkResult NetworkServer::SendToAll(const std::vector<uint8_t>& data)
	{
		auto clientIds = GetConnectedClients();
		NetworkResult result = NetworkResult::Success;

		for (uint32_t clientId : clientIds)
		{
			NetworkResult clientResult = SendToClient(clientId, data);
			if (clientResult != NetworkResult::Success)
			{
				result = clientResult;
			}
		}

		return result;
	}

	NetworkResult NetworkServer::SendToAll(const NetworkMessage& message)
	{
		return SendToAll(message.GetBuffer());
	}

	NetworkResult NetworkServer::SendToAllExcept(uint32_t excludeClientId, const std::vector<uint8_t>& data)
	{
		auto clientIds = GetConnectedClients();
		NetworkResult result = NetworkResult::Success;

		for (uint32_t clientId : clientIds)
		{
			if (clientId != excludeClientId)
			{
				NetworkResult clientResult = SendToClient(clientId, data);
				if (clientResult != NetworkResult::Success)
				{
					result = clientResult;
				}
			}
		}

		return result;
	}

	void NetworkServer::SetOnClientConnectedCallback(OnConnectedCallback callback)
	{
		m_impl->onClientConnected = callback;
	}

	void NetworkServer::SetOnClientDisconnectedCallback(OnDisconnectedCallback callback)
	{
		m_impl->onClientDisconnected = callback;
	}

	void NetworkServer::SetOnDataReceivedCallback(OnDataReceivedCallback callback)
	{
		m_impl->onDataReceived = callback;
	}

	void NetworkServer::SetOnErrorCallback(OnErrorCallback callback)
	{
		m_impl->onError = callback;
	}

	NetworkStats NetworkServer::GetStats() const
	{
		return m_impl->serverStats;
	}

	NetworkStats NetworkServer::GetClientStats(uint32_t clientId) const
	{
		LockGuard lock(m_impl->clientsMutex);
		auto it = m_impl->clients.find(clientId);
		return it != m_impl->clients.end() ? it->second.stats : NetworkStats{};
	}

	void NetworkServer::SetMaxClients(uint32_t maxClients)
	{
		m_impl->maxClients = maxClients;
	}

	void NetworkServer::SetTimeout(uint32_t timeoutMs)
	{
		m_impl->timeoutMs = timeoutMs;
	}

	void NetworkServer::SetBufferSize(size_t size)
	{
		m_impl->bufferSize = size;
	}

	void NetworkServer::EnableEncryption(bool enable)
	{
		m_impl->encryptionEnabled = enable;
	}

	void NetworkServer::Update()
	{
		if (!m_impl->running)
		{
			return;
		}

		// Accept new connections (TCP only)
		if (m_impl->endpoint.protocol == NetworkProtocol::TCP)
		{
			sockaddr_in clientAddr;
			socklen_t clientAddrLen = sizeof(clientAddr);

			SOCKET clientSocket = accept(m_impl->listenSocket,
										 reinterpret_cast<sockaddr*>(&clientAddr), &clientAddrLen);

			if (clientSocket != INVALID_SOCKET)
			{
				SetSocketNonBlocking(clientSocket);

				uint32_t clientId = m_impl->AddClient(clientSocket, clientAddr);
				if (clientId > 0)
				{
					if (m_impl->onClientConnected)
					{
						m_impl->onClientDisconnected(clientId);
					}
				}
			}
		}

		// Process data from connected clients
		std::vector<uint32_t> clientIds = GetConnectedClients();
		for (uint32_t clientId : clientIds)
		{
			std::vector<uint8_t> buffer(m_impl->bufferSize);

			LockGuard lock(m_impl->clientsMutex);
			auto it = m_impl->clients.find(clientId);
			if (it == m_impl->clients.end()) continue;

			int received = recv(it->second.socket, reinterpret_cast<char*>(buffer.data()),
								static_cast<int>(buffer.size()), 0);

			if (received > 0)
			{
				buffer.resize(received);
				it->second.stats.bytesReceived += received;
				it->second.stats.packetsReceived++;
				it->second.lastActivity = std::chrono::steady_clock::now();

				m_impl->serverStats.bytesReceived += received;
				m_impl->serverStats.packetsReceived++;

				if (m_impl->onDataReceived)
				{
					m_impl->onDataReceived(clientId, buffer);
				}
			}
			else if (received == 0 || (received == SOCKET_ERROR && !WouldBlock(GetLastSocketError())))
			{
				// Client disconnected
				DisconnectClient(clientId);
			}
		}
	}

	// NetworkUtil Implementation
	std::vector<std::string> NetworkUtil::ResolveHostname(const std::string& hostname)
	{
		std::vector<std::string> addresses;

		addrinfo hints;
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;

		addrinfo* result;
		int status = getaddrinfo(hostname.c_str(), nullptr, &hints, &result);
		if (status != 0)
		{
			return addresses;
		}

		for (addrinfo* addr = result; addr != nullptr; addr = addr->ai_next)
		{
			sockaddr_in* sockaddr = reinterpret_cast<sockaddr_in*>(addr->ai_addr);
			char buffer[INET_ADDRSTRLEN];
			if (inet_ntop(AF_INET, &sockaddr->sin_addr, buffer, sizeof(buffer)))
			{
				addresses.emplace_back(buffer);
			}
		}

		freeaddrinfo(result);
		return addresses;
	}

	bool NetworkUtil::IsValidIPAddress(const std::string& address)
	{
		sockaddr_in addr;
		return inet_pton(AF_INET, address.c_str(), &addr.sin_addr) == 1;
	}

	bool NetworkUtil::IsLocalAddress(const std::string& address)
	{
		return address == "127.0.0.1" || address == "localhost" || address.empty();
	}

	std::vector<std::string> NetworkUtil::GetLocalIPAddresses()
	{
		std::vector<std::string> addresses;

		// TODO: enumerate network interfaces to fetch local IPs
		addresses.push_back("127.0.0.1");

		return addresses;
	}

	std::string NetworkUtil::GetLocalHostname()
	{
		char hostname[256];
		if (gethostname(hostname, sizeof(hostname)) == 0)
		{
			return std::string(hostname);
		}
		return "localhost";
	}

	bool NetworkUtil::IsPortAvailable(uint16_t port, NetworkProtocol protocol)
	{
		SOCKET testSocket = socket(AF_INET,
								   protocol == NetworkProtocol::TCP ? SOCK_STREAM : SOCK_DGRAM, 0);

		if (testSocket == INVALID_SOCKET)
		{
			return false;
		}

		sockaddr_in addr;
		memset(&addr, 0, sizeof(addr));
		addr.sin_family = AF_INET;
		addr.sin_addr.s_addr = INADDR_ANY;
		addr.sin_port = htons(port);

		bool available = bind(testSocket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0;
		closesocket(testSocket);

		return available;
	}

	uint16_t NetworkUtil::FindAvailablePort(uint16_t startPort, NetworkProtocol protocol)
	{
		for (uint16_t port = startPort; port < 65535; ++port)
		{
			if (IsPortAvailable(port, protocol))
			{
				return port;
			}
		}
		return 0;
	}

	std::vector<uint8_t> NetworkUtil::Compress(const std::vector<uint8_t>& data)
	{
		// Simple run-length encoding
		// TODO: Use a proper compression library like zlib
		std::vector<uint8_t> compressed;

		if (data.empty()) return compressed;

		uint8_t current = data[0];
		uint8_t count = 1;

		for (size_t i = 1; i < data.size(); ++i)
		{
			if (data[i] == current && count < 255)
			{
				count++;
			}
			else
			{
				compressed.push_back(count);
				compressed.push_back(current);
				current = data[i];
				count = 1;
			}
		}

		compressed.push_back(count);
		compressed.push_back(current);

		return compressed;
	}

	std::vector<uint8_t> NetworkUtil::Decompress(const std::vector<uint8_t>& compressedData)
	{
		std::vector<uint8_t> decompressed;
		
		for (size_t i = 0; i < compressedData.size(); i += 2)
		{
			if (i + 1 < compressedData.size())
			{
				uint8_t count = compressedData[i];
				uint8_t value = compressedData[i + 1];

				for (uint8_t j = 0; j < count; ++j)
				{
					decompressed.push_back(value);
				}
			}
		}

		return decompressed;
	}

	std::vector<uint8_t> NetworkUtil::Encrypt(const std::vector<uint8_t>& data, const std::string& key)
	{
		std::vector<uint8_t> encrypted = data;

		if (key.empty()) return encrypted;

		// Simple XOR encryption
		for (size_t i = 0; i < encrypted.size(); ++i)
		{
			encrypted[i] ^= key[i % key.length()];
		}

		return encrypted;
	}

	std::vector<uint8_t> NetworkUtil::Decrypt(const std::vector<uint8_t>& encryptedData, const std::string& key)
	{
		// XOR decryption is the same as encryption
		return Encrypt(encryptedData, key);
	}

	// NetworkManager Implementation
	class NetworkManager::Impl
	{
	public:
		bool initialized = false;
		uint32_t globalTimeout = 5000;
		size_t globalBufferSize = 65536;
		bool globalEncryption = false;

		// Service discovery
		bool discoveryRunning = false;
		std::vector<NetworkService> discoveredServices;
		Mutex servicesMutex;
		Thread discoveryThread;

		void ServiceDiscoveryLoop()
		{
			// Simple UDP broadcast-based service discovery
			SOCKET socket = ::socket(AF_INET, SOCK_DGRAM, 0);
			if (socket == INVALID_SOCKET) return;

			int broadcast = 1;
			setsockopt(socket, SOL_SOCKET, SO_BROADCAST,
					   reinterpret_cast<char*>(&broadcast), sizeof(broadcast));

			sockaddr_in addr;
			memset(&addr, 0, sizeof(addr));
			addr.sin_family = AF_INET;
			addr.sin_port = htons(12345); // Discovery port
			addr.sin_addr.s_addr = INADDR_ANY;

			bind(socket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
			SetSocketNonBlocking(socket);

			while (discoveryRunning)
			{
				char buffer[1024];
				sockaddr_in sender;
				socklen_t senderLen = sizeof(sender);

				int received = recvfrom(socket, buffer, sizeof(buffer) - 1,
										0, reinterpret_cast<sockaddr*>(&sender), &senderLen);

				if (received > 0)
				{
					buffer[received] = '\0';

					// Parse service announcement
					std::string announcement(buffer);
					size_t nameEnd = announcement.find(':');
					size_t portEnd = announcement.find(':', nameEnd + 1);

					if (nameEnd != std::string::npos && portEnd != std::string::npos)
					{
						NetworkService service;
						service.name = announcement.substr(0, nameEnd);
						service.endpoint.address = inet_ntoa(sender.sin_addr);
						service.endpoint.port = static_cast<uint16_t>(std::stoi(
							announcement.substr(nameEnd + 1, portEnd - nameEnd - 1)));
						service.description = announcement.substr(portEnd + 1);
						service.lastSeen = std::chrono::duration_cast<std::chrono::milliseconds>(
							std::chrono::steady_clock::now().time_since_epoch()).count();

						LockGuard lock(servicesMutex);

						// Update existing service or add new one
						bool found = false;
						for (auto& existing : discoveredServices)
						{
							if (existing.name == service.name &&
								existing.endpoint.address == service.endpoint.address)
							{
								existing = service;
								found = true;
								break;
							}
						}

						if (!found)
						{
							discoveredServices.push_back(service);
						}
					}
				}

				std::this_thread::sleep_for(std::chrono::milliseconds(100));
			}

			closesocket(socket);
		}
	};

	NetworkManager& NetworkManager::Get()
	{
		static NetworkManager instance;
		return instance;
	}

	void NetworkManager::Initialize()
	{
		if (!m_impl)
		{
			m_impl = std::make_unique<Impl>();
		}

		if (!m_impl->initialized)
		{
			InitializeSockets();
			m_impl->initialized = true;
		}
	}

	void NetworkManager::Shutdown()
	{
		if (m_impl)
		{
			StopServiceDiscovery();
			CleanupSockets();
			m_impl->initialized = false;
		}
	}

	void NetworkManager::Update()
	{
		if (!m_impl || !m_impl->initialized) return;

		// Clean up old discovered services
		if (m_impl->discoveryRunning)
		{
			LockGuard lock(m_impl->servicesMutex);
			uint64_t currentTime = std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now().time_since_epoch()).count();

			m_impl->discoveredServices.erase(
				std::remove_if(m_impl->discoveredServices.begin(), m_impl->discoveredServices.end(),
							   [currentTime](const NetworkService& service) {
								   return currentTime - service.lastSeen > 30000; // 30 seconds timeout
							   }),
				m_impl->discoveredServices.end());
		}
	}

	std::unique_ptr<NetworkClient> NetworkManager::CreateClient()
	{
		auto client = std::make_unique<NetworkClient>();
		client->SetTimeout(m_impl->globalTimeout);
		client->SetBufferSize(m_impl->globalBufferSize);
		client->EnableEncryption(m_impl->globalEncryption);
		return client;
	}

	std::unique_ptr<NetworkServer> NetworkManager::CreateServer()
	{
		auto server = std::make_unique<NetworkServer>();
		server->SetTimeout(m_impl->globalTimeout);
		server->SetBufferSize(m_impl->globalBufferSize);
		server->EnableEncryption(m_impl->globalEncryption);
		return server;
	}

	void NetworkManager::SetGlobalTimeout(uint32_t timeoutMs)
	{
		if (m_impl) m_impl->globalTimeout = timeoutMs;
	}

	void NetworkManager::SetGlobalBufferSize(size_t size)
	{
		if (m_impl) m_impl->globalBufferSize = size;
	}

	void NetworkManager::EnableGlobalEncryption(bool enable)
	{
		if (m_impl) m_impl->globalEncryption = enable;
	}

	void NetworkManager::StartServiceDiscovery()
	{
		if (!m_impl || m_impl->discoveryRunning) return;

		m_impl->discoveryRunning = true;
		m_impl->discoveryThread.Start([this]() { m_impl->ServiceDiscoveryLoop(); }, "NetworkDiscovery");
	
		m_impl->discoveryThread.SetPriority(ThreadPriority::Low);
	}

	void NetworkManager::StopServiceDiscovery()
	{
		if (!m_impl || !m_impl->discoveryRunning) return;

		m_impl->discoveryRunning = false;
		if (m_impl->discoveryThread.IsJoinable())
		{
			m_impl->discoveryThread.Join();
		}
	}

	void NetworkManager::AdvertiseService(const std::string& name, const NetworkEndpoint& endpoint, const std::string& description)
	{
		// Broadcast service announcement
		SOCKET socket = ::socket(AF_INET, SOCK_DGRAM, 0);
		if (socket == INVALID_SOCKET) return;

		int broadcast = 1;
		setsockopt(socket, SOL_SOCKET, SO_BROADCAST,
				   reinterpret_cast<char*>(&broadcast), sizeof(broadcast));

		sockaddr_in addr;
		memset(&addr, 0, sizeof(addr));
		addr.sin_family = AF_INET;
		addr.sin_port = htons(12345); // Discovery port
		addr.sin_addr.s_addr = INADDR_BROADCAST;

		std::string announcement = name + ":" + std::to_string(endpoint.port) + ":" + description;
		sendto(socket, announcement.c_str(), static_cast<int>(announcement.length()),
			   0, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));

		closesocket(socket);
	}

	std::vector<NetworkManager::NetworkService> NetworkManager::GetDiscoveredServices() const
	{
		if (!m_impl) return {};

		LockGuard lock(m_impl->servicesMutex);
		return m_impl->discoveredServices;
	}

} // namespace VoxelEngine