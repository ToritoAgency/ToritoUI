#include <torito-ui/Auth.hpp>

/** @brief Rounds of PBKDF2, slow enough to make guessing a stolen hash costly. */
static constexpr int rounds = 600000;

/**
 * @brief Format bytes as lowercase hexadecimal.
 * @param bytes Data.
 * @param size Number of bytes.
 * @return Text.
 */
static std::string hexadecimal(const unsigned char* bytes, size_t size) {
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    for (size_t i = 0; i < size; ++i) {
        text += digits[bytes[i] >> 4];
        text += digits[bytes[i] & 15];
    }
    return text;
}

/**
 * @brief Make a random value.
 * @return 32 random bytes in hexadecimal.
 */
static std::string randomValue() {
    unsigned char bytes[32];
    if (RAND_bytes(bytes, sizeof(bytes)) != 1)
        throw std::runtime_error("No random numbers available");

    return hexadecimal(bytes, sizeof(bytes));
}

/**
 * @brief Hash a password with its salt.
 * @param password Password.
 * @param salt Salt text.
 * @return Hash in hexadecimal.
 */
static std::string hashPassword(const std::string& password, const std::string& salt) {
    unsigned char result[32];
    if (PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()), reinterpret_cast<const unsigned char*>(salt.data()), static_cast<int>(salt.size()), rounds,
                          EVP_sha256(), sizeof(result), result) != 1) {
        throw std::runtime_error("Could not hash the password");
    }
    return hexadecimal(result, sizeof(result));
}

/**
 * @brief Read one line from the terminal without showing it.
 * @param prompt Text shown first.
 * @return Line typed.
 */
static std::string secretLine(const char* prompt) {
    std::cerr << prompt;
    termios shown{};
    tcgetattr(STDIN_FILENO, &shown);
    auto hidden = shown;
    hidden.c_lflag &= ~static_cast<tcflag_t>(ECHO);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &hidden);
    std::string line;
    std::getline(std::cin, line);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &shown);
    std::cerr << '\n';
    return line;
}

/**
 * @brief Find the file the sign-in data is kept in.
 * @return Path under the user's configuration folder.
 */
static std::filesystem::path loginFile() {
    const auto config = std::getenv("XDG_CONFIG_HOME");
    const auto home = std::getenv("HOME");
    if ((!config || !*config) && !home)
        throw std::runtime_error("HOME is not set, so the password cannot be stored");

    const auto base = config && *config ? std::filesystem::path(config) : std::filesystem::path(home) / ".config";
    return base / "torito-ui" / "login";
}

/**
 * @brief Load the stored password, asking for a new one on the terminal when there is none.
 * @param reset Whether to ask for a new password even when one is stored.
 * @return Credentials for this run; TORITO_UI_PASSWORD overrides the stored password and stores nothing.
 */
Credentials loadCredentials(bool reset) {
    Credentials credentials;
    if (const auto given = std::getenv("TORITO_UI_PASSWORD"); given && *given) {
        credentials.salt = randomValue();
        credentials.hash = hashPassword(given, credentials.salt);
        credentials.key = randomValue();
        return credentials;
    }
    const auto file = loginFile();
    if (!reset) {
        std::ifstream in(file);
        if (in >> credentials.salt >> credentials.hash >> credentials.key)
            return credentials;
    }
    if (!isatty(STDIN_FILENO))
        throw std::runtime_error("No password set: start torito-ui once from a terminal");

    const auto password = secretLine("Choose a password for ToritoUI (8 characters or more): ");
    if (password.size() < 8)
        throw std::runtime_error("The password is too short");

    if (secretLine("Type it again: ") != password)
        throw std::runtime_error("The passwords do not match");

    credentials.salt = randomValue();
    credentials.hash = hashPassword(password, credentials.salt);
    // A new password also signs out every browser.
    credentials.key = randomValue();
    std::filesystem::create_directories(file.parent_path());
    const int descriptor = open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    const auto text = credentials.salt + "\n" + credentials.hash + "\n" + credentials.key + "\n";
    if (descriptor < 0 || fchmod(descriptor, 0600) != 0 || write(descriptor, text.data(), text.size()) != static_cast<ssize_t>(text.size()))
        throw std::runtime_error("Could not store the password in " + file.string());

    close(descriptor);
    return credentials;
}

/**
 * @brief Install host, origin and key checks and the sign-in route.
 * @param server HTTP server
 * @param port Port the server listens on.
 * @param credentials Password hash and session key.
 * @return Nothing.
 */
void configureAuth(httplib::Server& server, int port, const Credentials& credentials) {
    const std::set<std::string> hosts = {"127.0.0.1:" + std::to_string(port), "localhost:" + std::to_string(port)};
    server.set_pre_routing_handler([hosts, credentials](const httplib::Request& req, httplib::Response& res) {
        res.set_header("Content-Security-Policy", "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; connect-src 'self'; "
                                                  "img-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'");
        res.set_header("X-Content-Type-Options", "nosniff");
        res.set_header("Referrer-Policy", "no-referrer");
        const auto host = req.get_header_value("Host");
        if (!hosts.contains(host) || (req.has_header("Origin") && req.get_header_value("Origin") != "http://" + host)) {
            res.status = 403;
            return httplib::Server::HandlerResponse::Handled;
        }
        if (req.path.rfind("/api/", 0) == 0 && req.path != "/api/login") {
            bool authorized = req.get_header_value("X-Torito-Token") == credentials.key;
            if (req.path == "/api/events") {
                const auto cookie = req.get_header_value("Cookie");
                authorized = cookie == "torito=" + credentials.key;
            }
            if (!authorized) {
                res.status = 401;
                return httplib::Server::HandlerResponse::Handled;
            }
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });
    auto guard = std::make_shared<std::mutex>();
    server.Post("/api/login", [credentials, guard](const httplib::Request& req, httplib::Response& res) {
        // One guess at a time, and a wrong one costs a second.
        const std::unique_lock lock(*guard, std::try_to_lock);
        if (!lock) {
            res.status = 429;
            res.set_content(R"({"error":"Another sign-in is in progress, try again"})", "application/json");
            return;
        }
        const auto body = nlohmann::json::parse(req.body.size() <= 1024 ? req.body : "", nullptr, false);
        const auto password = body.is_object() && body.contains("password") && body["password"].is_string() ? body["password"].get<std::string>() : std::string();
        const auto hash = hashPassword(password, credentials.salt);
        if (hash.size() != credentials.hash.size() || CRYPTO_memcmp(hash.data(), credentials.hash.data(), hash.size()) != 0) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            res.status = 401;
            res.set_content(R"({"error":"Wrong password"})", "application/json");
            return;
        }
        res.set_content(nlohmann::json({{"key", credentials.key}}).dump(), "application/json");
    });
}
