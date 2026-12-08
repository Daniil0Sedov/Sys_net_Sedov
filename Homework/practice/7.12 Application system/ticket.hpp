#pragma once

#include <bit>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

struct SupportTicket
{
    std::string applicantName;
    std::string problemDescription;
    std::int32_t priority{1};
    double resolutionHours{0.0};
};

namespace ticket_codec
{

inline void appendUint32BE(std::vector<std::uint8_t>& buffer, std::uint32_t value)
{
    buffer.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
    buffer.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    buffer.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    buffer.push_back(static_cast<std::uint8_t>(value & 0xFFu));
}

inline void appendUint64BE(std::vector<std::uint8_t>& buffer, std::uint64_t value)
{
    for (int shift = 56; shift >= 0; shift -= 8)
    {
        buffer.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
    }
}

inline std::uint32_t readUint32BE(const std::vector<std::uint8_t>& buffer, std::size_t& offset)
{
    if (offset + 4 > buffer.size())
    {
        throw std::runtime_error("Corrupted ticket buffer: unexpected end of uint32");
    }
    std::uint32_t value =
        (static_cast<std::uint32_t>(buffer[offset]) << 24) |
        (static_cast<std::uint32_t>(buffer[offset + 1]) << 16) |
        (static_cast<std::uint32_t>(buffer[offset + 2]) << 8) |
        static_cast<std::uint32_t>(buffer[offset + 3]);
    offset += 4;
    return value;
}

inline std::uint64_t readUint64BE(const std::vector<std::uint8_t>& buffer, std::size_t& offset)
{
    if (offset + 8 > buffer.size())
    {
        throw std::runtime_error("Corrupted ticket buffer: unexpected end of uint64");
    }
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i)
    {
        value = (value << 8) | static_cast<std::uint64_t>(buffer[offset + static_cast<std::size_t>(i)]);
    }
    offset += 8;
    return value;
}

inline void appendString(std::vector<std::uint8_t>& buffer, const std::string& str)
{
    appendUint32BE(buffer, static_cast<std::uint32_t>(str.size()));
    buffer.insert(buffer.end(), str.begin(), str.end());
}

inline std::string readString(const std::vector<std::uint8_t>& buffer, std::size_t& offset)
{
    std::uint32_t len = readUint32BE(buffer, offset);
    if (offset + len > buffer.size())
    {
        throw std::runtime_error("Corrupted ticket buffer: unexpected end of string");
    }
    std::string result(
        reinterpret_cast<const char*>(buffer.data() + offset),
        static_cast<std::size_t>(len));
    offset += len;
    return result;
}

inline std::vector<std::uint8_t> serialize(const SupportTicket& ticket)
{
    std::vector<std::uint8_t> payload;
    appendString(payload, ticket.applicantName);
    appendString(payload, ticket.problemDescription);
    appendUint32BE(payload, static_cast<std::uint32_t>(ticket.priority));
    appendUint64BE(payload, std::bit_cast<std::uint64_t>(ticket.resolutionHours));
    return payload;
}

inline SupportTicket deserialize(const std::vector<std::uint8_t>& payload)
{
    std::size_t offset = 0;
    SupportTicket ticket;
    ticket.applicantName = readString(payload, offset);
    ticket.problemDescription = readString(payload, offset);
    ticket.priority = static_cast<std::int32_t>(readUint32BE(payload, offset));
    ticket.resolutionHours = std::bit_cast<double>(readUint64BE(payload, offset));

    if (offset != payload.size())
    {
        throw std::runtime_error("Corrupted ticket buffer: trailing bytes detected");
    }
    return ticket;
}

inline std::string formatTicket(const SupportTicket& ticket, std::size_t index)
{
    std::ostringstream oss;
    oss << "=== Support Ticket #" << index << " ===\n"
        << "Applicant:        " << ticket.applicantName << "\n"
        << "Problem:          " << ticket.problemDescription << "\n"
        << "Priority:         " << ticket.priority << "\n"
        << "Resolution time:  " << std::fixed << std::setprecision(2)
        << ticket.resolutionHours << " hours\n"
        << "============================";
    return oss.str();
}

} // namespace ticket_codec
