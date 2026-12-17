#include <torito-ui/Routes.hpp>

/**
 * @brief Install the session route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureSessionRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Post("/api/session", [&, token](const auto&, auto& res) {
        res.set_header("Set-Cookie", "torito=" + token + "; HttpOnly; SameSite=Strict; Path=/api/events");
        res.set_content("{}", "application/json");
    });
}

/**
 * @brief Install the hooksread route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureHooksReadRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Get("/api/hooks", [&](const auto& req, auto& res) {
        std::lock_guard lock(commandMutex);
        try {
            auto result = req.has_param("name") ? session.hooks().read(req.get_param_value("name")) : session.hooks().list();
            res.set_content(result.dump(), "application/json");
        } catch (const std::exception& error) {
            res.status = 400;
            res.set_content(json({{"error", error.what()}}).dump(), "application/json");
        }
    });
}

/**
 * @brief Install the hookswrite route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureHooksWriteRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Post("/api/hooks", [&](const auto& req, auto& res) {
        std::lock_guard lock(commandMutex);
        try {
            if (req.body.size() > 131072)
                throw std::runtime_error("Request too large");

            auto body = json::parse(req.body);
            session.hooks().write(body.at("name").template get<std::string>(), body.at("source"));
            res.set_content("{}", "application/json");
        } catch (const std::exception& error) {
            res.status = 400;
            res.set_content(json({{"error", error.what()}}).dump(), "application/json");
        }
    });
}

/**
 * @brief Install the status route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureStatusRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Get("/api/status", [&](const auto&, auto& res) {
        std::lock_guard lock(commandMutex);
        res.set_content(session.status().dump(-1, ' ', false, json::error_handler_t::replace), "application/json");
    });
}

/**
 * @brief Install the events route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureEventsRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Get("/api/events", [&](const auto& req, auto& res) {
        uint64_t after = 0;
        try {
            if (req.has_param("after"))
                after = std::stoull(req.get_param_value("after"));
            if (req.has_header("Last-Event-ID"))
                after = std::stoull(req.get_header_value("Last-Event-ID"));
        } catch (...) {
        }
        res.set_header("Cache-Control", "no-cache");
        res.set_chunked_content_provider("text/event-stream", [&, after](size_t, httplib::DataSink& sink) mutable {
            auto batch = session.events(after);
            auto oldest = batch["oldest"].get<uint64_t>();
            after = std::max(after, batch["first"].get<uint64_t>() - 1);
            if (after + 1 < oldest) {
                std::string msg = "event: dropped\ndata: " + std::to_string(oldest - after - 1) + "\n\n";
                if (!sink.write(msg.data(), msg.size()))
                    return false;

                after = oldest - 1;
            }
            for (const auto& event : batch["events"]) {
                after = event["id"].get<uint64_t>();
                std::string msg = "id: " + std::to_string(after) + "\ndata: " + event.dump(-1, ' ', false, json::error_handler_t::replace) + "\n\n";
                if (!sink.write(msg.data(), msg.size()))
                    return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            return sink.is_writable();
        });
    });
}

/**
 * @brief Tell whether a host folder can serve as a virtual file system.
 * @param path Folder.
 * @return True when it holds a C drive folder.
 */
static bool hasDrive(const std::filesystem::path& path) {
    std::error_code error;
    return std::filesystem::is_directory(path / "C", error) || std::filesystem::is_directory(path / "c", error);
}

/**
 * @brief Install the route that lists host folders for the file system picker.
 * @param server HTTP server.
 */
static void configureFoldersRoute(httplib::Server& server) {
    server.Get("/api/folders", [](const auto& req, auto& res) {
        try {
            auto wanted = req.has_param("path") ? req.get_param_value("path") : std::string();
            const auto home = std::getenv("HOME");
            if (wanted.empty())
                wanted = home ? home : "/";
            const auto path = std::filesystem::canonical(wanted);
            auto folders = std::vector<std::string>();
            for (const auto& entry : std::filesystem::directory_iterator(path, std::filesystem::directory_options::skip_permission_denied)) {
                std::error_code error;
                const auto name = entry.path().filename().string();
                if (folders.size() < 1000 && !name.starts_with(".") && entry.is_directory(error))
                    folders.push_back(name);
            }
            std::ranges::sort(folders);
            const json result = {{"path", path.string()}, {"parent", path.parent_path().string()}, {"folders", folders}, {"usable", hasDrive(path)}};
            res.set_content(result.dump(-1, ' ', false, json::error_handler_t::replace), "application/json");
        } catch (const std::exception&) {
            res.status = 400;
            res.set_content(json({{"error", "Cannot open that folder"}}).dump(), "application/json");
        }
    });
}

/**
 * @brief Install the breakpoints route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureBreakpointsRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Post("/api/breakpoints", [&](const auto& req, auto& res) {
        std::lock_guard lock(commandMutex);
        try {
            if (req.body.size() > 1024)
                throw std::runtime_error("Request too large");

            const auto body = req.body.empty() ? json::object() : json::parse(req.body);
            res.set_content(session.breakpoints(body).dump(-1, ' ', false, json::error_handler_t::replace), "application/json");
        } catch (const std::exception& error) {
            res.status = 400;
            res.set_content(json({{"error", error.what()}}).dump(), "application/json");
        }
    });
}

/**
 * @brief Install the call patch route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 */
