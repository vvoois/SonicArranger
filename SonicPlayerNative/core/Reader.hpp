#pragma once
#include "Module.hpp"
#include <filesystem>
#include <fstream>
namespace sa {
Module ReadModule(const Bytes& data);
Module LoadModule(const std::filesystem::path& path);
}
