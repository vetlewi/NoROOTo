#include <doctest/doctest.h>
#include <noroot/Buffer.h>

#include <string>
#include <vector>

using bytes = std::vector<std::uint8_t>;

TEST_CASE("Buffer writes numbers big-endian")
{
    noroot::Buffer b;
    b.WriteI16(0x0102);
    b.WriteI32(0x03040506);
    b.WriteI64(0x0708090A0B0C0D0E);
    b.WriteF32(1.0f);
    b.WriteF64(-2.0);
    b.WriteBool(true);
    CHECK(b.Data() == bytes{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D,
                            0x0E, 0x3F, 0x80, 0x00, 0x00, 0xC0, 0x00, 0, 0, 0, 0, 0, 0, 0x01});
}

TEST_CASE("Buffer writes ROOT strings")
{
    noroot::Buffer b;
    b.WriteString("ab");
    CHECK(b.Data() == bytes{2, 'a', 'b'});

    noroot::Buffer empty;
    empty.WriteString("");
    CHECK(empty.Data() == bytes{0});

    noroot::Buffer longer;
    longer.WriteString(std::string(300, 'x'));
    REQUIRE(longer.Size() == 305);
    CHECK(bytes(longer.Data().begin(), longer.Data().begin() + 5) == bytes{255, 0, 0, 0x01, 0x2C});

    noroot::Buffer c;
    c.WriteCString("TH1D");
    CHECK(c.Data() == bytes{'T', 'H', '1', 'D', 0});
}

TEST_CASE("Buffer fills in byte counts")
{
    noroot::Buffer b;
    const auto outer = b.StartObject(3);
    const auto inner = b.StartObject(1);
    b.WriteI32(7);
    b.EndObject(inner);
    b.EndObject(outer);
    // inner: version (2) + int (4) = 6; outer: version (2) + inner (4 + 6) = 12
    CHECK(b.Data() == bytes{0x40, 0, 0, 12, 0, 3, 0x40, 0, 0, 6, 0, 1, 0, 0, 0, 7});
}

TEST_CASE("Buffer writes a null object pointer as zero")
{
    noroot::Buffer b;
    b.WriteObjectAny(nullptr);
    CHECK(b.Data() == bytes{0, 0, 0, 0});
}
