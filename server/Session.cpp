#include <torito-ui/Session.hpp>

/**
 * @brief Read the preferred image base from a PE file.
 * @param path Program file.
 * @return Preferred base, or zero when the header cannot be read.
 */
static uint64_t preferredBase(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    uint32_t header = 0;
    uint16_t magic = 0;
    uint64_t base = 0;
    in.seekg(0x3c);
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    in.seekg(header + 24);
    in.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    const bool wide = magic == 0x20b;
    in.seekg(header + 24 + (wide ? 24 : 28));
    in.read(reinterpret_cast<char*>(&base), wide ? 8 : 4);
    return in ? base : 0;
}

/**
 * @brief Create a session with a fixed VFS root.
 * @param vfsRoot Host VFS root, or empty for a temporary root.
 * @param hooksDir Hook override directory.
 * @return Nothing.
 */
Session::Session(std::string vfsRoot, std::string hooksDir) : hooks_(hooksDir), vfsRoot_(std::move(vfsRoot)) {
    char path[] = "/tmp/torito-ui-artifacts-XXXXXX";
    if (!mkdtemp(path))
        throw std::runtime_error("Cannot create artifact directory");

    artifactDir_ = path;
}

/**
 * @brief Record an engine event.
 * @param event Event from Torito.
 * @return Nothing.
 */
void Session::record(const torito::Event& event) {
    std::string text(event.description);
    if (event.detail.find("MODULE_RELOCATION") != std::string::npos) {
        const auto detail = json::parse(event.detail, nullptr, false);
        if (detail.is_object())
            patches_.setBase(detail.value("imageBase", uint64_t{0}));
    }
    if (text.starts_with("Unhandled Exception Breakpoint Hit"))
        crashed_ = true;
    // Events arrive on the execution thread before it parks, so a patch can be applied and resumed here.
    if (engine_ && text.find("Breakpoint Hit") != std::string::npos) {
        try {
            if (patches_.hit(*engine_) && text.starts_with("Code")) {
                text = "Call patch applied";
                engine_->ResumeExecution();
            }
        } catch (const std::exception& error) {
            text = std::string("Call patch failed: ") + error.what();
        }
    }
    std::lock_guard lock(eventMutex_);
    events_.push_back({{"id", next_++},
                       {"type", static_cast<int>(event.type)},
                       {"category", static_cast<int>(event.category)},
                       {"level", LogLevelToString(event.logLevel)},
                       {"text", text},
                       {"detail", event.detail}});
    if (events_.size() > 10000)
        events_.pop_front();
}

/**
 * @brief Say why a paused program is stopped, when it is about to end.
 * @return "crashing", "finishing" or an empty string.
 */
std::string Session::ending() {
    if (!engine_ || !engine_->IsPaused())
        return "";

    if (crashed_)
        return "crashing";

    const auto registers = engine_->ReadRegisters();
    const auto ip = registers.find(registers.contains("RIP") ? "RIP" : "EIP");
    if (!holdAtExit_ || ip == registers.end())
        return "";

    const auto at = engine_->ResolveExportAddress(std::stoull(ip->second, nullptr, 16));
    return at && (at->second == "ExitProcess" || at->second == "RtlExitUserProcess") ? "finishing" : "";
}

/**
 * @brief Choose the file system later loads use.
 * @param root Host folder, or empty for a temporary file system.
 */
void Session::setVfsRoot(const std::string& root) {
    std::lock_guard lock(mutex_);
    if (state_ == "running")
        throw std::runtime_error("Stop the current run first");

    vfsRoot_ = root;
}

/**
 * @brief Add a debugger notice to the event log.
 * @param level Notice kind.
 * @param text Message.
 * @param since For a rewind, the event identifier that output is discarded after.
 * @return Identifier of the added event.
 */
uint64_t Session::notice(const std::string& level, const std::string& text, uint64_t since) {
    std::lock_guard lock(eventMutex_);
    const auto id = next_++;
    events_.push_back({{"id", id}, {"type", 0}, {"category", 0}, {"level", level}, {"text", text}, {"detail", ""}, {"since", since}});
    if (events_.size() > 10000)
        events_.pop_front();
    return id;
}

