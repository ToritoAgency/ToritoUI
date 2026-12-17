#include <torito-ui/CallPatches.hpp>

/**
 * @brief Read a register by either its 64-bit or 32-bit name.
 * @param engine Paused engine.
 * @param wide Whether the program is 64-bit.
 * @param name Register name without the R or E prefix.
 * @return Register value.
 */
static uint64_t readRegister(torito::Engine& engine, bool wide, const std::string& name) {
    const auto registers = engine.ReadRegisters();
    const auto found = registers.find((wide ? "R" : "E") + name);
    return found == registers.end() ? 0 : std::stoull(found->second, nullptr, 16);
}

/**
 * @brief Write a little-endian value into guest memory.
 * @param engine Paused engine.
 * @param at Destination address.
 * @param value Value.
 * @param width Number of bytes.
 */
static void writeValue(torito::Engine& engine, uint64_t at, uint64_t value, unsigned width) {
    constexpr char digits[] = "0123456789abcdef";
    std::string bytes;
    for (unsigned i = 0; i < width; ++i) {
        const auto byte = static_cast<unsigned char>(value >> (8 * i));
        bytes += digits[byte >> 4];
        bytes += digits[byte & 15];
    }
    if (!engine.WriteMemory(at, bytes))
        throw std::runtime_error("Could not write argument");
}

/**
 * @brief Parse an unsigned hexadecimal string.
 * @param text One to sixteen hexadecimal digits with an optional 0x prefix.
 * @return Parsed value.
 */
