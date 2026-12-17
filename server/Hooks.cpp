#include <torito-ui/Hooks.hpp>

/**
 * @brief Read a file as text.
 * @param path File path.
 * @return File contents.
 */
static std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot read hook source");

    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/**
 * @brief Load the manifest and open the override directory.
 * @param directory User directory.
 */
Hooks::Hooks(const std::string& directory) : directory_(directory) {
    std::filesystem::create_directories(directory_);
    std::filesystem::permissions(directory_, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace);
    entries_ = nlohmann::json::parse(readFile(dataFolder("../share/torito/hooks", BUILTIN_HOOKS_DIR) / "manifest.json"))["hooks"];
}

/**
 * @brief Find a manifest entry.
 * @param name DLL and API name.
 * @return Matching entry.
 */
nlohmann::json Hooks::find(const std::string& name) const {
    for (const auto& entry : entries_)
        if (entry["dll"].get<std::string>() + "!" + entry["export"].get<std::string>() == name)
            return entry;

    throw std::runtime_error("Unknown hook");
}

/**
 * @brief Find the file for an entry.
 * @param entry Manifest entry.
 * @return File path.
 */
std::filesystem::path Hooks::path(const nlohmann::json& entry) const {
    return directory_ / (entry["dll"].get<std::string>() + "!" + entry["export"].get<std::string>() + ".lua");
}

/**
 * @brief List known hooks.
 * @return Hook metadata.
 */
nlohmann::json Hooks::list() const {
    auto result = nlohmann::json::array();
    for (const auto& entry : entries_) {
        result.push_back({{"name", entry["dll"].get<std::string>() + "!" + entry["export"].get<std::string>()},
                          {"dll", entry["dll"]},
                          {"api", entry["export"]},
                          {"kind", entry["category"] == "edit" ? "Lua" : "C++"},
                          {"modified", std::filesystem::is_regular_file(path(entry))}});
    }
    return result;
}

/**
 * @brief Read one known hook.
 * @param name DLL and API name.
 * @return Source and metadata.
 */
nlohmann::json Hooks::read(const std::string& name) const {
    auto entry = find(name);
    bool modified = std::filesystem::is_regular_file(path(entry));
    std::string builtin;
    if (entry["category"] == "edit") {
        auto base = std::filesystem::path(entry["base"].get<std::string>()).filename();
        builtin = readFile(dataFolder("../share/torito/hooks", BUILTIN_HOOKS_DIR) / base);
    }
    auto starter = "torito.wrap(\"" + name + "\", function(proc)\n    return proc:original()\nend)\n";
    return {{"name", name},
            {"kind", entry["category"] == "edit" ? "Lua" : "C++"},
            {"builtin", builtin},
            {"source", modified ? readFile(path(entry)) : starter},
            {"modified", modified}};
}

/**
 * @brief Save or remove a known override.
 * @param name DLL and API name.
 * @param source Source, or null to remove.
 */
void Hooks::write(const std::string& name, const nlohmann::json& source) {
    auto entry = find(name);
    auto target = path(entry);
    if (source.is_null()) {
        std::filesystem::remove(target);
        return;
    }
    auto text = source.get<std::string>();
    if (text.size() > 65536 || (!text.empty() && text[0] == '\x1b'))
        throw std::runtime_error("Hook source exceeds limit or is not text");

    lua_State* lua = luaL_newstate();
    if (!lua)
        throw std::runtime_error("Cannot create Lua compiler");

    if (luaL_loadbufferx(lua, text.data(), text.size(), "hook", "t") != LUA_OK) {
        std::string error = lua_tostring(lua, -1);
        lua_close(lua);
        throw std::runtime_error(error);
    }
    lua_close(lua);
    auto temp = target;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    if (!out)
        throw std::runtime_error("Cannot save hook");

    std::filesystem::rename(temp, target);
}

/**
 * @brief Assemble isolated overrides.
 * @return Lua script.
 */
std::string Hooks::script() const {
    std::string result;
    for (const auto& entry : entries_) {
        auto file = path(entry);
        if (!std::filesystem::is_regular_file(file))
            continue;

        auto name = entry["dll"].get<std::string>() + "!" + entry["export"].get<std::string>();
        auto source = readFile(file);
        if (source.size() > 65536 || (!source.empty() && source[0] == '\x1b'))
            continue;

        lua_State* lua = luaL_newstate();
        if (!lua)
            throw std::runtime_error("Cannot create Lua compiler");

        bool valid = luaL_loadbufferx(lua, source.data(), source.size(), "hook", "t") == LUA_OK;
        lua_close(lua);
        if (!valid)
            continue;

        // Stage registrations until the override has initialized successfully.
        result += "\ndo local real = torito; local torito = setmetatable({}, {__index = real}); local pending = {}\n";
        result += "torito.hook = function(n, ...) if n == " + nlohmann::json(name).dump() + " then pending[#pending+1] = {real.hook, n, ...} end end\n";
        result += "torito.wrap = function(n, ...) if n == " + nlohmann::json(name).dump() + " then pending[#pending+1] = {real.wrap, n, ...} end end\n";
        result += "local ok = pcall(function()\n" + source + "\nend); if ok then for _, args in ipairs(pending) do pcall(args[1], table.unpack(args, 2)) end end end\n";
    }
    return result;
}
