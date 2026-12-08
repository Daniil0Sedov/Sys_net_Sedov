// TFTP - Trivial FTP, описан в RFC 1350
// TFTP - бинарный, формат пакета:
//
// +--------------+--------------------------------+
// | OC (2 б. BE) |          DATA (514 б.)         |
// +--------------+--------------------------------+
//
// TFTP построен поверх протокола UDP и для него выделен основной порт 69.
// Команды посылаются вместе с данными:
// 0x0001 = RRQ (Read Request) - запрос на чтение (получение файла с удаленного ресурса)
// 0x0002 = WRQ (Write Request) - запрос на запись (передача файла на удаленный ресурс)
// 0x0003 = DATA - отправляемые данные файла
// 0x0004 = ACK (Acknowledged) - подтверждение получения данных
// 0x0005 = ERROR - пакет данных, хранящий ошибочное сообщение

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <network_common.hpp>
#include <polling.hpp>

#ifdef ERROR
#undef ERROR
#endif

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace TftpCode
{

using Type = uint16_t;

enum : Type
{
    RRQ = 0x0001,
    WRQ = 0x0002,
    DATA = 0x0003,
    ACK = 0x0004,
    ERROR = 0x0005,
};

} // namespace TftpCode

#pragma pack(push, 1)
struct TftpPacket
{
    TftpCode::Type opcode;
    union
    {
        struct
        {
            uint16_t pnum;
            char filedata[512];
        } block;
        struct
        {
            uint16_t errcode;
            char errmsg[512];
        } error;
        char data[514];
    };
};
#pragma pack(pop)

namespace
{

constexpr size_t kTftpHeaderSize = sizeof(TftpCode::Type) + sizeof(uint16_t);

bool sendAck(socket_t sock, const sockaddr_in& clientAddress, uint16_t blockNum)
{
    TftpPacket ack{};
    ack.opcode = htons(TftpCode::ACK);
    ack.block.pnum = htons(blockNum);

    ssize_t sent = sendto(
        sock,
        reinterpret_cast<const char*>(&ack),
        static_cast<netsize_t>(kTftpHeaderSize),
        0,
        reinterpret_cast<const sockaddr*>(&clientAddress),
        sizeof(clientAddress));
    return sent == static_cast<ssize_t>(kTftpHeaderSize);
}

void sendError(socket_t sock, const sockaddr_in& clientAddress, uint16_t errorCode, const std::string& message)
{
    TftpPacket err{};
    err.opcode = htons(TftpCode::ERROR);
    err.error.errcode = htons(errorCode);

    size_t msgLen = std::min(message.size(), sizeof(err.error.errmsg) - 1);
    std::memcpy(err.error.errmsg, message.data(), msgLen);
    err.error.errmsg[msgLen] = '\0';

    size_t plen = kTftpHeaderSize + msgLen + 1;
    sendto(
        sock,
        reinterpret_cast<const char*>(&err),
        static_cast<netsize_t>(plen),
        0,
        reinterpret_cast<const sockaddr*>(&clientAddress),
        sizeof(clientAddress));
}

bool isSafeRelativePath(const std::filesystem::path& relPath)
{
    if (relPath.empty() || relPath.is_absolute())
    {
        return false;
    }
    for (const auto& part : relPath)
    {
        if (part == "..")
        {
            return false;
        }
    }
    return true;
}

// Если файл с таким именем уже существует, оставляем его и подбираем новое имя:
// name.ext -> name_1.ext -> name_2.ext ...
std::filesystem::path resolveUniquePath(const std::filesystem::path& baseDir, const std::filesystem::path& relPath)
{
    std::filesystem::path target = baseDir / relPath;
    if (!std::filesystem::exists(target))
    {
        return target;
    }

    std::filesystem::path parent = target.parent_path();
    std::string stem = target.stem().string();
    std::string ext = target.extension().string();

    for (std::size_t counter = 1; ; ++counter)
    {
        std::filesystem::path candidate = parent / (stem + "_" + std::to_string(counter) + ext);
        if (!std::filesystem::exists(candidate))
        {
            return candidate;
        }
    }
}

} // namespace

