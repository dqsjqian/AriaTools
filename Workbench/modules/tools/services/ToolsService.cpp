#include "services/ToolsService.h"

#include <nlohmann/json.hpp>

#include <cerrno>
#include <cstdio>
#include <filesystem>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace wb::tools {

namespace {
ToolResult json_transform(const std::string& input, int indent) {
    try {
        const auto json = nlohmann::json::parse(input);
        return {true, json.dump(indent), {}};
    } catch (const nlohmann::json::parse_error& e) {
        return {false, {}, e.what()};
    } catch (const std::exception& e) {
        return {false, {}, e.what()};
    }
}

ToolResult read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {false, {}, "cannot open input file"};
    std::ostringstream ss;
    ss << in.rdbuf();
    if (!in.good() && !in.eof()) return {false, {}, "failed to read input file"};
    return {true, ss.str(), {}};
}

// Never open a previous export for writing, including on a concurrent save.
ToolResult write_new(const fs::path& requested, const std::string& data) {
    std::error_code ec;
    fs::create_directories(requested.parent_path(), ec);
    if (ec) return {false, {}, "cannot create vault"};
    for (int suffix = 0; suffix < 10000; ++suffix) {
        auto path = requested;
        if (suffix) path.replace_filename(requested.stem().string() + "-" +
            std::to_string(suffix) + requested.extension().string());
#ifdef _WIN32
        std::FILE* file = nullptr;
        if (_wfopen_s(&file, path.c_str(), L"wbx") == EEXIST) continue;
#else
        const int fd = ::open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (fd < 0 && errno == EEXIST) continue;
        if (fd < 0) break;
        auto* file = ::fdopen(fd, "wb");
        if (!file) { ::close(fd); fs::remove(path, ec); break; }
#endif
        if (!file) break;
        const bool written = std::fwrite(data.data(), 1, data.size(), file) == data.size();
        if (std::fclose(file) == 0 && written) return {true, path.string(), {}};
        fs::remove(path, ec);
        break;
    }
    return {false, {}, "cannot create a new vault file"};
}
}  // namespace

ToolResult ToolsService::format_json(const std::string& input) const {
    return json_transform(input, 2);
}

ToolResult ToolsService::minify_json(const std::string& input) const {
    return json_transform(input, -1);
}

ToolResult ToolsService::encrypt_file(const std::string& inputPath,
                                      const std::string& passphrase) {
    if (!crypto_.available()) return {false, {}, "encryption unavailable on this platform"};
    auto input = read_file(inputPath);
    if (!input.ok) return input;
    if (!crypto_.unlock(passphrase)) return {false, {}, "invalid passphrase"};
    auto cipher = crypto_.encrypt(input.value);
    crypto_.lock();
    if (!cipher) return {false, {}, "encryption failed"};

    storage_.ensure_dir("vault");
    const fs::path src(inputPath);
    const std::string fileName = src.filename().string() + ".wbenc";
    const fs::path output = fs::path(storage_.data_dir()) / "vault" / fileName;
    return write_new(output, *cipher);
}

ToolResult ToolsService::decrypt_file(const std::string& inputPath,
                                      const std::string& passphrase) {
    if (!crypto_.available()) return {false, {}, "encryption unavailable on this platform"};
    auto input = read_file(inputPath);
    if (!input.ok) return input;
    if (!crypto_.unlock(passphrase)) return {false, {}, "invalid passphrase"};
    auto plain = crypto_.decrypt(input.value);
    crypto_.lock();
    if (!plain) return {false, {}, "decryption failed or password is incorrect"};

    storage_.ensure_dir("vault");
    fs::path src(inputPath);
    std::string fileName = src.filename().string();
    if (fileName.size() > 6 && fileName.ends_with(".wbenc"))
        fileName.resize(fileName.size() - 6);
    fileName += ".decrypted";
    const fs::path output = fs::path(storage_.data_dir()) / "vault" / fileName;
    return write_new(output, *plain);
}

}  // namespace wb::tools
