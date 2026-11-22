#ifndef EMBEDDED_MODEL_H
#define EMBEDDED_MODEL_H

#include <vector>
#include <cstdint>

namespace EmbeddedModel {

// Loads the encrypted model from Windows PE resources, decrypts it into memory,
// and returns the raw decrypted ONNX bytes. Returns empty vector on failure.
std::vector<uint8_t> LoadModelFromMemory();

// Safely zeroes and clears the memory buffer
void SecureWipe(std::vector<uint8_t>& buffer);

} // namespace EmbeddedModel

#endif // EMBEDDED_MODEL_H
