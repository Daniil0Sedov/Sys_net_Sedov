#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace net
{

class TcpSocket
{
public:
    TcpSocket();
    virtual ~TcpSocket();

    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;

    TcpSocket(TcpSocket&& other) noexcept;
    TcpSocket& operator=(TcpSocket&& other) noexcept;

    [[nodiscard]] bool isValid() const noexcept;
    void close() noexcept;

    std::size_t send(const std::string& data) const;
    std::size_t send(const std::vector<std::uint8_t>& data) const;

    std::string receive(std::size_t maxBytes = 1024) const;
    std::vector<std::uint8_t> receiveBytes(std::size_t maxBytes = 1024) const;

protected:
    struct Impl;
    explicit TcpSocket(std::unique_ptr<Impl> impl) noexcept;

    void createSocket();
    void connectTo(const std::string& address, std::uint16_t port);
    void bindTo(const std::string& address, std::uint16_t port);
    void listenForConnections(int backlog);
    std::unique_ptr<Impl> acceptConnection() const;

private:
    std::unique_ptr<Impl> m_impl;
};

class TcpClient : protected TcpSocket
{
public:
    TcpClient() = default;
    ~TcpClient() override = default;

    TcpClient(const TcpClient&) = delete;
    TcpClient& operator=(const TcpClient&) = delete;

    TcpClient(TcpClient&&) noexcept = default;
    TcpClient& operator=(TcpClient&&) noexcept = default;

    void connect(const std::string& address, std::uint16_t port);

    using TcpSocket::close;
    using TcpSocket::isValid;
    using TcpSocket::receive;
    using TcpSocket::receiveBytes;
    using TcpSocket::send;

private:
    friend class TcpServer;
    explicit TcpClient(std::unique_ptr<Impl> impl) noexcept;
};

class TcpServer : protected TcpSocket
{
public:
    TcpServer() = default;
    ~TcpServer() override = default;

    TcpServer(const TcpServer&) = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    TcpServer(TcpServer&&) noexcept = default;
    TcpServer& operator=(TcpServer&&) noexcept = default;

    void bind(const std::string& address, std::uint16_t port);
    void listen(int backlog = 1);
    TcpClient accept() const;

    using TcpSocket::close;
    using TcpSocket::isValid;
};

} // namespace net
