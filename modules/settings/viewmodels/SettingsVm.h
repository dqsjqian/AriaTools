#pragma once
//
// SettingsVm — app-level preferences (currently: UI language; theme color etc. may be added later).
// Sync/remote repository configuration has been moved to the Sync module (configuration and sync actions belong to one feature).
//
#include "aria/aria.hpp"
#include <string>
#include <vector>
#include "aria/binding/view_model.hpp"
#include "aria/i18n/i18n.hpp"

namespace wb::settings {

class SettingsVm final : public aria::binding::ViewModel {
    std::shared_ptr<aria::i18n::LocaleContext> locale_;  // first: member initializers read the language

public:
    explicit SettingsVm(std::shared_ptr<aria::i18n::LocaleContext> locale);
    [[nodiscard]] aria::i18n::LocaleContext& i18n() const { return *locale_; }

    aria::Property<std::string> language;   ///< Current language code

    // UI text (updates on language change)
    aria::Property<std::string> title;
    aria::Property<std::string> hint;
    aria::Property<std::string> languageLabel;
    /// Available languages (code, localized label) — display data owned by VM.
    struct LangEntry { std::string code; std::string label; };
    [[nodiscard]] std::vector<LangEntry> available_languages() const;

    // Language-switch button labels (i18n).
    aria::Property<std::string> zhLabel;
    aria::Property<std::string> enLabel;


    /// Switch language (the View passes a language code, e.g. "zh-CN" / "en").
    aria::Command<std::string> switchLanguage;

    void on_activate() override;

private:
    aria::i18n::TextBindings texts_{locale_, "settings"};  // last
};

}  // namespace wb::settings