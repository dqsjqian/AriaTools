#pragma once
//
// ChatVm — Tab 7: chat room
//
// Three VMs:
//   ChatPublisherVm    publishes messages onto the EventBus
//   ChatSubscriberVm   subscribes to messages and stores them in an
//                      ObservableList
//   ChatVm             composite parent that owns the two above as
//                      children; activate / deactivate cascades
//                      automatically.
//

#include "aria/aria.hpp"
#include "aria/i18n/i18n.hpp"
#include "aria/command.hpp"
#include "aria/observable_list.hpp"
#include "aria/binding/view_model.hpp"
#include "aria/runtime/event_bus.hpp"

#include "models/ChatMessage.h"

#include <memory>
#include <string>

namespace wb::chat {

class ChatPublisherVm : public aria::binding::ViewModel {
    std::shared_ptr<aria::i18n::LocaleContext> locale_;
    aria::runtime::EventBus& bus_;
public:
    aria::Property<std::string> user{"alice"};
    aria::Property<std::string> draft{""};
    aria::Command<>             send;

    explicit ChatPublisherVm(std::shared_ptr<aria::i18n::LocaleContext> locale, aria::runtime::EventBus& bus);
    [[nodiscard]] aria::i18n::LocaleContext& i18n() const { return *locale_; }

};

class ChatSubscriberVm : public aria::binding::ViewModel {
    aria::runtime::EventBus& bus_;
public:
    aria::ObservableList<ChatMessage> messages;

    explicit ChatSubscriberVm(aria::runtime::EventBus& bus);

};

class ChatVm : public aria::binding::ViewModel {
    std::shared_ptr<aria::i18n::LocaleContext> locale_;

public:
    // UI text (i18n, auto-refresh on language change).
    aria::Property<std::string> title;
    aria::Property<std::string> desc;
    std::shared_ptr<ChatPublisherVm>  publisher;
    std::shared_ptr<ChatSubscriberVm> subscriber;

    explicit ChatVm(std::shared_ptr<aria::i18n::LocaleContext> locale, aria::runtime::EventBus& bus);
    [[nodiscard]] aria::i18n::LocaleContext& i18n() const { return *locale_; }

private:
    aria::i18n::TextBindings texts_{locale_, "chat"};  // last
};

}  // namespace wb::chat