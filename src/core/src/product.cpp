#include <ac_srv/core/product.hpp>

namespace ac_srv::core
{
    ProductInfo product_info() noexcept
    {
        return ProductInfo{
            .name = "ac-srv-manager",
            .display_name = "AC Server Manager",
            .version = "0.1.0",
            .license = "MIT",
            .repository_url = "https://github.com/itsmrma/ac-srv-manager",
        };
    }
}
