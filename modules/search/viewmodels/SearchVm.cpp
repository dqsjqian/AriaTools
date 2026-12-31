#include "viewmodels/SearchVm.h"

namespace wb::search {

SearchVm::SearchVm(std::shared_ptr<aria::i18n::LocaleContext> locale, aria::IDelayedScheduler& timer)
    : locale_(std::move(locale)) {
    texts_.text(title, "title");
    texts_.text(desc, "desc");
    texts_.text(placeholder, "placeholder");
    texts_.text(searchesLabel, "searches");

    debounced = aria::debounce(query, std::chrono::milliseconds(300), timer);
    distinct  = aria::distinct_until_changed(*debounced);
    bag() += distinct->on_changed([this](const std::string& q) {
        if (q.empty()) return;
        ++seq_;
        hits.push_back(std::make_shared<SearchHit>(SearchHit{q, seq_}));
    });
}

}  // namespace wb::search