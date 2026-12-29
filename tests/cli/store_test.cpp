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

TEST(Sha256Digest, IgnoresEmptyViewsWithNullData) {
  using gda::cli::services::crypto::Sha256;
  Sha256 hash;
  hash.update("a");
  hash.update(std::string_view{});
  hash.update("bc");
  EXPECT_EQ(hash.hex_digest(), gda::cli::services::crypto::sha256_hex("abc"));
}

TEST(Sha256Digest, ResetsAfterFinalization) {
  using gda::cli::services::crypto::Sha256;
  Sha256 hash;
  hash.update("abc");
  const std::string digest = hash.hex_digest();
  EXPECT_EQ(digest, gda::cli::services::crypto::sha256_hex("abc"));
  hash.update("abc");
  EXPECT_EQ(hash.hex_digest(), digest);
}