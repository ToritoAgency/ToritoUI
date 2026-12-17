#include <torito-ui/Annotate.hpp>
#include <torito-ui/CallPatches.hpp>

/**
 * @brief Parameter names of common APIs, without the A or W suffix; a leading '$' marks a string.
 */
static const std::map<std::string, std::string> signatures = {
    {"Sleep", "dwMilliseconds"},
    {"SleepEx", "dwMilliseconds bAlertable"},
    {"ExitProcess", "uExitCode"},
    {"ExitThread", "dwExitCode"},
    {"TerminateProcess", "hProcess uExitCode"},
    {"IsDebuggerPresent", ""},
    {"CheckRemoteDebuggerPresent", "hProcess pbDebuggerPresent"},
    {"OutputDebugString", "$lpOutputString"},
    {"GetTickCount", ""},
    {"GetTickCount64", ""},
    {"GetLastError", ""},
    {"SetLastError", "dwErrCode"},
    {"CloseHandle", "hObject"},
    {"WaitForSingleObject", "hHandle dwMilliseconds"},
    {"CreateFile", "$lpFileName dwDesiredAccess dwShareMode lpSecurityAttributes dwCreationDisposition dwFlagsAndAttributes hTemplateFile"},
    {"ReadFile", "hFile lpBuffer nNumberOfBytesToRead lpNumberOfBytesRead lpOverlapped"},
    {"WriteFile", "hFile lpBuffer nNumberOfBytesToWrite lpNumberOfBytesWritten lpOverlapped"},
    {"DeleteFile", "$lpFileName"},
    {"CopyFile", "$lpExistingFileName $lpNewFileName bFailIfExists"},
    {"MoveFile", "$lpExistingFileName $lpNewFileName"},
    {"GetFileAttributes", "$lpFileName"},
    {"FindFirstFile", "$lpFileName lpFindFileData"},
    {"GetStdHandle", "nStdHandle"},
    {"WriteConsole", "hConsoleOutput lpBuffer nNumberOfCharsToWrite lpNumberOfCharsWritten lpReserved"},
    {"VirtualAlloc", "lpAddress dwSize flAllocationType flProtect"},
    {"VirtualAllocEx", "hProcess lpAddress dwSize flAllocationType flProtect"},
    {"VirtualProtect", "lpAddress dwSize flNewProtect lpflOldProtect"},
    {"VirtualFree", "lpAddress dwSize dwFreeType"},
    {"HeapAlloc", "hHeap dwFlags dwBytes"},
    {"HeapFree", "hHeap dwFlags lpMem"},
    {"OpenProcess", "dwDesiredAccess bInheritHandle dwProcessId"},
    {"CreateProcess", "$lpApplicationName $lpCommandLine lpProcessAttributes lpThreadAttributes bInheritHandles dwCreationFlags lpEnvironment $lpCurrentDirectory lpStartupInfo "
                      "lpProcessInformation"},
    {"CreateThread", "lpThreadAttributes dwStackSize lpStartAddress lpParameter dwCreationFlags lpThreadId"},
    {"CreateRemoteThread", "hProcess lpThreadAttributes dwStackSize lpStartAddress lpParameter dwCreationFlags lpThreadId"},
    {"WriteProcessMemory", "hProcess lpBaseAddress lpBuffer nSize lpNumberOfBytesWritten"},
    {"ReadProcessMemory", "hProcess lpBaseAddress lpBuffer nSize lpNumberOfBytesRead"},
    {"LoadLibrary", "$lpLibFileName"},
    {"LoadLibraryEx", "$lpLibFileName hFile dwFlags"},
    {"GetModuleHandle", "$lpModuleName"},
    {"GetModuleFileName", "hModule lpFilename nSize"},
    {"GetProcAddress", "hModule lpProcName"},
    {"CreateMutex", "lpMutexAttributes bInitialOwner $lpName"},
    {"CreateEvent", "lpEventAttributes bManualReset bInitialState $lpName"},
    {"GetCommandLine", ""},
    {"GetComputerName", "lpBuffer nSize"},
    {"GetUserName", "lpBuffer pcbBuffer"},
    {"RegOpenKeyEx", "hKey $lpSubKey ulOptions samDesired phkResult"},
    {"RegCreateKeyEx", "hKey $lpSubKey Reserved $lpClass dwOptions samDesired lpSecurityAttributes phkResult lpdwDisposition"},
    {"RegSetValueEx", "hKey $lpValueName Reserved dwType lpData cbData"},
    {"RegQueryValueEx", "hKey $lpValueName lpReserved lpType lpData lpcbData"},
    {"RegCloseKey", "hKey"},
    {"MessageBox", "hWnd $lpText $lpCaption uType"},
    {"FindWindow", "$lpClassName $lpWindowName"},
    {"WSAStartup", "wVersionRequested lpWSAData"},
    {"socket", "af type protocol"},
    {"connect", "s name namelen"},
    {"send", "s buf len flags"},
    {"recv", "s buf len flags"},
    {"InternetOpen", "$lpszAgent dwAccessType $lpszProxy $lpszProxyBypass dwFlags"},
    {"InternetOpenUrl", "hInternet $lpszUrl $lpszHeaders dwHeadersLength dwFlags dwContext"},
    {"InternetConnect", "hInternet $lpszServerName nServerPort $lpszUserName $lpszPassword dwService dwFlags dwContext"},
    {"puts", "$str"},
    {"printf", "$format"},
    {"strlen", "$str"},
    {"strcmp", "$string1 $string2"},
    {"memcpy", "dest src count"},
    {"memset", "dest c count"},
    {"memcmp", "buffer1 buffer2 count"},
    {"malloc", "size"},
    {"free", "memblock"},
    {"exit", "status"},
};

