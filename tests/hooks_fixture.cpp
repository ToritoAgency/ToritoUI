#include <fixtures/PeFixtureBuilder.hpp>

/**
 * @brief Write a little-endian 32-bit value.
 * @param bytes Destination buffer.
 * @param offset Offset in the buffer.
 * @param value Value to write.
 */
static void write32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
    for (size_t index = 0; index < 4; ++index)
        bytes[offset + index] = static_cast<uint8_t>(value >> (index * 8));
}

/**
 * @brief Generate the executable and DLL used by the hooks integration test.
 * @param argc Argument count.
 * @param argv Output executable and DLL paths.
 * @return Process exit status.
 */
int main(int argc, char** argv) {
    if (argc != 3)
        return 1;

    using torito::test::PeFixtureBuilder;
    std::vector<uint8_t> code(0x200, 0);
    const std::vector<uint8_t> instructions = {0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8b, 0x05, 0x51, 0x01, 0x00, 0x00,
                                               0xff, 0xd0, 0x89, 0x45, 0xfc, 0x8b, 0x45, 0xfc, 0x90, 0x48, 0x83, 0xc4, 0x30, 0x5d, 0xc3};
    std::copy(instructions.begin(), instructions.end(), code.begin());
    write32(code, 0x100, 0x1140);
    write32(code, 0x10c, 0x1180);
    write32(code, 0x110, 0x1160);
    write32(code, 0x140, 0x1190);
    write32(code, 0x160, 0x1190);
    std::memcpy(code.data() + 0x180, "kernel32.dll", 13);
    std::memcpy(code.data() + 0x192, "GetACP", 7);
    auto executable = PeFixtureBuilder::BuildMinimalPe64(code);
    write32(executable, 0x40 + 4 + 20 + 120, 0x1100);
    write32(executable, 0x40 + 4 + 20 + 124, 40);
    write32(executable, 0x40 + 4 + 20 + 240 + 36, 0xe0000020);
    PeFixtureBuilder::WriteBinaryFile(argv[1], executable);

    std::vector<uint8_t> dllCode(0x200, 0);
    const std::vector<uint8_t> returnValue = {0xb8, 0xe4, 0x04, 0x00, 0x00, 0xc3};
    std::copy(returnValue.begin(), returnValue.end(), dllCode.begin());
    write32(dllCode, 0x10c, 0x1150);
    write32(dllCode, 0x110, 1);
    write32(dllCode, 0x114, 1);
    write32(dllCode, 0x118, 1);
    write32(dllCode, 0x11c, 0x1140);
    write32(dllCode, 0x120, 0x1144);
    write32(dllCode, 0x124, 0x1148);
    write32(dllCode, 0x140, 0x1000);
    write32(dllCode, 0x144, 0x1160);
    std::memcpy(dllCode.data() + 0x150, "kernel32.dll", 13);
    std::memcpy(dllCode.data() + 0x160, "GetACP", 7);
    auto dll = PeFixtureBuilder::BuildMinimalPe64(dllCode, 0x2fb3f0000ULL, true);
    write32(dll, 0x40 + 4 + 20 + 16, 0);
    write32(dll, 0x40 + 4 + 20 + 112, 0x1100);
    write32(dll, 0x40 + 4 + 20 + 116, 0x70);
    PeFixtureBuilder::WriteBinaryFile(argv[2], dll);
    return 0;
}
