#include <gtest/gtest.h>
#include "validation.hpp"

#include <string>

// HTTP URL tests
TEST(UrlValidationTest, AcceptsHttpUrl) {
    EXPECT_TRUE(valid_http_url("http://example.com"));
}

TEST(UrlValidationTest, AcceptsHttpsUrl) {
    EXPECT_TRUE(valid_http_url("https://example.com"));
}

TEST(UrlValidationTest, AcceptsUrlWithPathAndQuery) {
    EXPECT_TRUE(
        valid_http_url("https://example.com/products?id=10")
    );
}

TEST(UrlValidationTest, RejectsFtpUrl) {
    EXPECT_FALSE(valid_http_url("ftp://example.com"));
}

TEST(UrlValidationTest, RejectsMissingProtocol) {
    EXPECT_FALSE(valid_http_url("example.com"));
}

TEST(UrlValidationTest, RejectsEmptyUrl) {
    EXPECT_FALSE(valid_http_url(""));
}

TEST(UrlValidationTest, RejectsWhitespace) {
    EXPECT_FALSE(valid_http_url("https://example.com test"));
}

TEST(UrlValidationTest, RejectsUrlLongerThan4096Characters) {
    std::string url = "https://example.com/";
    url.append(4100, 'a');

    EXPECT_FALSE(valid_http_url(url));
}

// Custom alias tests
TEST(AliasValidationTest, AcceptsAlphanumericAlias) {
    EXPECT_TRUE(valid_alias("amazon123"));
}

TEST(AliasValidationTest, AcceptsHyphen) {
    EXPECT_TRUE(valid_alias("my-alias"));
}

TEST(AliasValidationTest, AcceptsUnderscore) {
    EXPECT_TRUE(valid_alias("my_alias"));
}

TEST(AliasValidationTest, AcceptsThreeCharacters) {
    EXPECT_TRUE(valid_alias("abc"));
}

TEST(AliasValidationTest, AcceptsSixteenCharacters) {
    EXPECT_TRUE(valid_alias("abcdefghijklmnop"));
}

TEST(AliasValidationTest, RejectsLessThanThreeCharacters) {
    EXPECT_FALSE(valid_alias("ab"));
}

TEST(AliasValidationTest, RejectsMoreThanSixteenCharacters) {
    EXPECT_FALSE(valid_alias("abcdefghijklmnopq"));
}

TEST(AliasValidationTest, RejectsSpecialCharacters) {
    EXPECT_FALSE(valid_alias("my@alias"));
}

TEST(AliasValidationTest, RejectsSpaces) {
    EXPECT_FALSE(valid_alias("my alias"));
}

TEST(AliasValidationTest, RejectsEmptyAlias) {
    EXPECT_FALSE(valid_alias(""));
}
