#include "tcp_socket.hpp"

#include <network_common.hpp>

#include <atomic>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace net
{

namespace
{

class NetworkRuntime
{
public:
    NetworkRuntime()
    {
        if (s_refCount.fetch_add(1, std::memory_order_acq_rel) == 0)
        {
#if defined(_WIN32) || defined(WIN32)
            WSADATA wsaData{};
            if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
            {
                s_refCount.fetch_sub(1, std::memory_order_acq_rel);
                throw std::runtime_error("WSAStartup failed");
            }
#endif
        }
    }

    ~NetworkRuntime()
    {
        if (s_refCount.fetch_sub(1, std::memory_order_acq_rel) == 1)
        {
            Cleanup();
        }
    }

    NetworkRuntime(const NetworkRuntime&) = delete;
    NetworkRuntime& operator=(const NetworkRuntime&) = delete;

private:
    static std::atomic<int> s_refCount;
};

std::atomic<int> NetworkRuntime::s_refCount{0};

std::string formatSystemError(const std::string& prefix)
{
#if defined(_WIN32) || defined(WIN32)
    return prefix + " (WSA error " + std::to_string(WSAGetLastError()) + ")";
#else
    return prefix + ": " + std::strerror(errno);
#endif
}

sockaddr_in makeSockAddr(const std::string& address, std::uint16_t port)
{
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, address.c_str(), &addr.sin_addr) != 1)
    {
        throw std::invalid_argument("Invalid IPv4 address: " + address);
    }
    return addr;
}

} // namespace

struct TcpSocket::Impl
{
    NetworkRuntime runtime;
    socket_t handle{INVALID_SOCKET};

    Impl() = default;
    explicit Impl(socket_t sock) noexcept : handle(sock) {}

    ~Impl()
    {
        if (handle != INVALID_SOCKET)
        {
            ::close(handle);
            handle = INVALID_SOCKET;
        }
    }
};

TcpSocket::TcpSocket() : m_impl(std::make_unique<Impl>()) {}

TcpSocket::TcpSocket(std::unique_ptr<Impl> impl) noexcept : m_impl(std::move(impl)) {}

TcpSocket::~TcpSocket() = default;

TcpSocket::TcpSocket(TcpSocket&& other) noexcept = default;

TcpSocket& TcpSocket::operator=(TcpSocket&& other) noexcept = default;

bool TcpSocket::isValid() const noexcept
{
    return m_impl != nullptr && m_impl->handle != INVALID_SOCKET;
}

void TcpSocket::close() noexcept
{
    if (m_impl != nullptr && m_impl->handle != INVALID_SOCKET)
    {
        ::close(m_impl->handle);
        m_impl->handle = INVALID_SOCKET;
    }
}

void TcpSocket::createSocket()
{
    if (m_impl == nullptr)
    {
        m_impl = std::make_unique<Impl>();
    }
    if (m_impl->handle != INVALID_SOCKET)
    {
        close();
    }

    m_impl->handle = ::socket(AF_INET, SOCK_STREAM, 0);
    if (m_impl->handle == INVALID_SOCKET)
    {
        throw std::runtime_error(formatSystemError("Error creating socket"));
    }
}

void TcpSocket::connectTo(const std::string& address, std::uint16_t port)
{
    if (!isValid())
    {
        createSocket();
    }

    sockaddr_in addr = makeSockAddr(address, port);
    int rv = ::connect(m_impl->handle, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        close();
        throw std::runtime_error(formatSystemError("Error connecting to server"));
    }
}

void TcpSocket::bindTo(const std::string& address, std::uint16_t port)
{
    if (!isValid())
    {
        createSocket();
    }

    int opt = 1;
    ::setsockopt(m_impl->handle, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr = makeSockAddr(address, port);
    int rv = ::bind(m_impl->handle, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        close();
        throw std::runtime_error(formatSystemError("Error binding socket"));
    }
}

void TcpSocket::listenForConnections(int backlog)
{
    if (!isValid())
    {
        throw std::logic_error("Cannot listen on an invalid socket");
    }

    int rv = ::listen(m_impl->handle, backlog);
    if (rv == -1)
    {
        close();
        throw std::runtime_error(formatSystemError("Error listening socket"));
    }
}

std::unique_ptr<TcpSocket::Impl> TcpSocket::acceptConnection() const
{
    if (!isValid())
    {
        throw std::logic_error("Cannot accept on an invalid socket");
    }

    socket_t clientSock = ::accept(m_impl->handle, nullptr, nullptr);
    if (clientSock == INVALID_SOCKET)
    {
        throw std::runtime_error(formatSystemError("Error accepting client"));
    }

    return std::make_unique<Impl>(clientSock);
}

std::size_t TcpSocket::send(const std::string& data) const
{
    if (!isValid())
    {
        throw std::logic_error("Cannot send on an invalid socket");
    }

    std::size_t totalSent = 0;
    while (totalSent < data.size())
    {
        ssize_t sent = ::send(
            m_impl->handle,
            data.data() + totalSent,
            static_cast<netsize_t>(data.size() - totalSent),
            0);
        if (sent <= 0)
        {
            throw std::runtime_error(formatSystemError("Error sending data"));
        }
        totalSent += static_cast<std::size_t>(sent);
    }
    return totalSent;
}

std::size_t TcpSocket::send(const std::vector<std::uint8_t>& data) const
{
    if (!isValid())
    {
        throw std::logic_error("Cannot send on an invalid socket");
    }

    std::size_t totalSent = 0;
    while (totalSent < data.size())
    {
        ssize_t sent = ::send(
            m_impl->handle,
            reinterpret_cast<const char*>(data.data() + totalSent),
            static_cast<netsize_t>(data.size() - totalSent),
            0);
        if (sent <= 0)
        {
            throw std::runtime_error(formatSystemError("Error sending data"));
        }
        totalSent += static_cast<std::size_t>(sent);
    }
    return totalSent;
}

std::string TcpSocket::receive(std::size_t maxBytes) const
{
    if (!isValid())
    {
        throw std::logic_error("Cannot receive on an invalid socket");
    }

    std::string buffer(maxBytes, '\0');
    ssize_t bytes = ::recv(
        m_impl->handle,
        buffer.data(),
        static_cast<netsize_t>(buffer.size()),
        0);
    if (bytes < 0)
    {
        throw std::runtime_error(formatSystemError("Error receiving data"));
    }
    buffer.resize(static_cast<std::size_t>(bytes));
    return buffer;
}

std::vector<std::uint8_t> TcpSocket::receiveBytes(std::size_t maxBytes) const
{
    if (!isValid())
    {
        throw std::logic_error("Cannot receive on an invalid socket");
    }

    std::vector<std::uint8_t> buffer(maxBytes);
    ssize_t bytes = ::recv(
        m_impl->handle,
        reinterpret_cast<char*>(buffer.data()),
        static_cast<netsize_t>(buffer.size()),
        0);
    if (bytes < 0)
    {
        throw std::runtime_error(formatSystemError("Error receiving data"));
    }
    buffer.resize(static_cast<std::size_t>(bytes));
    return buffer;
}

TcpClient::TcpClient(std::unique_ptr<Impl> impl) noexcept : TcpSocket(std::move(impl)) {}

void TcpClient::connect(const std::string& address, std::uint16_t port)
{
    connectTo(address, port);
}

void TcpServer::bind(const std::string& address, std::uint16_t port)
{
    bindTo(address, port);
}

void TcpServer::listen(int backlog)
{
    listenForConnections(backlog);
}

TcpClient TcpServer::accept() const
{
    return TcpClient(acceptConnection());
}

} // namespace net