/**
 * @brief Capture inventory after execution has stopped.
 * @return Nothing.
 */
void Session::capture() {
    std::lock_guard lock(mutex_);
    json data = {{"modules", json::array()}, {"handles", json::array()}, {"files", json::array()}};
    for (const auto& module : engine_->GetLoadedModuleRanges())
        data["modules"].push_back({{"name", module.name}, {"base", module.base}, {"size", module.size}});
    for (const auto& handle : engine_->GetHandles())
        data["handles"].push_back({{"name", handle.name}, {"type", handle.type}, {"handle", handle.handle}});
    for (const auto& file : engine_->GetLoadedFiles())
        data["files"].push_back(file.path);
    inventory_ = std::move(data);
}

/**
 * @brief Stop and join the execution thread.
 * @return Nothing.
 */
Session::~Session() {
    if (engine_)
        engine_->RequestStop();
    if (worker_.joinable())
        worker_.join();
    std::filesystem::remove_all(artifactDir_);
}

/**
 * @brief Load a private uploaded file.
 * @param path Private file path.
 * @param args Guest arguments.
 * @param folder Guest folder the program is dropped into.
 * @param name File name it is dropped as.
 * @return Nothing.
 */
void Session::load(const std::string& path, const std::vector<std::string>& args, const std::string& folder, const std::string& name) {
    if (worker_.joinable()) {
        {
            std::lock_guard lock(mutex_);
            if (state_ == "running")
                throw std::runtime_error("Stop the current run first");
        }
        worker_.join();
    }
    {
        std::lock_guard lock(artifactMutex_);
        for (const auto& entry : std::filesystem::directory_iterator(artifactDir_))
            std::filesystem::remove_all(entry.path());
        artifacts_ = json::array();
        artifactSize_ = 0;
        nextArtifact_ = 1;
    }
    auto config = torito::EngineConfig::DefaultWithTempVfs();
    if (!vfsRoot_.empty()) {
        config.useTemporaryVfsRoot = false;
        config.vfsRoot = vfsRoot_;
    }
    {
        std::lock_guard lock(mutex_);
        std::lock_guard eventLock(eventMutex_);
        events_.clear();
        first_ = next_;
        snapshots_.clear();
    }
    std::lock_guard engineLock(mutex_);
    engine_.reset();
    state_ = "empty";
    patches_.begin(path);
    auto engine = std::make_unique<torito::Engine>(config);
    engine->SetLuaScript(hooks_.script());
    engine->SetPauseOnUnpack(pauseOnUnpack_);
    engine->SetDumpCallback([this](const char*, uint64_t address, const uint8_t* data, uint64_t size) {
        std::ostringstream source;
        source << "memory at 0x" << std::hex << address;
        storeArtifact("dump", source.str(), data, size);
    });
    engine->SetFileCallback(
        [this](const char*, const char* virtualPath, const uint8_t* data, uint64_t size) { storeArtifact("file", virtualPath ? virtualPath : "", data, size); });
    engine->SetEventCallback([this](const torito::Event& event) { record(event); });
    if (!vfsRoot_.empty()) {
        // The engine refuses to overwrite a different file, so clear what an earlier load dropped.
        std::filesystem::remove(std::filesystem::path(vfsRoot_) / "C/Windows/Temp/torito-ui-upload.exe");
        if (!dropped_.empty())
            std::filesystem::remove(dropped_);
    }
    auto guest = engine->DropFile(path, folder, name);
    if (!vfsRoot_.empty()) {
        auto relative = guest.substr(guest.find('\\') + 1);
        std::ranges::replace(relative, '\\', '/');
        dropped_ = std::filesystem::path(vfsRoot_) / guest.substr(0, 1) / relative;
    }
    engine->LoadBinary(guest, args);
    engine_ = std::move(engine);
    // Without relocations the image sits at its preferred base and no relocation event is sent.
    patches_.setBase(preferredBase(path));
    patches_.install(*engine_);
    state_ = "loaded";
    error_.clear();
    // Inventory is captured once execution has stopped.
}

