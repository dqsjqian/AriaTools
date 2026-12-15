#include "viewmodels/ToolsVm.h"

#include <string>

namespace wb::tools {

ToolsVm::ToolsVm(std::shared_ptr<aria::i18n::LocaleContext> locale, std::shared_ptr<ToolsModel> model)
    : locale_(std::move(locale)), base64Input(""),
      base64Output(""),
      base64Encode([this] {
          base64Output.set(model_->encode_base64(base64Input.get()));
      }),
      base64Decode([this] {
          base64Output.set(model_->decode_base64(base64Input.get()));
      }),
      randomLength(16),
      randomOutput(""),
      genRandom([this] { randomOutput.set(model_->generate_random(randomLength.get())); }),
      jsonInput(""),
      jsonOutput(""),
      jsonStatus(""),
      jsonFormat([this] { apply_json_result_(model_->format_json(jsonInput.get())); }),
      jsonMinify([this] { apply_json_result_(model_->minify_json(jsonInput.get())); }),
      cryptoAvailable(model->crypto_available()),
      filePath(""),
      passphrase(""),
      fileStatus(""),
      encryptFile([this] {
          apply_file_result_(model_->encrypt_file(filePath.get(), passphrase.get()),
                             "encrypt_success");
      }, [this] { return cryptoAvailable; }),
      decryptFile([this] {
          apply_file_result_(model_->decrypt_file(filePath.get(), passphrase.get()),
                             "decrypt_success");
      }, [this] { return cryptoAvailable; }),
      model_(std::move(model))
{
    texts_.text(title,            "title");
    texts_.text(base64Group,      "base64_group");
    texts_.text(inputLabel,       "input");
    texts_.text(outputLabel,      "output");
    texts_.text(encodeLabel,      "encode");
    texts_.text(decodeLabel,      "decode");
    texts_.text(randomGroup,      "random_group");
    texts_.text(lengthLabel,      "length");
    texts_.text(generateLabel,    "generate");
    texts_.text(jsonGroup,        "json_group");
    texts_.text(formatLabel,      "format");
    texts_.text(minifyLabel,      "minify");
    texts_.text(fileGroup,        "file_group");
    if (!cryptoAvailable) texts_.text(fileStatus, "crypto_unavailable");
    texts_.text(chooseFileLabel,  "choose_file");
    texts_.text(passphraseLabel,  "passphrase");
    texts_.text(encryptFileLabel, "encrypt_file");
    texts_.text(decryptFileLabel, "decrypt_file");
}

void ToolsVm::apply_json_result_(const ToolResult& result) {
    if (result.ok) {
        jsonOutput.set(result.value);
        jsonStatus.set(locale_->tr("tools", "json_valid"));
    } else {
        jsonOutput.set("");
        jsonStatus.set(locale_->tr("tools", "json_error") + ": " + result.error);
    }
}

void ToolsVm::apply_file_result_(const ToolResult& result, std::string_view successKey) {
    if (result.ok) {
        fileStatus.set(locale_->tr("tools", successKey) + ": " + result.value);
    } else {
        fileStatus.set(locale_->tr("tools", "file_error") + ": " + result.error);
    }
}

}  // namespace wb::tools