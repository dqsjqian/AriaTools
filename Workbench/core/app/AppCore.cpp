#include "app/AppCore.h"
#include "app/ModulesManifest.h"

#include <stdexcept>

namespace wb::core {

AppCore::AppCore(std::string i18nBaseDir, std::string initialLang)
    : hub_(std::move(i18nBaseDir), std::move(initialLang)),
      ctx_(hub_)
{
    // load_modules() is called by the platform shell AFTER set_ui_executor /
    // set_timer. Doing it here would trip AsyncCommand's graph thread-affinity
    // check on any module that creates an AsyncCommand (e.g. login).
}

std::shared_ptr<aria::binding::ViewModel>
AppCore::create_module_vm(const std::string& moduleId) {
    return ctx_.views().create(moduleId);
}

void AppCore::load_modules() {
    // Each step stages its handles locally: a throwing step releases its own
    // partial work, and the lifecycle releases the earlier steps in reverse.
    lifecycle_.start({
        [this] {
            aria::SubscriptionBag handles;
            for (auto& module : wb::app::manifest_modules()) {
                if (!module) throw std::invalid_argument("null Workbench module");
                aria::app::ModuleDescriptor descriptor{module->id(), module->order()};
                handles += modules_.add(std::move(descriptor), std::move(module));
            }
            module_handles_ = std::move(handles);
            return aria::Subscription([this] { module_handles_.clear(); });
        },
        [this] {
            aria::SubscriptionBag handles;
            for (const auto& module : modules_.ordered()) {
                handles += ctx_.views().add(module->id(),
                    [module](wb::module_api::ModuleContext& context) {
                        return module->create_view_model(context);
                    });
            }
            page_factories_ = std::move(handles);
            return aria::Subscription([this] {
                page_factories_.clear();
                ctx_.views().clear_cache();
            });
        },
        [this] {
            aria::SubscriptionBag handles;
            for (const auto& module : modules_.ordered()) module->contribute(ctx_, handles);
            contributions_ = std::move(handles);
            return aria::Subscription([this] {
                ctx_.navigator().clear();
                contributions_.clear();
            });
        },
        [this] {
            std::vector<ModuleEntry> entries;
            for (const auto& module : modules_.ordered()) {
                entries.push_back({module->id(), module->nav_key(), ctx_.views().get(module->id())});
            }
            entries_ = std::move(entries);
            return aria::Subscription([this] { entries_.clear(); });
        },
    });
}

AppCore::~AppCore() { lifecycle_.stop(); }

std::string AppCore::nav_title(const std::string& navKey) {
    return hub_.i18n().tr("common", navKey);
}

}  // namespace wb::core