/**
 * @brief Begin execution.
 * @param seconds Time limit in seconds.
 * @param holdAtExit Stop just before the program exits, so snapshots stay usable.
 * @return Nothing.
 */
void Session::run(uint32_t seconds, bool holdAtExit) {
    if (!engine_ || worker_.joinable())
        throw std::runtime_error("Load a binary first");

    {
        std::lock_guard lock(mutex_);
        if (holdAtExit) {
            // Snapshots die with the process, so stop while it is still there.
            engine_->AddApiBreakpoint("kernel32", "ExitProcess");
            engine_->AddApiBreakpoint("ntdll", "RtlExitUserProcess");
        }
        holdAtExit_ = holdAtExit;
        // A crash never reaches an exit call, so the engine has to stop there itself.
        engine_->SetPauseOnCrash(holdAtExit);
        crashed_ = false;
        state_ = "running";
    }
    worker_ = std::thread([this, seconds] {
        try {
            engine_->Start(seconds);
            capture();
            std::lock_guard lock(mutex_);
            state_ = "finished";
        } catch (const std::exception& event) {
            std::lock_guard lock(mutex_);
            state_ = "error";
            error_ = event.what();
        }
    });
}

/**
 * @brief Apply a thread-safe execution command.
 * @param command Command name.
 * @param input Input bytes.
 * @return Nothing.
 */
void Session::command(const std::string& command, const std::string& input) {
    std::lock_guard lock(mutex_);
    if (!engine_ || !worker_.joinable() || state_ != "running")
        throw std::runtime_error("No active run");

    if (command == "resume" || command == "step" || command == "step-api")
        crashed_ = false;
    if (command == "pause") {
        engine_->Pause();
    } else if (command == "resume") {
        engine_->ResumeExecution();
    } else if (command == "step" || command == "step-api") {
        if (!engine_->IsPaused())
            throw std::runtime_error("Execution is not paused");

        if (command == "step")
            engine_->Step();
        else
            engine_->StepToNextApiCall();
    } else if (command == "stop") {
        engine_->RequestStop();
    } else if (command == "stdin") {
        engine_->FeedStdin(input);
    }
}

/**
 * @brief List or change breakpoints before execution begins.
 * @param request Breakpoint action and parameters.
 * @return Active breakpoints.
 */
json Session::breakpoints(const json& request) {
    std::lock_guard lock(mutex_);
    if (!engine_ || (state_ == "running" && !engine_->IsPaused()))
        throw std::runtime_error("Pause execution to edit breakpoints");

    const auto action = request.value("action", std::string("list"));
    const auto type = request.value("type", std::string());
    const auto existing = engine_->GetActiveBreakpoints();
    if (action == "add" && existing.apiBreakpoints.size() + existing.codeBreakpoints.size() >= 256)
        throw std::runtime_error("Breakpoint limit reached");

    updateBreakpoints(request, action, type);
    const auto active = engine_->GetActiveBreakpoints();
    if (active.apiBreakpoints.size() > 1024 || active.codeBreakpoints.size() > 1024)
        throw std::runtime_error("Too many breakpoints to display");

    json apis = json::array();
    for (const auto& api : active.apiBreakpoints)
        if (!holdAtExit_ || (!api.ends_with("!ExitProcess") && !api.ends_with("!RtlExitUserProcess")))
            apis.push_back(api);
    json addresses = json::array();
    for (const auto address : active.codeBreakpoints) {
        if (patches_.internal(address))
            continue;

        std::ostringstream stream;
        stream << "0x" << std::hex << address;
        addresses.push_back(stream.str());
    }
    return {{"api", apis}, {"code", addresses}, {"tls", active.tlsCallbackEnabled}, {"anyApi", active.wildcardApiEnabled}};
}

/**
 * @brief Return status and the last safe inventory.
 * @return Status JSON.
 */
json Session::status() {
    std::lock_guard lock(mutex_);
    return {{"state", engine_ && engine_->IsPaused() ? "paused" : state_},         {"ending", ending()},     {"error", error_}, {"vfs", vfsRoot_},
            {"versions", {{"ui", TORITO_UI_VERSION}, {"engine", TORITO_VERSION}}}, {"inventory", inventory_}};
}

