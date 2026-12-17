#include <catch_amalgamated.hpp>

#include <ac_srv/core/product.hpp>

TEST_CASE("Product identity names the application and its open-source license", "[product]")
{
    const auto info = ac_srv::core::product_info();

    CHECK(info.name == "ac-srv-manager");
    CHECK(info.display_name == "AC Server Manager");
    CHECK(info.license == "MIT");
    CHECK(info.repository_url == "https://github.com/itsmrma/ac-srv-manager");
}

TEST_CASE("Product version is the first v1 development version", "[product]")
{
    CHECK(ac_srv::core::product_info().version == "0.1.0");
}
