// Join Link helper: Content Manager join links, copyable address:port values and the
// opt-in public IP lookup response.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/join_link.hpp>

using ac_srv::core::address_with_port;
using ac_srv::core::content_manager_join_link;
using ac_srv::core::parse_public_ip;

// Format from Content Manager's handler of acmanager://race/online/join
// (AcManager/Tools/ArgumentsHandler.Race.cs): `ip`, `httpPort`, and `plainPassword` for a
// password in clear text.
TEST_CASE("A Content Manager join link names the server address and HTTP port", "[join-link]")
{
    CHECK(content_manager_join_link("203.0.113.7", 8081) == "acmanager://race/online/join?ip=203.0.113.7&httpPort=8081");
    CHECK(content_manager_join_link(" ac.example.com ", 8082) == "acmanager://race/online/join?ip=ac.example.com&httpPort=8082");
}

TEST_CASE("A join link carries the server password, percent-encoded, only when given", "[join-link]")
{
    CHECK(content_manager_join_link("203.0.113.7", 8081, "") == "acmanager://race/online/join?ip=203.0.113.7&httpPort=8081");
    CHECK(content_manager_join_link("203.0.113.7", 8081, "p@ss word&1=2") ==
          "acmanager://race/online/join?ip=203.0.113.7&httpPort=8081&plainPassword=p%40ss%20word%261%3D2");
    CHECK(content_manager_join_link("203.0.113.7", 8081, "p\xC3\xA4ss-_.~") ==
          "acmanager://race/online/join?ip=203.0.113.7&httpPort=8081&plainPassword=p%C3%A4ss-_.~");
}

TEST_CASE("Address and port are joined for copying, with IPv6 addresses in brackets", "[join-link]")
{
    CHECK(address_with_port("203.0.113.7", 9600) == "203.0.113.7:9600");
    CHECK(address_with_port(" ac.example.com", 8081) == "ac.example.com:8081");
    CHECK(address_with_port("2001:db8::1", 9600) == "[2001:db8::1]:9600");
}

TEST_CASE("A public IP lookup response is accepted only when it is a plain IP address", "[join-link]")
{
    CHECK(parse_public_ip("203.0.113.7") == "203.0.113.7");
    CHECK(parse_public_ip(" 198.51.100.20\r\n") == "198.51.100.20");
    CHECK(parse_public_ip("2001:db8:85a3::8a2e:370:7334\n") == "2001:db8:85a3::8a2e:370:7334");

    CHECK_FALSE(parse_public_ip("").has_value());
    CHECK_FALSE(parse_public_ip("<html>rate limited</html>").has_value());
    CHECK_FALSE(parse_public_ip("256.1.1.1").has_value());
    CHECK_FALSE(parse_public_ip("1.2.3").has_value());
    CHECK_FALSE(parse_public_ip("1.2.3.4.5").has_value());
    CHECK_FALSE(parse_public_ip("01.2.3.4").has_value());
    CHECK_FALSE(parse_public_ip("2001:db8::1::2").has_value());
    CHECK_FALSE(parse_public_ip("2001:db8:zz::1").has_value());
}
