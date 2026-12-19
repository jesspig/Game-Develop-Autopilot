#include <gtest/gtest.h>

#include <string>

#include "services/crypto/sha256.hpp"

TEST(Sha256Digest, MatchesKnownVectors) {
  EXPECT_EQ(gda::cli::services::crypto::sha256_hex(""),
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(gda::cli::services::crypto::sha256_hex("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_EQ(gda::cli::services::crypto::sha256_hex(std::string(1000, 'a')).size(), 64u);
}