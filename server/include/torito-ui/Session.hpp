#ifndef TORITO_UI_SESSION_HPP
#define TORITO_UI_SESSION_HPP

#include <torito-ui/Annotate.hpp>
#include <torito-ui/CallPatches.hpp>
#include <torito-ui/Hooks.hpp>

using json = nlohmann::json;

/**
 * @brief Own an engine and its execution state.
 */
class Session {
private:
    std::string artifactDir_;                                                                             ///< Private artifact directory.
    std::mutex artifactMutex_;                                                                            ///< Protects artifact files and metadata from execution callbacks.
    json artifacts_ = json::array();                                                                      ///< Captured artifact metadata.
    uint64_t artifactSize_ = 0;                                                                           ///< Total captured bytes.
    CallPatches patches_;                                                                                 ///< Per-call argument and return overrides.
    std::unique_ptr<torito::Engine> engine_;                                                              ///< Current engine.
    std::string error_;                                                                                   ///< Most recent error.
    std::mutex eventMutex_;                                                                               ///< Protects callback events independently of engine operations.
    std::deque<json> events_;                                                                             ///< Recent events.
    uint64_t first_ = 1;                                                                                  ///< First event sequence of the loaded binary.
    Hooks hooks_;                                                                                         ///< Hook overrides.
    json inventory_ = {{"modules", json::array()}, {"handles", json::array()}, {"files", json::array()}}; ///< Last safe inventory.
    std::mutex mutex_;                                                                                    ///< Protects session state.
    uint64_t next_ = 1;                                                                                   ///< Next event sequence.
    unsigned nextArtifact_ = 1;                                                                           ///< Next server-generated artifact identifier.
    unsigned nextSnapshot_ = 1;                                                                           ///< Next snapshot identifier.
    bool pauseOnUnpack_ = false;                                                                          ///< Pause at unpacking candidates.
    std::filesystem::path dropped_;                                                                       ///< Host copy of the last upload in the VFS.
    bool holdAtExit_ = false;                                                                             ///< Set once the exit breakpoints are in place.
    std::map<unsigned, torito::Snapshot> snapshots_;                                                      ///< In-memory snapshots for this session.
    std::map<unsigned, uint64_t> marks_;                                                                  ///< Event identifier at which each snapshot was taken.
    std::map<unsigned, CallPatches::Mark> patchMarks_;                                                    ///< Patch state that goes with each snapshot.
    std::map<unsigned, bool> crashMarks_;                                                                 ///< Whether each snapshot was taken while stopped on a crash.
    std::atomic<bool> crashed_{false};                                                                    ///< Set while stopped on an unhandled exception.
    std::string state_ = "empty";                                                                         ///< Session state.
    std::string vfsRoot_;                                                                                 ///< Configured VFS root, or empty for a temporary root.
    std::thread worker_;                                                                                  ///< Execution thread.

    /**
     * @brief Capture inventory after execution has stopped.
     * @return Nothing.
     */
    void capture();

    /**
     * @brief Read the requested debugger state.
     * @param request Inspection parameters.
     * @param action Requested operation.
     * @param result Destination for inspection data.
     */
    void inspectDebugger(const json& request, const std::string& action, json& result);

    /**
     * @brief Record an engine event.
     * @param event Event from Torito.
     * @return Nothing.
     */
    void record(const torito::Event& event);

    /**
     * @brief Store a callback payload within the artifact limits.
     * @param kind Server-selected artifact kind.
     * @param source Guest path or dump address, shown to the user and never used as a host path.
     * @param data Callback bytes.
     * @param size Number of bytes.
     */
    void storeArtifact(const std::string& kind, const std::string& source, const uint8_t* data, uint64_t size);

    /**
     * @brief Apply a breakpoint action.
     * @param request Breakpoint parameters.
     * @param action Requested action.
     * @param type Breakpoint type.
     */
    void updateBreakpoints(const json& request, const std::string& action, const std::string& type);

    /**
     * @brief Add a debugger notice to the event log.
     * @param level Notice kind.
     * @param text Message.
     * @param since For a rewind, the event identifier that output is discarded after.
     * @return Identifier of the added event.
     */
    uint64_t notice(const std::string& level, const std::string& text, uint64_t since = 0);

    /**
     * @brief Say why a paused program is stopped, when it is about to end.
     * @return "crashing", "finishing" or an empty string.
     */
    [[nodiscard]] std::string ending();

public:
    /**
     * @brief Choose the file system later loads use.
     * @param root Host folder, or empty for a temporary file system.
     */
    void setVfsRoot(const std::string& root);

    /**
     * @brief Create a session with a fixed VFS root.
     * @param vfsRoot Host VFS root, or empty for a temporary root.
     * @param hooksDir Hook override directory.
     * @return Nothing.
     */
    explicit Session(std::string vfsRoot = {}, std::string hooksDir = {});

    /**
     * @brief Stop and join the execution thread.
     * @return Nothing.
     */
    ~Session();

    /**
     * @brief Read an artifact by its server-generated identifier.
     * @param id Artifact identifier.
     * @return Artifact bytes.
     */
    [[nodiscard]] std::string artifact(const std::string& id);

    /**
     * @brief List captured artifacts.
     * @return Artifact metadata and limits.
     */
    [[nodiscard]] json artifacts();

    /**
     * @brief List or change breakpoints before execution begins.
     * @param request Breakpoint action and parameters.
     * @return Active breakpoints.
     */
    [[nodiscard]] json breakpoints(const json& request);

    /**
     * @brief List, add or remove call patches.
     * @param request Patch action and parameters.
     * @return Current patches.
     */
    [[nodiscard]] json patches(const json& request);

    /**
     * @brief Apply a thread-safe execution command.
     * @param command Command name.
     * @param input Input bytes.
     * @return Nothing.
     */
    void command(const std::string& command, const std::string& input = {});

    /**
     * @brief Inspect paused state or manage snapshots.
     * @param request Requested operation.
     * @return Result JSON.
     */
    [[nodiscard]] json debugger(const json& request);
    /**
     * @brief Read events after a sequence number.
     * @param after Last seen sequence.
     * @return Event batch, first sequence of this load and oldest retained sequence.
     */
    [[nodiscard]] json events(uint64_t after);

    /**
     * @brief Access hook overrides.
     * @return Hook store.
     */
    Hooks& hooks();

    /**
     * @brief Load a private uploaded file.
     * @param path Private file path.
     * @param args Guest arguments.
     * @param folder Guest folder the program is dropped into.
     * @param name File name it is dropped as.
     * @return Nothing.
     */
    void load(const std::string& path, const std::vector<std::string>& args, const std::string& folder, const std::string& name);

    /**
     * @brief Begin execution.
     * @param seconds Time limit in seconds.
     * @param holdAtExit Stop just before the program exits, so snapshots stay usable.
     * @return Nothing.
     */
    void run(uint32_t seconds, bool holdAtExit);

    /**
     * @brief Set the unpack pause policy while execution is stopped.
     * @param enabled Whether to pause.
     */
    void setPauseOnUnpack(bool enabled);

    /**
     * @brief Return status and the last safe inventory.
     * @return Status JSON.
     */
    [[nodiscard]] json status();
};

#endif
