#ifndef TORITO_UI_CALL_PATCHES_HPP
#define TORITO_UI_CALL_PATCHES_HPP

#include <torito-ui/Annotate.hpp>
#include <torito-ui/Common.hpp>

/**
 * @brief Argument and return value overrides attached to individual call instructions.
 */
class CallPatches {
private:
    /**
     * @brief Changes applied each time one call instruction runs.
     */
    struct Patch {
        std::map<unsigned, uint64_t> args; ///< Argument index to replacement value.
        bool jump = false;                 ///< Set when the instruction is a jump, which returns to its caller's caller.
        std::optional<uint64_t> result;    ///< Replacement return value.
        uint64_t length = 0;               ///< Size of the call instruction in bytes.
        bool armed = false;                ///< Set once the call ran and its return is still due.
    };

    /**
     * @brief A return still due from a patched jump.
     */
    struct Frame {
        uint64_t address = 0; ///< Return address.
        uint64_t stack = 0;   ///< Stack pointer expected after the return.
        uint64_t patch = 0;   ///< Key of the patch whose current value applies on return.
    };

    uint64_t base_ = 0;              ///< Load address of the main image.
    uint64_t entry_ = 0;             ///< Entry point offset inside the image.
    uint64_t fingerprint_ = 0;       ///< Identifies the program the patches belong to.
    std::vector<Frame> frames_;      ///< Returns still due from patched jumps.
    uint64_t imageSize_ = 0;         ///< Size of the main image.
    mutable std::mutex mutex_;       ///< Protects the patches against the execution thread.
    std::map<uint64_t, Patch> rows_; ///< Patches keyed by image offset, or by address outside the image.
    std::set<uint64_t> userCode_;    ///< Addresses the user set breakpoints on.
    bool wide_ = true;               ///< Whether the program is 64-bit.

    /**
     * @brief Convert an absolute address into a storage key.
     * @param address Absolute address.
     * @return Image offset, or the address itself when outside the image.
     */
    [[nodiscard]] uint64_t key(uint64_t address) const;

    /**
     * @brief Convert a storage key back into an absolute address.
     * @param stored Storage key.
     * @return Absolute address in the current load.
     */
    [[nodiscard]] uint64_t address(uint64_t stored) const;

    /**
     * @brief Remember where a patched jump will return so its return value can be replaced.
     * @param engine Engine paused on the jump.
     * @param patch Patch for the jump.
     */
    void expectReturn(torito::Engine& engine, const Patch& patch);

    /**
     * @brief Tell whether any patch needs a breakpoint at an address.
     * @param at Address.
     * @return True when a patched instruction or a due return is there.
     */
    [[nodiscard]] bool needs(uint64_t at) const;

    /**
     * @brief Write the replacement arguments of a call that is about to run.
     * @param engine Paused engine.
     * @param patch Patch for the call.
     */
    void writeArguments(torito::Engine& engine, const Patch& patch) const;

public:
    /**
     * @brief What the patches were waiting for when a snapshot was taken.
     */
    struct Mark {
        std::set<uint64_t> armed;  ///< Patched calls whose return was still due.
        std::vector<Frame> frames; ///< Returns due from patched jumps.
    };

    /**
     * @brief Remember what the patches are waiting for, to go with a snapshot.
     * @return Current state.
     */
    [[nodiscard]] Mark mark() const;

    /**
     * @brief Follow a restored snapshot, applying the current patch to a call the program is stopped on.
     * @param engine Engine that was just restored.
     * @param mark State taken with that snapshot.
     */
    void rewind(torito::Engine& engine, const Mark& mark);

    /**
     * @brief Add or replace the patch on a call instruction.
     * @param engine Loaded or paused engine.
     * @param request Address, optional return value and argument list.
     */
    void add(torito::Engine& engine, const nlohmann::json& request);

    /**
     * @brief Get the load address of the main image.
     * @return Load address, or zero when nothing is loaded.
     */
    [[nodiscard]] uint64_t base() const;

    /**
     * @brief Turn a user address into a place to start disassembling.
     * @param engine Loaded or paused engine.
     * @param text Hexadecimal address, "entry", "+offset" into the image or "caller:address" of a return address.
     * @return Absolute address.
     */
    [[nodiscard]] uint64_t resolve(torito::Engine& engine, const std::string& text) const;

    /**
     * @brief Start a new load, keeping patches only when the program is unchanged.
     * @param path Uploaded program.
     */
    void begin(const std::string& path);

    /**
     * @brief Record the load address of the main image; later calls are ignored.
     * @param base Load address.
     */
    void setBase(uint64_t base);

    /**
     * @brief Set the breakpoints that drive the stored patches.
     * @param engine Freshly loaded engine.
     */
    void install(torito::Engine& engine);

    /**
     * @brief Apply whatever patch belongs to the current instruction.
     * @param engine Engine stopped at a breakpoint.
     * @return True when the stop exists only for a patch and execution should continue.
     */
    [[nodiscard]] bool hit(torito::Engine& engine);

    /**
     * @brief List the patches at their current addresses.
     * @return Patch rows.
     */
    [[nodiscard]] nlohmann::json list() const;

    /**
     * @brief Remove the patch on a call instruction.
     * @param engine Loaded or paused engine.
     * @param at Call address.
     */
    void remove(torito::Engine& engine, uint64_t at);

    /**
     * @brief Note that the user added or removed a breakpoint.
     * @param at Breakpoint address.
     * @param added True when added.
     * @return True when a patch still needs the engine breakpoint.
     */
    bool userBreakpoint(uint64_t at, bool added);

    /**
     * @brief Tell whether a breakpoint exists only to serve a patch.
     * @param at Breakpoint address.
     * @return True when the user did not set it.
     */
    [[nodiscard]] bool internal(uint64_t at) const;
};

/**
 * @brief Parse an unsigned hexadecimal string.
 * @param text One to sixteen hexadecimal digits with an optional 0x prefix.
 * @return Parsed value.
 */
[[nodiscard]] uint64_t parseHex(const std::string& text);

/**
 * @brief Turn a stack line from the engine, whose value is in memory byte order, into "address: 0xvalue".
 * @param line Line from Engine::ReadStack.
 * @return Readable line, unchanged when it holds no value.
 */
[[nodiscard]] std::string stackLine(const std::string& line);

/**
 * @brief Format a value as a 0x-prefixed hexadecimal string.
 * @param value Value.
 * @return Text.
 */
[[nodiscard]] std::string toHex(uint64_t value);

#endif
