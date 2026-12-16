#ifndef EKRIXI_CORE_FILE_HPP
#define EKRIXI_CORE_FILE_HPP

#include <cstddef>
#include <memory>
#include <string>

#include <SDL3/SDL.h>

namespace ekrixi::core
{

// A whole file read into memory; `data` is null if reading failed.
struct FileData
{
    std::unique_ptr<void, decltype(&SDL_free)> data{nullptr, &SDL_free};
    std::size_t size = 0;
};

[[nodiscard]] inline FileData readFile(const std::string& path)
{
    FileData file;
    file.data.reset(SDL_LoadFile(path.c_str(), &file.size));
    return file;
}

} // namespace ekrixi::core

#endif // EKRIXI_CORE_FILE_HPP
