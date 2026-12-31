#include "infra/ServiceHub.h"
#include "infra/ServiceFactories.h"
#include <chrono>
#include "models/ToolsModel.h"
#include "services/ToolsService.h"

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

int main() {
    wb::infra::ServiceHub hub{"./i18n", "zh-CN"};
    const fs::path test_root = fs::temp_directory_path() /
        ("wb-tools-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(test_root);
    hub.storage().set_data_dir((test_root / "data").string());
    auto service = std::make_shared<wb::tools::ToolsService>(hub.crypto(), hub.storage());
    wb::tools::ToolsModel model{std::move(service)};

    if (model.decode_base64(model.encode_base64("Aria")) != "Aria" ||
        model.generate_random(24).size() != 24) {
        std::cerr << "[tools-tests] Base64/random FAIL\n";
        return 1;
    }

    const auto formatted = model.format_json("{\"b\":2,\"a\":[1,true]}");
    const auto minified = model.minify_json(formatted.value);
    if (!formatted.ok || !minified.ok || minified.value != "{\"a\":[1,true],\"b\":2}") {
        std::cerr << "[tools-tests] JSON FAIL\n";
        return 1;
    }

    const fs::path input = test_root / "input.txt";
    const std::string content = "Aria Workbench crypto roundtrip\n";
    { std::ofstream out(input, std::ios::binary); out << content; }

    std::unique_ptr<wb::services::ICryptoService> stub(wb::services::make_stub_crypto_service());
    wb::tools::ToolsService unavailable(*stub, hub.storage());
    if (unavailable.encrypt_file(input.string(), "example").ok ||
        unavailable.decrypt_file(input.string(), "example").ok ||
        fs::exists(test_root / "data" / "vault")) return 5;
    const auto encrypted = model.encrypt_file(input.string(), "strong-passphrase");
#if !WB_HAVE_APPLE_CRYPTO
    return encrypted.ok ? 6 : 0;
#endif
    if (!encrypted.ok) {
        std::cerr << "[tools-tests] encrypt FAIL: " << encrypted.error << '\n';
        return 2;
    }
    const auto decrypted = model.decrypt_file(encrypted.value, "strong-passphrase");
    if (!decrypted.ok) {
        std::cerr << "[tools-tests] decrypt FAIL: " << decrypted.error << '\n';
        return 3;
    }

    std::ifstream in(decrypted.value, std::ios::binary);
    const std::string restored((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    if (restored != content) {
        std::cerr << "[tools-tests] roundtrip mismatch\n";
        return 4;
    }

    fs::create_directory(test_root / "another");
    const auto other = test_root / "another" / input.filename();
    { std::ofstream out(other); out << "second"; }
    const auto again = model.encrypt_file(other.string(), "strong-passphrase");
    if (!again.ok || again.value == encrypted.value) return 7;
    std::ifstream ciphertext(encrypted.value, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(ciphertext), {});
    if (bytes.empty() || bytes == content) return 10;
    bytes.back() ^= 1;
    const auto damaged = test_root / "damaged.wbenc";
    { std::ofstream out(damaged, std::ios::binary); out << bytes; }
    if (model.decrypt_file(damaged.string(), "strong-passphrase").ok) return 11;
    const auto old = model.decrypt_file(encrypted.value, "strong-passphrase");
    if (!old.ok || old.value == decrypted.value) return 8;
    std::ifstream first(old.value, std::ios::binary);
    if (std::string(std::istreambuf_iterator<char>(first), {}) != content ||
        model.decrypt_file(encrypted.value, "incorrect").ok) return 9;
    std::cout << "[tools-tests] Base64/random PASS\n"
              << "[tools-tests] JSON format/minify PASS\n"
              << "[tools-tests] Apple native encrypt/decrypt PASS\n";
    return 0;
}
