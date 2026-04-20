#pragma once

#include <Arduino.h>
#include <vector>

namespace drp {

bool deriveKeyFromPin(const String& pin, const uint8_t* salt, size_t saltLen, uint32_t iterations, uint8_t outKey[32]);
bool createVerifier(const uint8_t key[32], const uint8_t* salt, size_t saltLen, uint8_t verifier[32]);
bool aesGcmEncrypt(const uint8_t key[32], const uint8_t* plaintext, size_t plaintextLen,
                   std::vector<uint8_t>& ciphertext, uint8_t iv[12], uint8_t tag[16]);
bool aesGcmDecrypt(const uint8_t key[32], const uint8_t* ciphertext, size_t ciphertextLen,
                   const uint8_t iv[12], const uint8_t tag[16], std::vector<uint8_t>& plaintext);
String hexEncode(const uint8_t* data, size_t len);
bool hexDecode(const String& hex, std::vector<uint8_t>& out);
void randomBytes(uint8_t* data, size_t len);
void secureZero(void* data, size_t len);

}  // namespace drp
