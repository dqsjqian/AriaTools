// Unavailable backend: never hand plaintext to callers expecting ciphertext.
#include "infra/crypto/ICryptoService.h"

namespace wb::services {
class StubCryptoService final : public ICryptoService {
public:
    bool available() const override { return false; }
    bool is_unlocked() const override { return false; }
    bool unlock(const std::string&) override { return false; }
    void lock() override {}
    std::optional<std::string> encrypt(const std::string&) override { return std::nullopt; }
    std::optional<std::string> decrypt(const std::string&) override { return std::nullopt; }
};

ICryptoService* make_stub_crypto_service() { return new StubCryptoService(); }
}  // namespace wb::services