/**
 * @brief One parameter of a known API.
 */
struct Parameter {
    std::string name;  ///< Documented parameter name.
    bool text = false; ///< Whether the value points at a string.
};

/**
 * @brief Look up the parameters of an API.
 * @param function Export name.
 * @return Parameters in order, or nothing when the API is not in the table.
 */
static std::optional<std::vector<Parameter>> parameters(std::string function) {
    auto found = signatures.find(function);
    if (found == signatures.end() && (function.ends_with("A") || function.ends_with("W"))) {
        function.pop_back();
        found = signatures.find(function);
    }
    if (found == signatures.end())
        return std::nullopt;

    std::vector<Parameter> list;
    std::istringstream words(found->second);
    for (std::string word; words >> word;) {
        const bool text = word[0] == '$';
        list.push_back({text ? word.substr(1) : word, text});
    }
    return list;
}

/**
 * @brief Parse a number as the disassembler prints it.
 * @param text Decimal or 0x-prefixed operand, possibly negative.
 * @return Value, or nothing when the operand is not a plain number.
 */
static std::optional<uint64_t> number(const std::string& text) {
    const bool negative = text.starts_with("-");
    const auto body = negative ? text.substr(1) : text;
    const bool hex = body.starts_with("0x");
    const auto digits = hex ? body.substr(2) : body;
    if (digits.empty() || digits.size() > 16 || digits.find_first_not_of(hex ? "0123456789abcdef" : "0123456789") != std::string::npos)
        return std::nullopt;

    const uint64_t value = std::stoull(digits, nullptr, hex ? 16 : 10);
    return negative ? 0 - value : value;
}

/**
 * @brief Get the size in bytes of a disassembled instruction.
 * @param instruction Instruction.
 * @return Byte count.
 */
static uint64_t length(const torito::InstructionData& instruction) {
    const auto& bytes = instruction.bytes;
    return (bytes.size() - std::count(bytes.begin(), bytes.end(), ' ')) / 2;
}

/**
 * @brief Find the address a memory operand such as "qword ptr [rip + 0x10]" refers to.
 * @param operand Operand text.
 * @param next Address of the following instruction.
 * @return Address, or nothing when it depends on a register other than RIP.
 */
static std::optional<uint64_t> memoryAddress(const std::string& operand, uint64_t next) {
    const auto open = operand.find('[');
    const auto close = operand.find(']');
    if (open == std::string::npos || close == std::string::npos || close < open)
        return std::nullopt;

    auto inside = operand.substr(open + 1, close - open - 1);
    if (!inside.starts_with("rip"))
        return number(inside);

    std::erase(inside, ' ');
    if (inside == "rip")
        return next;

    const auto offset = number(inside.substr(4));
    if (!offset)
        return std::nullopt;

    return inside[3] == '-' ? next - *offset : next + *offset;
}

/**
 * @brief Read a little-endian integer from guest memory.
 * @param engine Loaded or paused engine.
 * @param at Address.
 * @param width Number of bytes.
 * @return Value, or nothing when unreadable.
 */
