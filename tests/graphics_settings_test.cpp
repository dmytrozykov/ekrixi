#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include "render/renderer.hpp"
#include "settings/settings.hpp"

using ekrixi::graphicsApiKey;
using ekrixi::parseGraphicsApi;
using ekrixi::render::GraphicsApi;
using ekrixi::render::Renderer;

TEST_CASE("Graphics APIs survive being saved by name")
{
    for (const GraphicsApi api :
         {GraphicsApi::Auto, GraphicsApi::Vulkan, GraphicsApi::Direct3D11,
          GraphicsApi::Direct3D12, GraphicsApi::Metal})
    {
        CHECK(parseGraphicsApi(graphicsApiKey(api)) == api);
    }
    CHECK(parseGraphicsApi("") == GraphicsApi::Auto);
    CHECK(parseGraphicsApi("glide") == GraphicsApi::Auto);
}

TEST_CASE("Only APIs with compiled shaders are offered")
{
    const auto apis = Renderer::supportedApis();
    REQUIRE_FALSE(apis.empty());
    CHECK(std::ranges::find(apis, GraphicsApi::Auto) == apis.end());
#ifdef __APPLE__
    CHECK(apis == std::vector{GraphicsApi::Metal});
#elif !defined(_WIN32)
    CHECK(apis == std::vector{GraphicsApi::Vulkan});
#endif
}
