#include <network_common.hpp>
#include "ticket.hpp"

#include <cstdint>
#include <cstring>
#include <exception>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{

constexpr std::uint32_t kMaxPayloadSize = 1024u * 1024u; // 1 MiB

bool recvExact(socket_t sock, std::uint8_t* buffer, std::size_t size)
{
    std::size_t totalRead = 0;
    while (totalRead < size)
    {
        ssize_t bytes = recv(
            sock,
            reinterpret_cast<char*>(buffer + totalRead),
            static_cast<netsize_t>(size - totalRead),
            0);
        if (bytes <= 0)
        {
            return false;
        }
        totalRead += static_cast<std::size_t>(bytes);
    }
    return true;
}

} // namespace

int main()
{
    Startup();

    socket_t sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET)
    {
        std::cerr << "Error creating socket: " << std::strerror(errno) << std::endl;
        Cleanup();
        return 1;
    }

    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    std::string address = "127.0.0.1";
    unsigned short port = 12345;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, address.c_str(), &addr.sin_addr);

    int rv = bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        std::cerr << "Error binding socket: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    rv = listen(sock, 1);
    if (rv == -1)
    {
        std::cerr << "Error listening socket: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "Support Ticket Server listening on " << address << ":" << port << std::endl;

    socket_t client = accept(sock, nullptr, nullptr);
    if (client == INVALID_SOCKET)
    {
        std::cerr << "Error accepting client: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "Client connected. Receiving tickets..." << std::endl;

    const std::string outputFileName = "tickets.txt";
    std::ofstream outFile(outputFileName, std::ios::app);
    if (!outFile.is_open())
    {
        std::cerr << "Warning: could not open " << outputFileName << " for writing." << std::endl;
    }

    std::size_t ticketCount = 0;
    while (true)
    {
        std::vector<std::uint8_t> sizeHeader(4);
        if (!recvExact(client, sizeHeader.data(), sizeHeader.size()))
        {
            break;
        }

        std::size_t headerOffset = 0;
        std::uint32_t payloadSize = ticket_codec::readUint32BE(sizeHeader, headerOffset);
        if (payloadSize == 0 || payloadSize > kMaxPayloadSize)
        {
            std::cerr << "Invalid ticket payload size: " << payloadSize << std::endl;
            break;
        }

        std::vector<std::uint8_t> payload(payloadSize);
        if (!recvExact(client, payload.data(), payload.size()))
        {
            std::cerr << "Connection closed while reading ticket payload." << std::endl;
            break;
        }

        try
        {
            SupportTicket ticket = ticket_codec::deserialize(payload);
            ++ticketCount;
            std::string formatted = ticket_codec::formatTicket(ticket, ticketCount);

            std::cout << "\n" << formatted << std::endl;
            if (outFile.is_open())
            {
                outFile << formatted << "\n\n";
                outFile.flush();
            }
        }
        catch (const std::exception& ex)
        {
            std::cerr << "Failed to deserialize ticket: " << ex.what() << std::endl;
            break;
        }
    }

    std::cout << "Client disconnected. Total tickets received: " << ticketCount << std::endl;

    close(client);
    close(sock);

    Cleanup();
    return 0;
}
