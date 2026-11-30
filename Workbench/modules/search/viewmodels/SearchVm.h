#pragma once
//
// SearchVm — Tab 5: search box
// input → debounce(300ms) → distinct_until_changed → hit history list
//

#include "aria/aria.hpp"
#include "aria/observable_list.hpp"
#include "aria/property_ops.hpp"
#include "aria/binding/view_model.hpp"
#include "aria/i18n/i18n.hpp"

#include <memory>
#include <string>

namespace wb::search {

struct SearchHit {
    std::string q;
    int         seq = 0;
};

class SearchVm final : public aria::binding::ViewModel {
    std::shared_ptr<aria::i18n::LocaleContext> locale_;

public:
    explicit SearchVm(std::shared_ptr<aria::i18n::LocaleContext> locale, aria::IDelayedScheduler& timer);
    [[nodiscard]] aria::i18n::LocaleContext& i18n() const { return *locale_; }

    aria::Property<std::string> title;
    aria::Property<std::string> desc;
    aria::Property<std::string> placeholder;
    aria::Property<std::string> searchesLabel;
    aria::Property<std::string>                  query{""};
    aria::ObservableList<SearchHit>              hits;

    std::shared_ptr<aria::Property<std::string>> debounced;
    std::shared_ptr<aria::Property<std::string>> distinct;

private:
    int seq_ = 0;
    aria::i18n::TextBindings texts_{locale_, "search"};  // last
};

}  // namespace wb::search