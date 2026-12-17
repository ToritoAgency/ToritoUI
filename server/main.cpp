#include <torito-ui/HttpServer.hpp>

/**
 * @brief Parse command-line options and start the service.
 * @param argc Number of arguments.
 * @param argv Argument values.
 * @return Process exit status.
 */
int main(int argc, char** argv) {
    std::string vfsRoot, hooksDir;
    int port = 8080;
    bool resetPassword = false;
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--reset-password") {
            resetPassword = true;
            continue;
        }
        if ((option != "--vfs" && option != "--hooks" && option != "--port") || i + 1 == argc) {
            std::cerr << "Usage: torito-ui [--port N] [--vfs DIR] [--hooks DIR] [--reset-password]\n";
            return 1;
        }
        const std::string value = argv[++i];
        if (option != "--port") {
            (option == "--vfs" ? vfsRoot : hooksDir) = value;
        } else if (!value.empty() && value.size() <= 5 && value.find_first_not_of("0123456789") == std::string::npos && std::stoi(value) <= 65535) {
            port = std::stoi(value);
        } else {
            std::cerr << "The port must be a number up to 65535\n";
            return 1;
        }
    }
    if (!vfsRoot.empty() && !std::filesystem::is_directory(vfsRoot)) {
        std::cerr << "VFS root must be an existing directory\n";
        return 1;
    }
    return runServer(vfsRoot, hooksDir, port, resetPassword);
}