static std::optional<uint64_t> load(torito::Engine& engine, uint64_t at, unsigned width) {
    try {
        const auto hex = engine.ReadMemory(at, width);
        if (hex.size() < 2 * width)
            return std::nullopt;

        uint64_t value = 0;
        for (unsigned i = width; i > 0; --i)
            value = value << 8 | std::stoull(hex.substr(2 * (i - 1), 2), nullptr, 16);
        return value;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

/**
 * @brief Read a printable string from guest memory.
 * @param engine Loaded or paused engine.
 * @param at Address.
 * @param wide Whether the string is UTF-16.
 * @return Quoted and shortened string, or nothing when it does not look like text.
 */
static std::optional<std::string> text(torito::Engine& engine, uint64_t at, bool wide) {
    constexpr unsigned limit = 40;
    std::string result;
    for (unsigned i = 0; i <= limit; ++i) {
        const auto unit = load(engine, at + i * (wide ? 2 : 1), wide ? 2 : 1);
        if (!unit)
            return std::nullopt;

        if (*unit == 0)
            return "\"" + result + "\"";

        if (*unit == '\n')
            result += "\\n";
        else if (*unit >= 0x20 && *unit < 0x7f)
            result += static_cast<char>(*unit);
        else
            return std::nullopt;
    }
    return "\"" + result + "...\"";
}

/**
 * @brief Format an argument value for a comment.
 * @param engine Loaded or paused engine.
 * @param parameter Parameter the value belongs to.
 * @param value Raw value.
 * @param utf16 Whether the API takes UTF-16 strings.
 * @return Quoted string, decimal for small numbers, hexadecimal otherwise.
 */
static std::string format(torito::Engine& engine, const Parameter& parameter, uint64_t value, bool utf16) {
    if (parameter.text && value != 0) {
        if (const auto found = text(engine, value, utf16))
            return *found;
    }
    return value <= 0xffff ? std::to_string(value) : toHex(value);
}

/**
 * @brief Match an x64 destination operand to the argument it carries.
 * @param operand Destination operand.
 * @return Argument index, or nothing.
 */
static std::optional<size_t> argumentSlot(const std::string& operand) {
    static const std::map<std::string, size_t> registers = {{"rcx", 0}, {"ecx", 0}, {"cx", 0},  {"cl", 0},  {"rdx", 1}, {"edx", 1}, {"dx", 1},  {"dl", 1},
                                                            {"r8", 2},  {"r8d", 2}, {"r8w", 2}, {"r8b", 2}, {"r9", 3},  {"r9d", 3}, {"r9w", 3}, {"r9b", 3}};
    if (const auto found = registers.find(operand); found != registers.end())
        return found->second;

    const auto open = operand.find("[rsp + ");
    if (open == std::string::npos)
        return std::nullopt;

    const auto offset = number(operand.substr(open + 7, operand.find(']') - open - 7));
    if (!offset || *offset < 0x20 || *offset % 8)
        return std::nullopt;

    return 4 + (*offset - 0x20) / 8;
}

/**
 * @brief Match an x86 "[esp + n]" destination to the argument it carries.
 * @param operand Destination operand.
 * @return Argument index, or nothing.
 */
static std::optional<size_t> stackSlot(const std::string& operand) {
    const auto open = operand.find("[esp + ");
    if (open == std::string::npos)
        return std::nullopt;

    const auto offset = number(operand.substr(open + 7, operand.find(']') - open - 7));
    if (!offset || *offset % 4)
        return std::nullopt;

    return *offset / 4;
}

/**
 * @brief Name the API a call or jump reaches, following import pointers and one jump thunk.
 * @param engine Loaded or paused engine.
 * @param instruction Call or jump instruction.
 * @return "module!function", or nothing when the target is not a known export.
 */
std::optional<std::string> apiTarget(torito::Engine& engine, const torito::InstructionData& instruction) {
    auto name = [&engine](uint64_t at) -> std::optional<std::string> {
        const auto found = engine.ResolveExportAddress(at);
        if (!found)
            return std::nullopt;

        auto module = found->first;
        if (module.size() > 4 && (module.ends_with(".dll") || module.ends_with(".DLL")))
            module.resize(module.size() - 4);
        std::ranges::transform(module, module.begin(), [](unsigned char c) { return std::tolower(c); });
        return module + "!" + found->second;
    };
    auto imported = [&](const torito::InstructionData& from) -> std::optional<std::string> {
        const auto slot = memoryAddress(from.operands, from.address + length(from));
        if (!slot)
            return std::nullopt;

        const auto target = load(engine, *slot, from.operands.starts_with("qword") ? 8 : 4);
        return target ? name(*target) : std::nullopt;
    };
    const auto direct = number(instruction.operands);
    if (!direct)
        return imported(instruction);

    if (auto found = name(*direct))
        return found;

    const auto thunk = engine.Disassemble(*direct, 1);
    return !thunk.empty() && thunk[0].mnemonic == "jmp" ? imported(thunk[0]) : std::nullopt;
}

/**
 * @brief Serialize instructions with API names, parameter names and known argument values.
 * @param engine Loaded or paused engine.
 * @param instructions Consecutive instructions.
 * @return One JSON object per instruction.
 */
nlohmann::json annotate(torito::Engine& engine, const std::vector<torito::InstructionData>& instructions) {
    const auto registers = engine.ReadRegisters();
    const bool wide = registers.contains("RIP");
    auto value = [&registers](const std::string& name) -> uint64_t {
        const auto found = registers.find(name);
        return found == registers.end() ? 0 : std::stoull(found->second, nullptr, 16);
    };
    const auto here = value(wide ? "RIP" : "EIP");
    auto rows = nlohmann::json::array();
    for (const auto& instruction : instructions)
        rows.push_back({{"address", toHex(instruction.address)}, {"bytes", instruction.bytes}, {"mnemonic", instruction.mnemonic}, {"operands", instruction.operands}});
    for (size_t at = 0; at < instructions.size(); ++at) {
        const auto& instruction = instructions[at];
        const bool call = instruction.mnemonic == "call";
        if (!call && instruction.mnemonic != "jmp")
            continue;

        auto api = apiTarget(engine, instruction);
        // Stopped on "call rax": the register says where it goes.
        if (!api && instruction.address == here) {
            std::string name = instruction.operands;
            std::ranges::transform(name, name.begin(), [](unsigned char c) { return std::toupper(c); });
            if (const auto found = registers.find(name); found != registers.end()) {
                auto direct = instruction;
                direct.operands = toHex(std::stoull(found->second, nullptr, 16));
                api = apiTarget(engine, direct);
            }
        }
        // "mov rax, [import]" followed by "call rax": name the call after what was loaded.
        for (size_t back = at; !api && back > 0 && at - back < 8; --back) {
            const auto& setup = instructions[back - 1];
            if (setup.mnemonic == "call" || setup.mnemonic.starts_with("j") || setup.mnemonic.starts_with("ret"))
                break;

            if (setup.operands.starts_with(instruction.operands + ", ")) {
                if (setup.mnemonic == "mov" && setup.operands.find('[') != std::string::npos) {
                    auto load = setup;
                    load.operands = setup.operands.substr(instruction.operands.size() + 2);
                    api = apiTarget(engine, load);
                }
                break;
            }
        }
        // A jump that stays inside the program is ordinary control flow, not a call.
        rows[at]["patchable"] = call || api.has_value() || !number(instruction.operands).has_value();
        if (!api)
            continue;

        const auto function = api->substr(api->find('!') + 1);
        const auto list = parameters(function);
        rows[at]["comment"] = *api + (list && list->empty() ? "()" : "");
        if (!list || list->empty())
            continue;

        const bool utf16 = function.ends_with("W");
        auto names = nlohmann::json::array();
        for (const auto& parameter : *list)
            names.push_back(parameter.name);
        rows[at]["params"] = names;
        if (instruction.address == here) {
            constexpr const char* first[] = {"RCX", "RDX", "R8", "R9"};
            const uint64_t stack = value(wide ? "RSP" : "ESP") + (call ? 0 : (wide ? 8 : 4));
            std::string live;
            for (size_t i = 0; i < list->size(); ++i) {
                std::optional<uint64_t> argument;
                if (wide && i < 4)
                    argument = value(first[i]);
                else if (wide)
                    argument = load(engine, stack + 0x20 + 8 * (i - 4), 8);
                else
                    argument = load(engine, stack + 4 * i, 4);
                if (!argument)
                    break;

                live += (live.empty() ? "" : ", ") + (*list)[i].name + ": " + format(engine, (*list)[i], *argument, utf16);
            }
            rows[at]["comment"] = *api + "(" + live + ")";
        }
        // Walk back over the argument setup that belongs to this call.
        std::set<size_t> seen;
        size_t pushed = 0;
        for (size_t back = at; back > 0 && at - back < 16; --back) {
            const auto& setup = instructions[back - 1];
            const auto& mnemonic = setup.mnemonic;
            if (mnemonic == "call" || mnemonic.starts_with("j") || mnemonic.starts_with("ret"))
                break;

            const auto comma = setup.operands.find(", ");
            const auto destination = setup.operands.substr(0, comma);
            const auto source = comma == std::string::npos ? "" : setup.operands.substr(comma + 2);
            std::optional<size_t> slot;
            std::optional<uint64_t> constant;
            if (!wide && mnemonic == "push") {
                slot = pushed++;
                constant = number(setup.operands);
            } else if (!wide && mnemonic == "mov" && destination.starts_with("dword ptr [esp")) {
                slot = destination == "dword ptr [esp]" ? std::optional<size_t>(0) : stackSlot(destination);
                constant = number(source);
            } else if (wide && (mnemonic == "mov" || mnemonic == "lea" || mnemonic == "xor")) {
                slot = argumentSlot(destination);
                if (mnemonic == "mov")
                    constant = number(source);
                else if (mnemonic == "xor" && destination == source)
                    constant = 0;
                else if (mnemonic == "lea")
                    constant = memoryAddress(source, setup.address + length(setup));
            }
            if (!slot || *slot >= list->size() || !seen.insert(*slot).second)
                continue;

            const auto& parameter = (*list)[*slot];
            rows[back - 1]["comment"] = constant ? parameter.name + ": " + format(engine, parameter, *constant, utf16) : parameter.name;
        }
    }
    return rows;
}
