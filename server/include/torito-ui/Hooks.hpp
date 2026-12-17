#ifndef TORITO_UI_HOOKS_HPP
#define TORITO_UI_HOOKS_HPP

#include <torito-ui/Common.hpp>

/**
 * @brief Manage known hook overrides.
 */
class Hooks {
private:
    std::filesystem::path directory_; ///< User override directory.
    nlohmann::json entries_;          ///< Known hook manifest.

    /**
     * @brief Find a manifest entry.
     * @param name DLL and API name.
     * @return Matching entry.
     */
    nlohmann::json find(const std::string& name) const;
    /**
     * @brief Find the file for an entry.
     * @param entry Manifest entry.
     * @return File path.
     */
    std::filesystem::path path(const nlohmann::json& entry) const;

public:
    /**
     * @brief Load the manifest and open the override directory.
     * @param directory User directory.
     */
    explicit Hooks(const std::string& directory);

    /**
     * @brief List known hooks.
     * @return Hook metadata.
     */
    nlohmann::json list() const;

    /**
     * @brief Read one known hook.
     * @param name DLL and API name.
     * @return Source and metadata.
     */
    nlohmann::json read(const std::string& name) const;

    /**
     * @brief Assemble isolated overrides.
     * @return Lua script.
     */
    std::string script() const;

    /**
     * @brief Save or remove a known override.
     * @param name DLL and API name.
     * @param source Source, or null to remove.
     */
    void write(const std::string& name, const nlohmann::json& source);
};

#endif
