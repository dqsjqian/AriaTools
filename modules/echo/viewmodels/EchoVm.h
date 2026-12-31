#pragma once
#include "aria/aria.hpp"
#include "aria/binding/view_model.hpp"
#include "aria/i18n/i18n.hpp"
namespace wb::echo {
class EchoVm : public aria::binding::ViewModel {
public:
    explicit EchoVm(std::shared_ptr<aria::i18n::LocaleContext> locale)
        : texts_(std::move(locale), "echo") {
        texts_.text(title, "title");
        texts_.text(message, "message");
    }
    aria::Property<std::string> title;
    aria::Property<std::string> message;
private:
    aria::i18n::TextBindings texts_;  // last: released before the bound properties
};
}  // namespace wb::echo
