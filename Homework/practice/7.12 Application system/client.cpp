#include <network_common.hpp>
#include "ticket.hpp"

#include <cstdint>
#include <cstring>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

namespace
{

bool sendAll(socket_t sock, const std::uint8_t* data, std::size_t size)
{
    std::size_t totalSent = 0;
    while (totalSent < size)
    {
        ssize_t sent = send(
            sock,
            reinterpret_cast<const char*>(data + totalSent),
            static_cast<netsize_t>(size - totalSent),
            0);
        if (sent <= 0)
        {
            return false;
        }
        totalSent += static_cast<std::size_t>(sent);
    }
    return true;
}

bool sendFramedTicket(socket_t sock, const SupportTicket& ticket)
{
    std::vector<std::uint8_t> payload = ticket_codec::serialize(ticket);
    std::vector<std::uint8_t> frame;
    frame.reserve(4 + payload.size());
    ticket_codec::appendUint32BE(frame, static_cast<std::uint32_t>(payload.size()));
    frame.insert(frame.end(), payload.begin(), payload.end());
    return sendAll(sock, frame.data(), frame.size());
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

    std::cout << "Enter IP-address to connect to [xxx.xxx.xxx.xxx:ppppp]:" << std::endl;

    std::string line;
    std::getline(std::cin, line);

    std::string address;
    unsigned short port = 0;
    try
    {
        std::size_t colon = line.find(':');
        if (colon == std::string::npos)
        {
            throw std::invalid_argument("Missing colon");
        }
        address = line.substr(0, colon);
        int parsedPort = std::stoi(line.substr(colon + 1));
        if (parsedPort <= 0 || parsedPort > 65535)
        {
            throw std::out_of_range("Port out of range");
        }
        port = static_cast<unsigned short>(parsedPort);
    }
    catch (const std::exception&)
    {
        std::cerr << "Error occured: wrong IP address format" << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, address.c_str(), &addr.sin_addr) != 1)
    {
        std::cerr << "Error occured: invalid IPv4 address" << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    int rv = connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        std::cerr << "Error connecting to server: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "Connected to Support Ticket Server! Type '.exit' as applicant name to quit." << std::endl;

    while (true)
    {
        SupportTicket ticket;

        std::cout << "\nApplicant name (or .exit): ";
        if (!std::getline(std::cin, ticket.applicantName) || ticket.applicantName == ".exit")
        {
            break;
        }

        std::cout << "Problem description: ";
        if (!std::getline(std::cin, ticket.problemDescription))
        {
            break;
        }

        while (true)
        {
            std::cout << "Priority (integer, e.g. 1-5): ";
            if (!std::getline(std::cin, line))
            {
                close(sock);
                Cleanup();
                return 0;
            }
            try
            {
                std::size_t pos = 0;
                ticket.priority = std::stoi(line, &pos);
                if (pos == line.size())
                {
                    break;
                }
            }
            catch (const std::exception&)
            {
            }
            std::cout << "Invalid integer. Try again." << std::endl;
        }

        while (true)
        {
            std::cout << "Estimated resolution time (hours, e.g. 2.5): ";
            if (!std::getline(std::cin, line))
            {
                close(sock);
                Cleanup();
                return 0;
            }
            try
            {
                std::size_t pos = 0;
                ticket.resolutionHours = std::stod(line, &pos);
                if (pos == line.size() && ticket.resolutionHours >= 0.0)
                {
                    break;
                }
            }
            catch (const std::exception&)
            {
            }
            std::cout << "Invalid non-negative number. Try again." << std::endl;
        }

        if (!sendFramedTicket(sock, ticket))
        {
            std::cerr << "Error sending ticket to server." << std::endl;
            break;
        }

        std::cout << "Ticket sent successfully!" << std::endl;
    }

    close(sock);
    Cleanup();
    return 0;
}
