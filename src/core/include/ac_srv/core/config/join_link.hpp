#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ac_srv::core
{
    // Content Manager link that joins the server at `address` (IP or host name) whose HTTP
    // port is `http_port`: acmanager://race/online/join?ip=..&httpPort=..[&plainPassword=..].
    // The password is added, percent-encoded, only when it is not empty.
    [[nodiscard]] std::string content_manager_join_link(std::string_view address, std::uint16_t http_port,
                                                        std::string_view password = {});

    // "address:port" for copying; IPv6 addresses are bracketed ("[2001:db8::1]:9600").
    [[nodiscard]] std::string address_with_port(std::string_view address, std::uint16_t port);

    // The IPv4 or IPv6 address in a public IP lookup service's plain-text response, or
    // nullopt when the response is anything else (error pages, garbage).
    [[nodiscard]] std::optional<std::string> parse_public_ip(std::string_view response);
}