static void configurePatchesRoute(httplib::Server& server, Session& session, std::mutex& commandMutex) {
    server.Post("/api/patches", [&](const auto& req, auto& res) {
        std::lock_guard lock(commandMutex);
        try {
            if (req.body.size() > 4096)
                throw std::runtime_error("Request too large");

            const auto body = req.body.empty() ? json::object() : json::parse(req.body);
            res.set_content(session.patches(body).dump(), "application/json");
        } catch (const std::exception& error) {
            res.status = 400;
            res.set_content(json({{"error", error.what()}}).dump(), "application/json");
        }
    });
}

/**
 * @brief Install the debugger route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureDebuggerRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Post("/api/debugger", [&](const auto& req, auto& res) {
        std::lock_guard lock(commandMutex);
        try {
            if (req.body.size() > 1024)
                throw std::runtime_error("Request too large");

            const auto body = req.body.empty() ? json::object() : json::parse(req.body);
            res.set_content(session.debugger(body).dump(-1, ' ', false, json::error_handler_t::replace), "application/json");
        } catch (const std::exception& error) {
            res.status = 400;
            res.set_content(json({{"error", error.what()}}).dump(), "application/json");
        }
    });
}

/**
 * @brief Install the load route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureLoadRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Post("/api/load", [&, dir](const auto& req, auto& res) {
        std::lock_guard lock(commandMutex);
        try {
            if (!req.has_file("binary"))
                throw std::runtime_error("Select a binary");

            const auto& file = req.get_file_value("binary");
            auto path = std::string(dir) + "/upload";
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(file.content.data(), file.content.size());
            out.close();
            if (!out)
                throw std::runtime_error("Could not save upload");

            std::vector<std::string> args;
            if (req.has_file("args"))
                args = json::parse(req.get_file_value("args").content).template get<std::vector<std::string>>();
            const auto text = [&req](const char* key, const char* fallback) {
                const auto value = req.has_file(key) ? req.get_file_value(key).content : std::string();
                if (value.size() > 200)
                    throw std::runtime_error("Folder or file name too long");

                return value.empty() ? std::string(fallback) : value;
            };
            if (req.has_file("vfs")) {
                const auto root = req.get_file_value("vfs").content;
                if (!root.empty() && (root.size() > 4096 || !std::filesystem::path(root).is_absolute() || !hasDrive(root)))
                    throw std::runtime_error("The file system folder needs a C folder inside");

                session.setVfsRoot(root);
            }
            session.load(path, args, text("folder", "%TEMP%"), text("name", "torito-ui-upload.exe"));
            res.set_content("{}", "application/json");
        } catch (const std::exception& event) {
            res.status = 400;
            res.set_content(json({{"error", event.what()}}).dump(), "application/json");
        }
    });
}

/**
 * @brief Install the command route.
 * @param server HTTP server.
 * @param session Session state.
 * @param commandMutex Command lock.
 * @param token Authentication token.
 * @param dir Upload directory.
 */
static void configureCommandRoute(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Post(R"(/api/(run|pause|resume|stop|stdin|step|step-api))", [&](const auto& req, auto& res) {
        std::lock_guard lock(commandMutex);
        try {
            if (req.body.size() > 8192)
                throw std::runtime_error("Request too large");

            auto body = req.body.empty() ? json::object() : json::parse(req.body);
            auto cmd = req.matches[1].str();
            if (cmd == "run") {
                session.run(body.value("seconds", 60u), body.value("holdAtExit", false));
            } else {
                const auto input = body.value("input", std::string());
                if (input.size() > 4096)
                    throw std::runtime_error("Input too large");

                session.command(cmd, input);
            }
            res.set_content("{}", "application/json");
        } catch (const std::exception& event) {
            res.status = 400;
            res.set_content(json({{"error", event.what()}}).dump(), "application/json");
        }
    });
}

/**
 * @brief Install session routes.
 * @param server HTTP server
 * @param session Session state
 * @param commandMutex Command lock
 * @param token Authentication token
 * @param dir Upload directory
 * @return Nothing.
 */
void configureRoutes(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir) {
    server.Get("/api/artifacts", [&](const auto&, auto& res) { res.set_content(session.artifacts().dump(), "application/json"); });
    server.Get(R"(/api/artifacts/([^/]+))", [&](const auto& req, auto& res) {
        try {
            auto bytes = session.artifact(req.matches[1].str());
            res.set_header("Content-Disposition", "attachment; filename=artifact-" + req.matches[1].str() + ".bin");
            res.set_content(std::move(bytes), "application/octet-stream");
        } catch (const std::exception&) {
            res.status = 404;
        }
    });
    server.Post("/api/unpack", [&](const auto& req, auto& res) {
        std::lock_guard lock(commandMutex);
        try {
            session.setPauseOnUnpack(json::parse(req.body).at("enabled").template get<bool>());
            res.set_content("{}", "application/json");
        } catch (const std::exception& error) {
            res.status = 400;
            res.set_content(json({{"error", error.what()}}).dump(), "application/json");
        }
    });
    configureSessionRoute(server, session, commandMutex, token, dir);
    configureHooksReadRoute(server, session, commandMutex, token, dir);
    configureHooksWriteRoute(server, session, commandMutex, token, dir);
    configureStatusRoute(server, session, commandMutex, token, dir);
    configureEventsRoute(server, session, commandMutex, token, dir);
    configureFoldersRoute(server);
    configureBreakpointsRoute(server, session, commandMutex, token, dir);
    configureDebuggerRoute(server, session, commandMutex, token, dir);
    configurePatchesRoute(server, session, commandMutex);
    configureLoadRoute(server, session, commandMutex, token, dir);
    configureCommandRoute(server, session, commandMutex, token, dir);
}
