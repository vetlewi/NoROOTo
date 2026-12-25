#include <doctest/doctest.h>
#include <norooto/Buffer.h>
#include <norooto/Object.h>

#include <string>
#include <vector>

using bytes = std::vector<std::uint8_t>;

TEST_CASE("Buffer writes numbers big-endian")
{
    norooto::Buffer b;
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
    norooto::Buffer b;
    b.WriteString("ab");
    CHECK(b.Data() == bytes{2, 'a', 'b'});

    norooto::Buffer empty;
    empty.WriteString("");
    CHECK(empty.Data() == bytes{0});

    norooto::Buffer longer;
    longer.WriteString(std::string(300, 'x'));
    REQUIRE(longer.Size() == 305);
    CHECK(bytes(longer.Data().begin(), longer.Data().begin() + 5) == bytes{255, 0, 0, 0x01, 0x2C});

    norooto::Buffer c;
    c.WriteCString("TH1D");
    CHECK(c.Data() == bytes{'T', 'H', '1', 'D', 0});
}

TEST_CASE("Buffer fills in byte counts")
{
    norooto::Buffer b;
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
    norooto::Buffer b;
    b.WriteObjectAny(nullptr);
    CHECK(b.Data() == bytes{0, 0, 0, 0});
}

TEST_CASE("Buffer refers back to classes and objects already written")
{
    struct Thing : norooto::Object {
        std::string ClassName() const override { return "TX"; }
        std::string GetName() const override { return ""; }
        std::string GetTitle() const override { return ""; }
        void Stream(norooto::Buffer &b) const override { b.WriteU8(9); }
    };
    const Thing a, c;
    norooto::Buffer b(100); // as in a key of 100 bytes
    b.WriteObjectAny(&a);
    b.WriteObjectAny(&c);
    b.WriteObjectAny(&a);
    // a at 100: byte count, new-class tag at 104, name, body.
    // c at 112: byte count, reference to the class (104 + 2), body.
    // then a reference to a (100 + 2).
    CHECK(b.Data() == bytes{0x40, 0, 0, 8, 0xff, 0xff, 0xff, 0xff, 'T', 'X', 0, 9,
                            0x40, 0, 0, 5, 0x80, 0, 0, 106, 9,
                            0, 0, 0, 102});
    CHECK(b.ClassesWritten() == std::vector<std::string>{"TX"});

    b.Clear();
    b.WriteObjectAny(&a);
    CHECK(b.Size() == 12); // forgotten: written in full again
}