int main()
{
    Startup();

    socket_t sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock == INVALID_SOCKET)
    {
        std::cerr << "Error creating socket: " << std::strerror(errno) << std::endl;
        Cleanup();
        return 1;
    }

    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    std::string address = "127.0.0.1";
    unsigned short port = 6969;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = INADDR_ANY;

    int rv = bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        std::cerr << "Error binding socket: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::filesystem::path filesDir(FILES_PATH);
    std::filesystem::create_directories(filesDir);

    std::cout << "Started listening TFTP connections on " << address << ":" << port
              << " (files dir: " << filesDir.string() << ")" << std::endl;

    pollfd_t pfd{};
    pfd.fd = sock;
    pfd.events = POLLIN;
    pfd.revents = 0;

    TftpPacket packet{};
    while (poll(&pfd, 1, -1) > 0)
    {
        sockaddr_in clientAddress{};
        socklen_t clientLength = sizeof(sockaddr_in);

        std::memset(&packet, 0, sizeof(packet));
        ssize_t bytes = recvfrom(
            sock,
            reinterpret_cast<char*>(&packet),
            static_cast<netsize_t>(sizeof(packet)),
            0,
            reinterpret_cast<sockaddr*>(&clientAddress),
            &clientLength);
        if (bytes < static_cast<ssize_t>(sizeof(TftpCode::Type)))
        {
            continue;
        }

        // Гарантируем нуль-терминацию строкового поля запроса
        packet.data[sizeof(packet.data) - 1] = '\0';

        // Читаем операционный код
        packet.opcode = ntohs(packet.opcode);
        using namespace TftpCode;
        switch (packet.opcode)
        {
        // Обрабатываем запрос на получение файла (RRQ)
        case RRQ:
            {
                std::filesystem::path relPath = packet.data;
                if (!isSafeRelativePath(relPath))
                {
                    std::cerr << "Invalid file path " << relPath << ", skipping..." << std::endl;
                    sendError(sock, clientAddress, 2, "Access violation");
                    continue;
                }

                std::filesystem::path filePath = filesDir / relPath;

                std::ifstream file(filePath, std::ios::binary);
                if (!file.is_open())
                {
                    std::cerr << "File " << filePath << " is inaccessible or does not exist!" << std::endl;
                    sendError(sock, clientAddress, 1, "File not found");
                    continue;
                }

                uint16_t pnum = 0;
                bool transferOk = true;
                while (true)
                {
                    TftpPacket dataPkt{};
                    dataPkt.opcode = htons(DATA);
                    dataPkt.block.pnum = htons(++pnum);
                    file.read(dataPkt.block.filedata, sizeof(dataPkt.block.filedata));
                    std::streamsize readCount = file.gcount();

                    size_t plen = kTftpHeaderSize + static_cast<size_t>(readCount);
                    ssize_t sent = sendto(
                        sock,
                        reinterpret_cast<const char*>(&dataPkt),
                        static_cast<netsize_t>(plen),
                        0,
                        reinterpret_cast<sockaddr*>(&clientAddress),
                        sizeof(clientAddress));
                    if (sent < static_cast<ssize_t>(plen))
                    {
                        std::cerr << "Error sending DATA packet #" << pnum << std::endl;
                        transferOk = false;
                        break;
                    }

                    TftpPacket ackPkt{};
                    ssize_t ackBytes = recvfrom(
                        sock,
                        reinterpret_cast<char*>(&ackPkt),
                        static_cast<netsize_t>(sizeof(ackPkt)),
                        0,
                        nullptr,
                        nullptr);
                    if (ackBytes < static_cast<ssize_t>(kTftpHeaderSize))
                    {
                        transferOk = false;
                        break;
                    }
                    if (ntohs(ackPkt.opcode) == ERROR)
                    {
                        std::cerr << "Client error occurred: " << ackPkt.error.errmsg << std::endl;
                        transferOk = false;
                        break;
                    }

                    // Если отправлено меньше 512 байт — это последний блок
                    if (readCount < static_cast<std::streamsize>(sizeof(dataPkt.block.filedata)))
                    {
                        break;
                    }
                }

                if (transferOk)
                {
                    std::cout << "File " << filePath << " successfully transferred (RRQ)!" << std::endl;
                }
            }
            break;

        // Обрабатываем запрос на запись файла на сервер (WRQ)
        case WRQ:
            {
                std::filesystem::path relPath = packet.data;
                if (!isSafeRelativePath(relPath))
                {
                    std::cerr << "Invalid file path " << relPath << ", skipping..." << std::endl;
                    sendError(sock, clientAddress, 2, "Access violation");
                    continue;
                }

                // Оставляем существующий файл и создаем новый с уникальным именем при совпадении
                std::filesystem::path targetPath = resolveUniquePath(filesDir, relPath);
                if (targetPath.has_parent_path())
                {
                    std::filesystem::create_directories(targetPath.parent_path());
                }

                std::ofstream outFile(targetPath, std::ios::binary);
                if (!outFile.is_open())
                {
                    std::cerr << "Cannot open file " << targetPath << " for writing!" << std::endl;
                    sendError(sock, clientAddress, 2, "Cannot create file");
                    continue;
                }

                // 1. В ответ на WRQ отправляем ACK с номером блока 0
                if (!sendAck(sock, clientAddress, 0))
                {
                    std::cerr << "Failed to send initial ACK(0) for WRQ." << std::endl;
                    outFile.close();
                    std::filesystem::remove(targetPath);
                    continue;
                }

                // 2. Принимаем пакеты DATA по 512 байт и отвечаем ACK с соответствующим номером блока
                uint16_t expectedBlock = 1;
                size_t totalBytes = 0;
                bool transferOk = true;

                while (true)
                {
                    sockaddr_in senderAddr{};
                    socklen_t senderLen = sizeof(senderAddr);
                    TftpPacket dataPkt{};

                    ssize_t recvBytes = recvfrom(
                        sock,
                        reinterpret_cast<char*>(&dataPkt),
                        static_cast<netsize_t>(sizeof(dataPkt)),
                        0,
                        reinterpret_cast<sockaddr*>(&senderAddr),
                        &senderLen);

                    if (recvBytes < static_cast<ssize_t>(kTftpHeaderSize))
                    {
                        std::cerr << "Error receiving DATA packet." << std::endl;
                        transferOk = false;
                        break;
                    }

                    uint16_t op = ntohs(dataPkt.opcode);
                    if (op == ERROR)
                    {
                        std::cerr << "Client sent ERROR during WRQ: " << dataPkt.error.errmsg << std::endl;
                        transferOk = false;
                        break;
                    }
                    if (op != DATA)
                    {
                        std::cerr << "Unexpected opcode 0x" << std::hex << op << std::dec << " during WRQ." << std::endl;
                        sendError(sock, senderAddr, 4, "Illegal TFTP operation");
                        transferOk = false;
                        break;
                    }

                    uint16_t blockNum = ntohs(dataPkt.block.pnum);
                    size_t dataLen = static_cast<size_t>(recvBytes) - kTftpHeaderSize;

                    if (blockNum == expectedBlock)
                    {
                        if (dataLen > 0)
                        {
                            outFile.write(dataPkt.block.filedata, static_cast<std::streamsize>(dataLen));
                            if (!outFile.good())
                            {
                                std::cerr << "Disk write error for " << targetPath << std::endl;
                                sendError(sock, senderAddr, 3, "Disk full or write error");
                                transferOk = false;
                                break;
                            }
                            totalBytes += dataLen;
                        }

                        if (!sendAck(sock, senderAddr, blockNum))
                        {
                            std::cerr << "Failed to send ACK(" << blockNum << ")." << std::endl;
                            transferOk = false;
                            break;
                        }

                        ++expectedBlock;

                        // Если размер данных меньше 512 байт — передача файла завершена
                        if (dataLen < sizeof(dataPkt.block.filedata))
                        {
                            break;
                        }
                    }
                    else if (blockNum == static_cast<uint16_t>(expectedBlock - 1))
                    {
                        // Повторный пакет (дубликат UDP) — повторно отправляем ACK без дублирования данных
                        sendAck(sock, senderAddr, blockNum);
                    }
                    else
                    {
                        std::cerr << "Unexpected block number: got " << blockNum
                                  << ", expected " << expectedBlock << std::endl;
                        sendError(sock, senderAddr, 4, "Unexpected block number");
                        transferOk = false;
                        break;
                    }
                }

                outFile.close();
                if (transferOk)
                {
                    std::cout << "File " << targetPath << " successfully received (WRQ, "
                              << totalBytes << " bytes)!" << std::endl;
                }
                else
                {
                    std::filesystem::remove(targetPath);
                }
            }
            break;

        // Остальное не обрабатываем
        default:
            std::cerr << std::hex << "Incorrect opcode = 0x" << packet.opcode << std::dec << std::endl;
            break;
        }
    }

    close(sock);
    Cleanup();
    return 0;
}