uint64_t parseHex(const std::string& text) {
    const auto digits = text.starts_with("0x") || text.starts_with("0X") ? text.substr(2) : text;
    if (digits.empty() || digits.size() > 16 || digits.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        throw std::runtime_error("Expected a hexadecimal value");

    return std::stoull(digits, nullptr, 16);
}

/**
 * @brief Turn a stack line from the engine, whose value is in memory byte order, into "address: 0xvalue".
 * @param line Line from Engine::ReadStack.
 * @return Readable line, unchanged when it holds no value.
 */
std::string stackLine(const std::string& line) {
    const auto separator = line.find(": ");
    if (separator == std::string::npos)
        return line;

    std::string value;
    for (auto at = line.size(); at >= separator + 4; at -= 2)
        value += line.substr(at - 2, 2);
    return value.empty() ? line : line.substr(0, separator) + ": " + toHex(parseHex(value));
}

/**
 * @brief Format a value as a 0x-prefixed hexadecimal string.
 * @param value Value.
 * @return Text.
 */
std::string toHex(uint64_t value) {
    std::ostringstream stream;
    stream << "0x" << std::hex << value;
    return stream.str();
}

/**
 * @brief Convert an absolute address into a storage key.
 * @param address Absolute address.
 * @return Image offset, or the address itself when outside the image.
 */
uint64_t CallPatches::key(uint64_t address) const {
    const bool inside = base_ != 0 && address >= base_ && address - base_ < imageSize_;
    return inside ? address - base_ : address;
}

/**
 * @brief Convert a storage key back into an absolute address.
 * @param stored Storage key.
 * @return Absolute address in the current load.
 */
uint64_t CallPatches::address(uint64_t stored) const {
    return stored < imageSize_ ? base_ + stored : stored;
}

/**
 * @brief Write the replacement arguments of a call that is about to run.
 * @param engine Paused engine.
 * @param patch Patch for the call.
 */
void CallPatches::writeArguments(torito::Engine& engine, const Patch& patch) const {
    constexpr const char* names[] = {"RCX", "RDX", "R8", "R9"};
    // At a jump the return address is already on the stack, ahead of the stack arguments.
    const uint64_t skip = patch.jump ? (wide_ ? 8 : 4) : 0;
    for (const auto& [index, value] : patch.args)
        if (wide_ && index < 4)
            engine.WriteRegister(names[index], toHex(value));
        else if (wide_)
            writeValue(engine, readRegister(engine, true, "SP") + skip + 0x20 + 8 * (index - 4), value, 8);
        else
            writeValue(engine, readRegister(engine, false, "SP") + skip + 4 * index, value, 4);
}

/**
 * @brief Add or replace the patch on a call instruction.
 * @param engine Loaded or paused engine.
 * @param request Address, optional return value and argument list.
 */
void CallPatches::add(torito::Engine& engine, const nlohmann::json& request) {
    const auto at = parseHex(request.at("address").get<std::string>());
    const auto instructions = engine.Disassemble(at, 1);
    const bool call = !instructions.empty() && instructions[0].mnemonic == "call";
    const bool jump = !instructions.empty() && instructions[0].mnemonic == "jmp" && annotate(engine, instructions)[0].value("patchable", false);
    if (!call && !jump)
        throw std::runtime_error("Only calls and jumps that leave the program can be patched");

    Patch patch;
    patch.jump = jump;
    const auto& bytes = instructions[0].bytes;
    patch.length = (bytes.size() - std::count(bytes.begin(), bytes.end(), ' ')) / 2;
    if (request.contains("return") && !request["return"].is_null())
        patch.result = parseHex(request["return"].get<std::string>());
    for (const auto& argument : request.value("args", nlohmann::json::array())) {
        const auto index = argument.at("index").get<unsigned>();
        if (index > 15)
            throw std::runtime_error("Argument index must be 0 to 15");

        patch.args[index] = parseHex(argument.at("value").get<std::string>());
    }
    if (patch.args.empty() && !patch.result)
        throw std::runtime_error("Enter a return value or an argument");

    {
        std::lock_guard lock(mutex_);
        if (rows_.size() >= 64 && !rows_.contains(key(at)))
            throw std::runtime_error("Patch limit reached (64)");

        rows_[key(at)] = patch;
    }
    bool userStops = false;
    {
        std::lock_guard lock(mutex_);
        userStops = userCode_.contains(at);
    }
    // Setting the user's own breakpoint again would stop a second time on the same spot.
    if (!userStops)
        engine.AddCodeBreakpoint(at);
    if (!patch.jump)
        engine.AddCodeBreakpoint(at + patch.length);
    if (!engine.IsPaused())
        return;

    // A call that is current, or already running, reports no further hit at its address, so arm it now.
    const auto top = engine.ReadStack(readRegister(engine, wide_, "SP"), 1);
    const bool inside = !patch.jump && !top.empty() && stackLine(top[0]).ends_with(": " + toHex(at + patch.length));
    const bool current = readRegister(engine, wide_, "IP") == at;
    if (current || inside) {
        std::lock_guard lock(mutex_);
        if (current)
            writeArguments(engine, patch);
        if (patch.jump)
            expectReturn(engine, patch);
        else
            rows_[key(at)].armed = true;
    } else if (!patch.jump && patch.result && readRegister(engine, wide_, "IP") == at + patch.length) {
        // Stopped right after the call: nothing has read the result yet, so it can still be replaced.
        engine.WriteRegister(wide_ ? "RAX" : "EAX", toHex(*patch.result));
    }
}

/**
 * @brief Remember what the patches are waiting for, to go with a snapshot.
 * @return Current state.
 */
CallPatches::Mark CallPatches::mark() const {
    std::lock_guard lock(mutex_);
    Mark mark;
    mark.frames = frames_;
    for (const auto& [stored, patch] : rows_)
        if (patch.armed)
            mark.armed.insert(stored);
    return mark;
}

/**
 * @brief Follow a restored snapshot, applying the current patch to a call the program is stopped on.
 * @param engine Engine that was just restored.
 * @param mark State taken with that snapshot.
 */
void CallPatches::rewind(torito::Engine& engine, const Mark& mark) {
    std::lock_guard lock(mutex_);
    frames_ = mark.frames;
    for (const auto& frame : frames_)
        engine.AddCodeBreakpoint(frame.address);
    const auto at = readRegister(engine, wide_, "IP");
    for (auto& [stored, patch] : rows_) {
        patch.armed = mark.armed.contains(stored);
        // A snapshot taken right after the call still holds the result of the patch as it was then.
        if (!patch.jump && patch.result && at == address(stored) + patch.length)
            engine.WriteRegister(wide_ ? "RAX" : "EAX", toHex(*patch.result));
        // The restore brought back the old arguments, and no new breakpoint hit will arrive to replace them.
        if (at == address(stored)) {
            writeArguments(engine, patch);
            if (patch.jump)
                expectReturn(engine, patch);
            else
                patch.armed = true;
        }
    }
}

/**
 * @brief Get the load address of the main image.
 * @return Load address, or zero when nothing is loaded.
 */
uint64_t CallPatches::base() const {
    std::lock_guard lock(mutex_);
    return base_;
}

/**
 * @brief Find an address before a return address from which decoding lands on the call that produced it.
 * @param engine Loaded or paused engine.
 * @param after Return address.
 * @return Start address, or the return address when no call precedes it.
 */
static uint64_t findCaller(torito::Engine& engine, uint64_t after) {
    for (uint64_t back = 48; back >= 2; --back) {
        for (const auto& instruction : engine.Disassemble(after - back, 48)) {
            const auto& bytes = instruction.bytes;
            const auto length = (bytes.size() - std::count(bytes.begin(), bytes.end(), ' ')) / 2;
            if (instruction.address + length == after && instruction.mnemonic == "call")
                return after - back;

            if (instruction.address + length >= after)
                break;
        }
    }
    return after;
}

/**
 * @brief Turn a user address into a place to start disassembling.
 * @param engine Loaded or paused engine.
 * @param text Hexadecimal address, "entry", "+offset" into the image or "caller:address" of a return address.
 * @return Absolute address.
 */
uint64_t CallPatches::resolve(torito::Engine& engine, const std::string& text) const {
    if (text.starts_with("caller:"))
        return findCaller(engine, parseHex(text.substr(7)));

    std::lock_guard lock(mutex_);
    if (text == "entry")
        return base_ + entry_;

    return text.starts_with("+") ? base_ + parseHex(text.substr(1)) : parseHex(text);
}

/**
 * @brief Start a new load, keeping patches only when the program is unchanged.
 * @param path Uploaded program.
 */
void CallPatches::begin(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    const std::string image{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto field = [&image](size_t offset, size_t width) {
        uint64_t value = 0;
        if (offset + width <= image.size())
            std::memcpy(&value, image.data() + offset, width);
        return value;
    };
    const auto optional = field(0x3c, 4) + 24;
    const auto fingerprint = std::hash<std::string>{}(image);
    std::lock_guard lock(mutex_);
    if (fingerprint != fingerprint_)
        rows_.clear();
    fingerprint_ = fingerprint;
    userCode_.clear();
    frames_.clear();
    wide_ = field(optional, 2) == 0x20b;
    imageSize_ = field(optional + 56, 4);
    entry_ = field(optional + 16, 4);
    base_ = 0;
    for (auto& [stored, patch] : rows_)
        patch.armed = false;
}

/**
 * @brief Record the load address of the main image; later calls are ignored.
 * @param base Load address.
 */
void CallPatches::setBase(uint64_t base) {
    std::lock_guard lock(mutex_);
    if (base_ == 0)
        base_ = base;
}

/**
 * @brief Set the breakpoints that drive the stored patches.
 * @param engine Freshly loaded engine.
 */
void CallPatches::install(torito::Engine& engine) {
    std::lock_guard lock(mutex_);
    for (const auto& [stored, patch] : rows_) {
        engine.AddCodeBreakpoint(address(stored));
        if (!patch.jump)
            engine.AddCodeBreakpoint(address(stored) + patch.length);
    }
}

/**
 * @brief Apply whatever patch belongs to the current instruction.
 * @param engine Engine stopped at a breakpoint.
 * @return True when the stop exists only for a patch and execution should continue.
 */
bool CallPatches::hit(torito::Engine& engine) {
    std::lock_guard lock(mutex_);
    if (rows_.empty())
        return false;

    const auto at = readRegister(engine, wide_, "IP");
    bool ours = false;
    const auto stack = readRegister(engine, wide_, "SP");
    const auto due = std::ranges::find_if(frames_, [at, stack](const Frame& frame) { return frame.address == at && frame.stack == stack; });
    if (due != frames_.end()) {
        ours = true;
        // The value is read now, so a patch changed since the jump ran takes effect.
        const auto row = rows_.find(due->patch);
        if (row != rows_.end() && row->second.result)
            engine.WriteRegister(wide_ ? "RAX" : "EAX", toHex(*row->second.result));
        frames_.erase(due);
        if (!needs(at) && !userCode_.contains(at))
            engine.RemoveCodeBreakpoint(at);
    }
    for (auto& [stored, patch] : rows_) {
        const auto call = address(stored);
        if (!patch.jump && at == call + patch.length) {
            ours = true;
            if (patch.armed && patch.result)
                engine.WriteRegister(wide_ ? "RAX" : "EAX", toHex(*patch.result));
            patch.armed = false;
        }
        if (at == call) {
            ours = true;
            writeArguments(engine, patch);
            if (patch.jump)
                expectReturn(engine, patch);
            else
                patch.armed = true;
        }
    }
    return ours && !userCode_.contains(at);
}

/**
 * @brief Remember where a patched jump will return so its return value can be replaced.
 * @param engine Engine paused on the jump.
 * @param patch Patch for the jump.
 */
void CallPatches::expectReturn(torito::Engine& engine, const Patch& patch) {
    if (!patch.result || frames_.size() >= 256)
        return;

    const auto stack = readRegister(engine, wide_, "SP");
    const auto top = engine.ReadStack(stack, 1);
    if (top.empty())
        return;

    const auto line = stackLine(top[0]);
    const auto after = parseHex(line.substr(line.find(": ") + 2));
    const uint64_t expected = stack + (wide_ ? 8 : 4);
    // Running the same jump again, for example after a rewind, replaces the entry it left.
    std::erase_if(frames_, [after, expected](const Frame& frame) { return frame.address == after && frame.stack == expected; });
    frames_.push_back({after, expected, key(readRegister(engine, wide_, "IP"))});
    engine.AddCodeBreakpoint(after);
}

/**
 * @brief Tell whether any patch needs a breakpoint at an address.
 * @param at Address.
 * @return True when a patched instruction or a due return is there.
 */
bool CallPatches::needs(uint64_t at) const {
    return std::ranges::any_of(rows_, [this, at](const auto& row) { return at == address(row.first) || (!row.second.jump && at == address(row.first) + row.second.length); }) ||
           std::ranges::any_of(frames_, [at](const Frame& frame) { return frame.address == at; });
}

/**
 * @brief List the patches at their current addresses.
 * @return Patch rows.
 */
nlohmann::json CallPatches::list() const {
    std::lock_guard lock(mutex_);
    auto rows = nlohmann::json::array();
    for (const auto& [stored, patch] : rows_) {
        auto args = nlohmann::json::array();
        for (const auto& [index, value] : patch.args)
            args.push_back({{"index", index}, {"value", toHex(value)}});
        rows.push_back({{"address", toHex(address(stored))}, {"return", patch.result ? nlohmann::json(toHex(*patch.result)) : nlohmann::json()}, {"args", args}});
    }
    return rows;
}

/**
 * @brief Remove the patch on a call instruction.
 * @param engine Loaded or paused engine.
 * @param at Call address.
 */
void CallPatches::remove(torito::Engine& engine, uint64_t at) {
    std::lock_guard lock(mutex_);
    const auto found = rows_.find(key(at));
    if (found == rows_.end())
        throw std::runtime_error("No patch at that address");

    const auto after = found->second.jump ? at : at + found->second.length;
    rows_.erase(found);
    for (const auto breakpoint : {at, after})
        if (!userCode_.contains(breakpoint) && !needs(breakpoint))
            engine.RemoveCodeBreakpoint(breakpoint);
}

/**
 * @brief Note that the user added or removed a breakpoint.
 * @param at Breakpoint address.
 * @param added True when added.
 * @return True when a patch still needs the engine breakpoint.
 */
bool CallPatches::userBreakpoint(uint64_t at, bool added) {
    std::lock_guard lock(mutex_);
    if (added)
        userCode_.insert(at);
    else
        userCode_.erase(at);
    return needs(at);
}

/**
 * @brief Tell whether a breakpoint exists only to serve a patch.
 * @param at Breakpoint address.
 * @return True when the user did not set it.
 */
bool CallPatches::internal(uint64_t at) const {
    std::lock_guard lock(mutex_);
    if (userCode_.contains(at))
        return false;

    return needs(at);
}
