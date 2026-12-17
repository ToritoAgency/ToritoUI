#include <torito-ui/HttpServer.hpp>

/**
 * @brief Start the loopback HTTP service.
 * @param vfsRoot Host VFS root
 * @param hooksDir Hook override directory.
 * @param port Port to listen on, or zero for any free one.
 * @param resetPassword Whether to ask for a new password.
 * @return Exit status.
 */
int runServer(const std::string& vfsRoot, const std::string& hooksDir, int port, bool resetPassword) {
    char dir[] = "/tmp/torito-ui-XXXXXX";
    if (!mkdtemp(dir))
        return 1;

    Credentials credentials;
    try {
        credentials = loadCredentials(resetPassword);
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        std::filesystem::remove_all(dir);
        return 1;
    }
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);
    httplib::Server server;
    server.set_payload_max_length(32 * 1024 * 1024);
    if (port == 0)
        port = server.bind_to_any_port("127.0.0.1");
    else if (!server.bind_to_port("127.0.0.1", port))
        port = -1;
    if (port < 0) {
        std::cerr << "The port is in use; choose another with --port" << std::endl;
        std::filesystem::remove_all(dir);
        return 1;
    }
    const std::string host = "127.0.0.1:" + std::to_string(port);
    Session session(vfsRoot, hooksDir.empty() ? std::string(dir) + "/hooks" : hooksDir);
    std::mutex commandMutex;
    configureAuth(server, port, credentials);
    configureRoutes(server, session, commandMutex, credentials.key, dir);
    server.set_mount_point("/", dataFolder("../share/torito-ui/web", WEB_DIR).string());
    std::cout << "http://" << host << "/" << std::endl;
    // The engine also prints every event; the browser shows them, so the terminal keeps only the link.
    if (!std::freopen("/dev/null", "w", stdout))
        std::cerr << "cannot silence engine output" << std::endl;
    std::thread([&server, signals]() mutable {
        int signal;
        sigwait(&signals, &signal);
        server.stop();
    }).detach();
    server.listen_after_bind();
    std::filesystem::remove_all(dir);
    return 0;
}
