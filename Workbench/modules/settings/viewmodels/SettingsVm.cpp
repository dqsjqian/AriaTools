#include "viewmodels/SettingsVm.h"

namespace wb::settings {

SettingsVm::SettingsVm(std::shared_ptr<aria::i18n::LocaleContext> locale)
    : locale_(std::move(locale)), language(i18n().language()),
      switchLanguage([this](const std::string& lang) {
          i18n().set_language(lang);
          language.set(lang);
      })
{
    texts_.text(title,         "title");
    texts_.text(hint,          "hint");
    texts_.text(languageLabel, "language");
    texts_.text(zhLabel,       "lang_zh_CN");
    texts_.text(enLabel,       "lang_en");
}

void SettingsVm::on_activate() { language.set(i18n().language()); }


std::vector<SettingsVm::LangEntry> SettingsVm::available_languages() const {
    return {
        {"zh-CN", i18n().tr("common", "lang_zh_CN")},
        {"en",    i18n().tr("common", "lang_en")},
    };
}

}  // namespace wb::settings