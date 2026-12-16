#include "render/profiler_callback.hpp"

#ifdef TRACY_ENABLE
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <tracy/TracyC.h>
#endif

namespace ekrixi::render::detail
{

#ifdef TRACY_ENABLE

namespace
{

// bgfx's colors are ABGR, Tracy's are RGB.
std::uint32_t toRgb(std::uint32_t abgr)
{
    return ((abgr & 0xFFU) << 16U) | (abgr & 0xFF00U) |
           ((abgr >> 16U) & 0xFFU);
}

// Does what bgfx's default callback does, except that its profiler scopes
// become Tracy zones. bgfx only calls them when it is built with
// BGFX_CONFIG_PROFILER (the bgfx-profiler vcpkg feature).
class TracyCallback final : public bgfx::CallbackI
{
public:
    void fatal(const char* filePath, std::uint16_t line,
               bgfx::Fatal::Enum code, const char* str) override
    {
        std::fprintf(stderr, "%s (%d): BGFX FATAL 0x%08x: %s\n", filePath,
                     static_cast<int>(line), static_cast<unsigned>(code),
                     str);
        if (code != bgfx::Fatal::DebugCheck)
        {
            std::abort();
        }
    }

    void traceVargs(const char* filePath, std::uint16_t line,
                    const char* format, va_list argList) override
    {
        std::fprintf(stderr, "%s (%d): ", filePath, static_cast<int>(line));
        std::vfprintf(stderr, format, argList);
    }

    void profilerBegin(const char* name, std::uint32_t abgr,
                       const char* filePath, std::uint16_t line) override
    {
        // Names may be built at run time, so Tracy copies the location.
        const std::size_t nameSize = std::strlen(name);
        const std::uint64_t location = ___tracy_alloc_srcloc_name(
            line, filePath, std::strlen(filePath), name, nameSize, name,
            nameSize, toRgb(abgr));
        zones().push_back(___tracy_emit_zone_begin_alloc(location, 1));
    }

    void profilerBeginLiteral(const char* name, std::uint32_t abgr,
                              const char* filePath,
                              std::uint16_t line) override
    {
        profilerBegin(name, abgr, filePath, line);
    }

    void profilerEnd() override
    {
        std::vector<TracyCZoneCtx>& open = zones();
        if (!open.empty())
        {
            ___tracy_emit_zone_end(open.back());
            open.pop_back();
        }
    }

    std::uint32_t cacheReadSize(std::uint64_t /*id*/) override { return 0; }

    bool cacheRead(std::uint64_t /*id*/, void* /*data*/,
                   std::uint32_t /*size*/) override
    {
        return false;
    }

    void cacheWrite(std::uint64_t /*id*/, const void* /*data*/,
                    std::uint32_t /*size*/) override
    {
    }

    void screenShot(const char* /*filePath*/, std::uint32_t /*width*/,
                    std::uint32_t /*height*/, std::uint32_t /*pitch*/,
                    const void* /*data*/, std::uint32_t /*size*/,
                    bool /*yflip*/) override
    {
    }

    void captureBegin(std::uint32_t /*width*/, std::uint32_t /*height*/,
                      std::uint32_t /*pitch*/,
                      bgfx::TextureFormat::Enum /*format*/,
                      bool /*yflip*/) override
    {
    }

    void captureEnd() override {}

    void captureFrame(const void* /*data*/, std::uint32_t /*size*/) override
    {
    }

private:
    // Zones still open on the calling thread. Tracy needs each zone's context
    // to end it, and bgfx may profile from more than one thread.
    static std::vector<TracyCZoneCtx>& zones()
    {
        thread_local std::vector<TracyCZoneCtx> open;
        return open;
    }
};

} // namespace

bgfx::CallbackI* profilerCallback()
{
    // Outlives bgfx, which calls it until shutdown.
    static TracyCallback callback;
    return &callback;
}

#else

bgfx::CallbackI* profilerCallback()
{
    return nullptr;
}

#endif

} // namespace ekrixi::render::detail
