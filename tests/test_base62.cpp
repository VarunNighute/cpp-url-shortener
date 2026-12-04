#include <gtest/gtest.h>
#include "base62.hpp"

#include <cstdint>
#include <limits>

TEST(Base62Test, EncodesZero) {
    EXPECT_EQ(encode_base62(0), "0");
}

TEST(Base62Test, EncodesSingleDigitValues) {
    EXPECT_EQ(encode_base62(1), "1");
    EXPECT_EQ(encode_base62(9), "9");
}

TEST(Base62Test, EncodesLowercaseBoundary) {
    EXPECT_EQ(encode_base62(10), "a");
    EXPECT_EQ(encode_base62(35), "z");
}

TEST(Base62Test, EncodesUppercaseBoundary) {
    EXPECT_EQ(encode_base62(36), "A");
    EXPECT_EQ(encode_base62(61), "Z");
}

TEST(Base62Test, EncodesMultiCharacterValues) {
    EXPECT_EQ(encode_base62(62), "10");
    EXPECT_EQ(encode_base62(63), "11");
    EXPECT_EQ(encode_base62(124), "20");
}

TEST(Base62Test, EncodesLargerValues) {
    EXPECT_EQ(encode_base62(3844), "100");
}

TEST(Base62Test, EncodesMaximumUint64) {
    EXPECT_EQ(
        encode_base62(std::numeric_limits<std::uint64_t>::max()),
        "lYGhA16ahyf"
    );
}

