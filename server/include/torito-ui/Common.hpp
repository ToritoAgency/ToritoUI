#ifndef TORITO_UI_COMMON_HPP
#define TORITO_UI_COMMON_HPP

#include <torito/Torito.hpp>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <sstream>
#include <set>
#include <optional>
#include <iterator>
#include <cstring>
#include <thread>
#include <vector>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <termios.h>
#include <signal.h>
#include <pthread.h>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

/**
 * @brief Find a data folder installed beside the program, so a release can be unpacked anywhere.
 * @param relative Folder relative to the directory holding the executable.
 * @param built Folder used when running from a build tree.
 * @return The installed folder when it exists, otherwise the build one.
 */
[[nodiscard]] inline std::filesystem::path dataFolder(const char* relative, const char* built) {
    std::error_code error;
    const auto program = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error) {
        const auto installed = (program.parent_path() / relative).lexically_normal();
        if (std::filesystem::is_directory(installed, error))
            return installed;
    }
    return built;
}
#endif
