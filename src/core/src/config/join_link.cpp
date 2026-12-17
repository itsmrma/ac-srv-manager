#include <ac_srv/core/config/join_link.hpp>

#include <algorithm>
#include <string>

namespace ac_srv::core
{
    namespace
    {
        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos)
            {
                return {};
            }
            return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
        }

        // RFC 3986 percent-encoding of everything but unreserved characters.
        std::string percent_encode(std::string_view text)
        {
            constexpr std::string_view kHex = "0123456789ABCDEF";
            std::string encoded;
            for (const char c : text)
            {
                const auto byte = static_cast<unsigned char>(c);
                if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                    c == '.' || c == '~')
                {
                    encoded += c;
                    continue;
                }
                encoded += '%';
                encoded += kHex[byte >> 4];
                encoded += kHex[byte & 0x0F];
            }
            return encoded;
        }

        bool is_ipv4(std::string_view text)
        {
            int parts = 0;
            while (true)
            {
                const auto dot = text.find('.');
                const auto part = text.substr(0, dot);
                if (part.empty() || part.size() > 3 || (part.size() > 1 && part.front() == '0') ||
                    !std::ranges::all_of(part, [](char c) { return c >= '0' && c <= '9'; }) || std::stoi(std::string{part}) > 255)
                {
                    return false;
                }
                ++parts;
                if (dot == std::string_view::npos)
                {
                    return parts == 4;
                }
                text.remove_prefix(dot + 1);
            }
        }

        bool is_ipv6(std::string_view text)
        {
            const auto compressed = text.find("::");
            if (compressed != std::string_view::npos && text.find("::", compressed + 1) != std::string_view::npos)
            {
                return false;
            }
            int groups = 0;
            std::size_t start = 0;
            while (start <= text.size())
            {
                const auto colon = text.find(':', start);
                const auto group = text.substr(start, colon == std::string_view::npos ? std::string_view::npos : colon - start);
                if (!group.empty())
                {
                    if (group.size() > 4 || !std::ranges::all_of(group, [](char c) {
                            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                        }))
                    {
                        return false;
                    }
                    ++groups;
                }
                if (colon == std::string_view::npos)
                {
                    break;
                }
                start = colon + 1;
            }
            if (compressed != std::string_view::npos)
            {
                return groups < 8;
            }
            return groups == 8 && !text.starts_with(':') && !text.ends_with(':');
        }
    }

    std::string content_manager_join_link(std::string_view address, std::uint16_t http_port, std::string_view password)
    {
        auto link = "acmanager://race/online/join?ip=" + percent_encode(trim(address)) + "&httpPort=" + std::to_string(http_port);
        if (!password.empty())
        {
            link += "&plainPassword=" + percent_encode(password);
        }
        return link;
    }

    std::string address_with_port(std::string_view address, std::uint16_t port)
    {
        address = trim(address);
        const auto host = address.find(':') != std::string_view::npos ? "[" + std::string{address} + "]" : std::string{address};
        return host + ":" + std::to_string(port);
    }

    std::optional<std::string> parse_public_ip(std::string_view response)
    {
        const auto text = trim(response);
        if (is_ipv4(text) || (text.find(':') != std::string_view::npos && is_ipv6(text)))
        {
            return std::string{text};
        }
        return std::nullopt;
    }
}
