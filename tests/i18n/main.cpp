// Workbench locale policy on top of aria::i18n. Aria's own tests cover the
// generic catalog/context/binding behaviour; this checks the policy chosen by
// wb::infra::make_locale (zh-CN default, "common" shared domain, domain-first
// fallback) and the ViewModel composition pattern the modules use.
#include "infra/ServiceHub.h"

#include "aria/binding/view_model.hpp"
#include "aria/i18n/i18n.hpp"
#include "aria/reactive/reactive.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

namespace fs = std::filesystem;
int failures = 0, checks = 0;
void check(bool ok, const char* label) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL " << label << '\n'; }
}
void write(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << "<resources>" << data << "</resources>";
}

// The module pattern: the locale is injected, TextBindings is the last member.
struct TestVm : aria::binding::ViewModel {
    aria::Property<std::string> title;
    aria::Property<std::string> label;
    explicit TestVm(std::shared_ptr<aria::i18n::LocaleContext> locale, int& updates)
        : locale_(std::move(locale)) {
        texts_.text(label, "title");
        texts_.localize([this, &updates] {
            aria::reactive::untracked([this, &updates] {
                ++updates;
                title.set(locale_->tr("alpha", "title") + label.get());
            });
        });
    }
private:
    std::shared_ptr<aria::i18n::LocaleContext> locale_;
    aria::i18n::TextBindings texts_{locale_, "alpha"};
};

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const fs::path root(argv[1]);
    fs::remove_all(root);
    fs::create_directories(root);
    write(root/"alpha/strings.xml", R"(<string name="title">Alpha 中文</string><string name="priority">模块默认</string><string name="empty"></string><string name="entities">A &amp; B &lt; C &gt; D &quot;Q&quot; &apos;S&apos;</string>)");
    write(root/"alpha/strings_en.xml", R"(<string name="title">Alpha English</string>)");
    write(root/"common/strings.xml", R"(<string name="shared">公共中文</string><string name="common_default">默认公共</string>)");
    write(root/"common/strings_en.xml", R"(<string name="shared">Shared English</string><string name="priority">Common English</string>)");
    write(root/"other/strings_fr.xml", R"(<string name="foreign">Forbidden</string>)");

    auto context = wb::infra::make_locale(root.string());
    auto& locale = *context;
    check(locale.language() == "zh-CN", "make_locale starts in zh-CN by default");
    check(locale.tr("alpha", "title") == "Alpha 中文", "default module string");
    check(locale.tr("alpha", "shared") == "公共中文", "default common fallback");
    check(locale.tr("", "shared") == "公共中文", "empty domain reads the common domain");
    check(locale.tr("alpha", "missing") == "[alpha/missing]", "missing placeholder");
    check(locale.tr("alpha", "foreign") == "[alpha/foreign]", "other modules are not searched");
    check(locale.tr("alpha", "empty").empty(), "empty text is a valid hit");
    check(locale.tr("alpha", "entities") == "A & B < C > D \"Q\" 'S'", "XML named entities");
    auto langs = locale.available_languages();
    check(std::find(langs.begin(), langs.end(), "zh-CN") != langs.end(), "default language listed");
    check(std::find(langs.begin(), langs.end(), "en") != langs.end(), "English language discovered");
    check(std::find(langs.begin(), langs.end(), "fr") != langs.end(), "new language discovered");

    int updates = 0, events = 0;
    auto sub = locale.on_language_changed([&](const auto&) { ++events; });
    {
        TestVm vm(context, updates);
        check(vm.label.get() == "Alpha 中文" && vm.title.get() == "Alpha 中文Alpha 中文",
              "initial localization");
        locale.set_language("en");
        check(vm.label.get() == "Alpha English", "text binding refreshes on language change");
        check(vm.title.get().starts_with("Alpha English"), "localize callback refreshes on language change");
        check(locale.tr("alpha", "priority") == "模块默认", "module default precedes common current (DomainFirst)");
        check(locale.tr("alpha", "shared") == "Shared English", "common current-language fallback");
        check(locale.tr("alpha", "common_default") == "默认公共", "common default-language fallback");
        check(locale.tr("alpha", "title", "zh-CN") == "Alpha 中文", "explicit language lookup");
        check(locale.language() == "en", "explicit lookup does not switch locale");
        const auto before = updates;
        vm.label.set("changed");
        check(updates == before, "untracked localize ignores other reactive reads");
        locale.set_language("en");
        check(updates == before && events == 1, "same language does not notify");
    }
    const auto released = updates;
    locale.set_language("zh-CN");
    check(updates == released && events == 2, "VM destruction releases localization bindings");

    auto second = wb::infra::make_locale(root.string(), "en");
    int second_updates = 0;
    auto second_vm = std::make_unique<TestVm>(second, second_updates);
    check(locale.language() == "zh-CN" && second_vm->label.get() == "Alpha English",
          "two contexts retain independent locales");
    context.reset();
    second->set_language("zh-CN");
    check(second_vm->label.get() == "Alpha 中文" && second_updates == 2,
          "destroying one context leaves the other context usable");
    write(root/"alpha/strings.xml", R"(<string name="title">Changed 中文</string>)");
    check(second->reload().has_value(), "catalog reload succeeds");
    check(second_vm->label.get() == "Changed 中文", "VM refreshes after catalog reload");
    second_vm.reset();
    second->set_language("en");
    check(second_updates == 3, "destroyed VM releases catalog and locale bindings");
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
