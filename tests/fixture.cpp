#include <fixtures/PeFixtureBuilder.hpp>

/**
 * @brief Write Torito's minimal executable fixture.
 * @param argc Argument count.
 * @param argv Output path argument.
 * @return Process exit status.
 */
int main(int argc, char** argv) {
    if (argc != 2)
        return 1;

    torito::test::PeFixtureBuilder::WriteBinaryFile(argv[1], torito::test::PeFixtureBuilder::BuildMinimalPe64({0xb8, 0x0b, 0, 0, 0, 0x90, 0xb8, 0x63, 0, 0, 0, 0xc3}));
    return 0;
}