/**
 * @brief Read events after a sequence number.
 * @param after Last seen sequence.
 * @return Event batch, first sequence of this load and oldest retained sequence.
 */
json Session::events(uint64_t after) {
    std::lock_guard lock(eventMutex_);
    json rows = json::array();
    for (const auto& event : events_)
        if (event["id"].get<uint64_t>() > after) {
            rows.push_back(event);
            if (rows.size() == 500)
                break;
        }
    const uint64_t oldest = events_.empty() ? next_ : events_.front()["id"].get<uint64_t>();
    return {{"first", first_}, {"oldest", oldest}, {"events", rows}};
}

/**
 * @brief Inspect a stopped engine or manage its snapshots.
 * @param request Operation and arguments.
 * @return Result.
 */
json Session::debugger(const json& request) {
    std::lock_guard lock(mutex_);
    const auto action = request.value("action", std::string("inspect"));
    const bool browsing = action == "disassemble" || action == "memory";
    if (!engine_ || (state_ != "finished" && !engine_->IsPaused() && !(browsing && state_ == "loaded")))
        throw std::runtime_error("Inspection requires paused or finished execution");

    if (action == "write-register" || action == "write-memory" || action == "force-branch") {
        if (!engine_->IsPaused())
            throw std::runtime_error("Editing requires paused execution");

        if (action == "write-register") {
            const auto name = request.at("name").get<std::string>();
            const auto value = request.at("value").get<std::string>();
            const auto registers = engine_->ReadRegisters();
            if (!registers.contains(name) || value.empty() || value.size() > 16 || value.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos ||
                !engine_->WriteRegister(name, "0x" + value)) {
                throw std::runtime_error("Invalid register or value");
            }
        } else if (action == "write-memory") {
            const auto address = request.at("address").get<std::string>();
            const auto bytes = request.at("bytes").get<std::string>();
            if (address.empty() || address.size() > 16 || address.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos || bytes.empty() || bytes.size() > 8192 ||
                bytes.size() % 2 != 0 || bytes.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
                throw std::runtime_error("Invalid memory write");
            }
            const auto value = std::stoull(address, nullptr, 16);
            if (value > UINT64_MAX - bytes.size() / 2 || !engine_->WriteMemory(value, bytes))
                throw std::runtime_error("Invalid memory write");
        } else if (!engine_->ForceBranch(request.at("taken").get<bool>())) {
            throw std::runtime_error("Current instruction is not a conditional branch");
        }
    } else if (action == "override-return" || action == "override-argument") {
        if (!engine_->IsPaused())
            throw std::runtime_error("API override requires an API stop");

        const auto registers = engine_->ReadRegisters();
        const auto ip = registers.find(registers.contains("RIP") ? "RIP" : "EIP");
        if (ip == registers.end() || !engine_->ResolveExportAddress(std::stoull(ip->second, nullptr, 16)))
            throw std::runtime_error("API override requires an API stop");

        const auto value = request.at("value").get<std::string>();
        if (value.empty() || value.size() > 16 || value.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
            throw std::runtime_error("Invalid override value");

        const auto number = std::stoull(value, nullptr, 16);
        if (action == "override-return") {
            engine_->OverrideReturnValue(number);
        } else {
            const auto index = request.at("index").get<unsigned>();
            if (index > 31)
                throw std::runtime_error("Invalid argument index");

            engine_->OverrideFunctionArgument(index, number);
        }
    } else if (action == "capture") {
        if (!engine_->IsPaused())
            throw std::runtime_error("Snapshots require paused execution");

        if (snapshots_.size() >= 4)
            throw std::runtime_error("Snapshot limit reached (4)");

        snapshots_.emplace(nextSnapshot_, engine_->CaptureSnapshot());
        marks_[nextSnapshot_] = notice("Snapshot", "Snapshot " + std::to_string(nextSnapshot_) + " taken");
        crashMarks_[nextSnapshot_] = crashed_;
        patchMarks_[nextSnapshot_] = patches_.mark();
        ++nextSnapshot_;
    } else if (action == "restore" || action == "delete") {
        const auto id = request.at("id").get<unsigned>();
        auto it = snapshots_.find(id);
        if (it == snapshots_.end())
            throw std::runtime_error("Unknown snapshot");

        if (action == "restore") {
            if (!engine_->IsPaused())
                throw std::runtime_error("Restore requires paused execution");

            engine_->ApplySnapshot(it->second);
            crashed_ = crashMarks_[id];
            patches_.rewind(*engine_, patchMarks_[id]);
            notice("Rewind", "Snapshot " + std::to_string(id) + " restored", marks_[id]);
        } else
            snapshots_.erase(it);
    } else if (action != "inspect" && action != "memory" && action != "disassemble")
        throw std::runtime_error("Invalid debugger action");
    json result = {{"snapshots", json::array()}, {"limit", 4}};
    for (const auto& [id, snapshot] : snapshots_)
        result["snapshots"].push_back(id);
    inspectDebugger(request, action, result);
    return result;
}

/**
 * @brief Apply a breakpoint action.
 * @param request Breakpoint parameters.
 * @param action Requested action.
 * @param type Breakpoint type.
 */
void Session::updateBreakpoints(const json& request, const std::string& action, const std::string& type) {
    if (action != "list") {
        if (action != "add" && action != "remove")
            throw std::runtime_error("Invalid breakpoint action");

        const bool enabled = action == "add";
        if (type == "api") {
            const auto module = request.at("module").get<std::string>();
            const auto name = request.at("function").get<std::string>();
            if (module.empty() || name.empty() || module.size() > 128 || name.size() > 128)
                throw std::runtime_error("Invalid API breakpoint");

            if (enabled)
                engine_->AddApiBreakpoint(module, name);
            else
                engine_->RemoveApiBreakpoint(module, name);
        } else if (type == "code") {
            const auto address = request.at("address").get<std::string>();
            if (address.empty() || address.size() > 18 || address.find_first_not_of("0123456789abcdefABCDEFxX") != std::string::npos || address[0] == '-')
                throw std::runtime_error("Invalid address");

            size_t consumed = 0;
            const auto value = std::stoull(address, &consumed, 16);
            if (consumed != address.size())
                throw std::runtime_error("Invalid address");

            const bool needed = patches_.userBreakpoint(value, enabled);
            if (enabled)
                engine_->AddCodeBreakpoint(value);
            else if (!needed)
                engine_->RemoveCodeBreakpoint(value);
        } else if (type == "tls") {
            engine_->SetBreakOnTlsCallback(enabled);
        } else if (type == "any-api") {
            engine_->SetBreakOnAnyApiCall(enabled, false);
        } else {
            throw std::runtime_error("Invalid breakpoint type");
        }
    }
}

/**
 * @brief Read the requested debugger state.
 * @param request Inspection parameters.
 * @param action Requested operation.
 * @param result Destination for inspection data.
 */
void Session::inspectDebugger(const json& request, const std::string& action, json& result) {
    if (action == "memory") {
        const auto address = request.at("address").get<std::string>();
        const auto size = request.at("size").get<unsigned>();
        if (address.empty() || address.size() > 18 || address.find_first_not_of("0123456789abcdefABCDEFxX") != std::string::npos || size == 0 || size > 4096)
            throw std::runtime_error("Invalid memory range");

        size_t used = 0;
        const auto value = std::stoull(address, &used, 16);
        if (used != address.size() || value > UINT64_MAX - size)
            throw std::runtime_error("Invalid memory range");

        result["memory"] = engine_->ReadMemory(value, size);
    } else if (action == "disassemble") {
        const auto value = patches_.resolve(*engine_, request.at("address").get<std::string>());
        result["base"] = toHex(patches_.base());
        result["instructions"] = annotate(*engine_, engine_->Disassemble(value, 64));
    } else if (action == "inspect" || action == "restore") {
        auto registers = engine_->ReadRegisters();
        result["registers"] = registers;
        auto pointer = [&](const char* a, const char* b) -> uint64_t {
            auto it = registers.find(a);
            if (it == registers.end())
                it = registers.find(b);
            return it == registers.end() ? 0 : std::stoull(it->second, nullptr, 16);
        };
        result["instructions"] = annotate(*engine_, engine_->Disassemble(pointer("RIP", "EIP"), 24));
        result["stack"] = json::array();
        for (const auto& line : engine_->ReadStack(pointer("RSP", "ESP"), 16))
            result["stack"].push_back(stackLine(line));
        result["ending"] = ending();
        result["map"] = json::array();
        for (const auto& region : engine_->GetMemoryMap()) {
            if (result["map"].size() == 4096)
                break;

            result["map"].push_back({{"base", region.base}, {"size", region.size}, {"perms", region.perms}});
        }
        result["modules"] = json::array();
        for (const auto& module : engine_->GetLoadedModuleRanges()) {
            if (result["modules"].size() == 1024)
                break;

            result["modules"].push_back({{"name", module.name}, {"base", module.base}, {"size", module.size}});
        }
    }
}

/**
 * @brief Access hook overrides.
 * @return Hook store.
 */
Hooks& Session::hooks() {
    return hooks_;
}

/**
 * @brief Store a callback payload within the artifact limits.
 * @param kind Server-selected artifact kind.
 * @param source Guest path or dump address.
 * @param data Callback bytes.
 * @param size Number of bytes.
 */
void Session::storeArtifact(const std::string& kind, const std::string& source, const uint8_t* data, uint64_t size) {
    std::lock_guard lock(artifactMutex_);
    constexpr uint64_t limit = 16 * 1024 * 1024;
    if (artifacts_.size() >= 64 || size > limit - artifactSize_)
        return;

    const auto id = std::to_string(nextArtifact_++);
    const auto name = kind + "-" + id + ".bin";
    std::ofstream file(std::filesystem::path(artifactDir_) / id, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data), size);
    file.close();
    if (!file) {
        std::filesystem::remove(std::filesystem::path(artifactDir_) / id);
        return;
    }
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256(data, size, digest);
    constexpr char hex[] = "0123456789abcdef";
    std::string hash;
    for (auto byte : digest) {
        hash += hex[byte >> 4];
        hash += hex[byte & 15];
    }
    artifacts_.push_back({{"id", id}, {"name", name}, {"source", source}, {"size", size}, {"sha256", hash}});
    artifactSize_ += size;
}

