#pragma once
//
// WizardVmHostVm — adapts the plain (non-ViewModel) WizardVm to the
// IModule contract (ViewModel lifecycle) by composition.
//
#include "aria/binding/view_model.hpp"
#include "aria/i18n/i18n.hpp"
#include "viewmodels/WizardVm.h"

namespace wb::wizard {

class WizardVmHostVm final : public aria::binding::ViewModel {
public:
    explicit WizardVmHostVm(std::shared_ptr<aria::i18n::LocaleContext> locale)
        : vm_(locale), texts_(std::move(locale), "wizard") {
        texts_.text(title, "title");
        texts_.text(desc,  "desc");
        texts_.text(step1Label,       "step1");
        texts_.text(step2Label,       "step2");
        texts_.text(step3Label,       "step3");
        texts_.text(usernameLabel,    "username");
        texts_.text(emailLabel,        "email");
        texts_.text(finishLabel,       "finish");
        texts_.text(unfinishedLabel,   "unfinished");
        texts_.text(themeLightLabel,     "theme_light");
        texts_.text(themeDarkLabel,      "theme_dark");
        texts_.text(themeSolarizedLabel, "theme_solarized");
    }

    // UI text (i18n, auto-refresh on language change).
    aria::Property<std::string> title;
    aria::Property<std::string> desc;
    aria::Property<std::string> step1Label;
    aria::Property<std::string> step2Label;
    aria::Property<std::string> step3Label;
    aria::Property<std::string> usernameLabel;
    aria::Property<std::string> emailLabel;
    aria::Property<std::string> finishLabel;
    aria::Property<std::string> unfinishedLabel;
    aria::Property<std::string> themeLightLabel;
    aria::Property<std::string> themeDarkLabel;
    aria::Property<std::string> themeSolarizedLabel;
    WizardVm& inner() { return vm_; }
    const WizardVm& inner() const { return vm_; }
private:
    WizardVm vm_;
    aria::i18n::TextBindings texts_;  // last: released before the bound properties
};

}  // namespace wb::wizard