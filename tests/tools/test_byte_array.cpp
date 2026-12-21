// Tests for byteArrayCpp (tools/embed_bytes/byte_array.h): the C++ that replaces #embed.

#include "tests/check.h"
#include "tools/embed_bytes/byte_array.h"

TEST(byte_array_writes_values_size_and_terminator)
{
    const std::string cpp = byteArrayCpp("DATA", {0, 7, 255});

    CHECK(cpp == "extern const unsigned char DATA[] = {\n    0,7,255,\n    0\n};\n"
                 "extern const unsigned DATA_size = 3;\n");
}

TEST(byte_array_of_an_empty_file_is_still_an_array)
{
    const std::string cpp = byteArrayCpp("EMPTY", {});

    CHECK(cpp == "extern const unsigned char EMPTY[] = {\n    0\n};\n"
                 "extern const unsigned EMPTY_size = 0;\n");
}

TEST(byte_array_breaks_lines_every_twenty_values)
{
    const std::string cpp = byteArrayCpp("LONG", std::vector<unsigned char>(21, 1));

    CHECK(cpp.find("\n    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,\n    1,\n    0\n};") != std::string::npos);
}