/**
 * @brief List captured artifacts.
 * @return Artifact metadata and limits.
 */
json Session::artifacts() {
    std::lock_guard lock(artifactMutex_);
    return {{"artifacts", artifacts_}, {"maxCount", 64}, {"maxBytes", 16 * 1024 * 1024}};
}

/**
 * @brief Read an artifact by its server-generated identifier.
 * @param id Artifact identifier.
 * @return Artifact bytes.
 */
std::string Session::artifact(const std::string& id) {
    std::lock_guard lock(artifactMutex_);
    for (const auto& item : artifacts_) {
        if (item["id"] == id) {
            std::ifstream file(std::filesystem::path(artifactDir_) / id, std::ios::binary);
            if (!file)
                break;

            return std::string(std::istreambuf_iterator<char>(file), {});
        }
    }
    throw std::runtime_error("Unknown artifact");
}

/**
 * @brief Set the unpack pause policy while execution is stopped.
 * @param enabled Whether to pause.
 */
void Session::setPauseOnUnpack(bool enabled) {
    std::lock_guard lock(mutex_);
    if (state_ == "running")
        throw std::runtime_error("Set unpack policy before execution");

    pauseOnUnpack_ = enabled;
    if (engine_)
        engine_->SetPauseOnUnpack(enabled);
}

/**
 * @brief List, add or remove call patches.
 * @param request Patch action and parameters.
 * @return Current patches.
 */
json Session::patches(const json& request) {
    std::lock_guard lock(mutex_);
    const auto action = request.value("action", std::string("list"));
    if (action != "list") {
        if (!engine_ || (state_ == "running" && !engine_->IsPaused()))
            throw std::runtime_error("Pause execution to edit patches");

        if (action == "add")
            patches_.add(*engine_, request);
        else if (action == "remove")
            patches_.remove(*engine_, parseHex(request.at("address").get<std::string>()));
        else
            throw std::runtime_error("Invalid patch action");
    }
    return {{"patches", patches_.list()}};
}
