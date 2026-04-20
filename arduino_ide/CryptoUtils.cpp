#include "CryptoUtils.h"

#include <esp_system.h>
#include <mbedtls/gcm.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <cstring>

namespace drp {

bool deriveKeyFromPin(const String& pin, const uint8_t* salt, size_t saltLen, uint32_t iterations, uint8_t outKey[32]) {
  if (!salt || saltLen == 0 || !outKey) return false;

  const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (!info) return false;

  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  int rc = mbedtls_md_setup(&ctx, info, 1);
  if (rc == 0) {
    rc = mbedtls_pkcs5_pbkdf2_hmac(&ctx,
                                   reinterpret_cast<const unsigned char*>(pin.c_str()), pin.length(),
                                   salt, saltLen,
                                   iterations,
                                   32,
                                   outKey);
  }
  mbedtls_md_free(&ctx);
  return rc == 0;
}

bool createVerifier(const uint8_t key[32], const uint8_t* salt, size_t saltLen, uint8_t verifier[32]) {
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  if (mbedtls_sha256_starts_ret(&ctx, 0) != 0) return false;
  mbedtls_sha256_update_ret(&ctx, key, 32);
  mbedtls_sha256_update_ret(&ctx, salt, saltLen);
  const char* marker = "drp2-pin-verifier";
  mbedtls_sha256_update_ret(&ctx, reinterpret_cast<const uint8_t*>(marker), strlen(marker));
  bool ok = mbedtls_sha256_finish_ret(&ctx, verifier) == 0;
  mbedtls_sha256_free(&ctx);
  return ok;
}

bool aesGcmEncrypt(const uint8_t key[32], const uint8_t* plaintext, size_t plaintextLen,
                   std::vector<uint8_t>& ciphertext, uint8_t iv[12], uint8_t tag[16]) {
  ciphertext.assign(plaintextLen, 0);
  randomBytes(iv, 12);
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  if (mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 256) != 0) {
    mbedtls_gcm_free(&ctx);
    return false;
  }
  int rc = mbedtls_gcm_crypt_and_tag(&ctx, MBEDTLS_GCM_ENCRYPT, plaintextLen, iv, 12,
                                     nullptr, 0,
                                     plaintext, ciphertext.data(),
                                     16, tag);
  mbedtls_gcm_free(&ctx);
  return rc == 0;
}

bool aesGcmDecrypt(const uint8_t key[32], const uint8_t* ciphertext, size_t ciphertextLen,
                   const uint8_t iv[12], const uint8_t tag[16], std::vector<uint8_t>& plaintext) {
  plaintext.assign(ciphertextLen, 0);
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  if (mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 256) != 0) {
    mbedtls_gcm_free(&ctx);
    return false;
  }
  int rc = mbedtls_gcm_auth_decrypt(&ctx, ciphertextLen, iv, 12,
                                    nullptr, 0,
                                    tag, 16,
                                    ciphertext, plaintext.data());
  mbedtls_gcm_free(&ctx);
  return rc == 0;
}

String hexEncode(const uint8_t* data, size_t len) {
  static const char* kHex = "0123456789abcdef";
  String out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; ++i) {
    out += kHex[(data[i] >> 4) & 0x0F];
    out += kHex[data[i] & 0x0F];
  }
  return out;
}

static int fromHexChar(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool hexDecode(const String& hex, std::vector<uint8_t>& out) {
  if (hex.length() % 2 != 0) return false;
  out.clear();
  out.reserve(hex.length() / 2);
  for (size_t i = 0; i < hex.length(); i += 2) {
    int hi = fromHexChar(hex[i]);
    int lo = fromHexChar(hex[i + 1]);
    if (hi < 0 || lo < 0) return false;
    out.push_back(static_cast<uint8_t>((hi << 4) | lo));
  }
  return true;
}

void randomBytes(uint8_t* data, size_t len) {
  esp_fill_random(data, len);
}

void secureZero(void* data, size_t len) {
  volatile uint8_t* p = reinterpret_cast<volatile uint8_t*>(data);
  while (len--) *p++ = 0;
}

}  // namespace drp
