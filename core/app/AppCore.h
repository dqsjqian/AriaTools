#pragma once
//
// AppCore — Platform-independent application core. Assembles the ServiceHub
// (stable services) and runs the module startup transaction on Aria's
// application composition types (aria::app). Contains no UI adapters or
// BindingEngine (each platform shell holds those).
//
#include "infra/ServiceHub.h"
#include "aria/app/module_registry.hpp"
#include "module_api/IModule.h"
#include "module_api/ModuleContext.h"

#include <memory>
#include <string>
#include <vector>

namespace wb::core {

/// An assembled module entry (id + navigation title key + VM instance).
struct ModuleEntry {
    std::string id;
    std::string navKey;
    std::shared_ptr<aria::binding::ViewModel> vm;
};

class AppCore {
public:
    /// i18nBaseDir: runtime i18n/ directory path (a <mod>/ subdirectory per module's text).
    /// Construction only initializes the ServiceHub. Call set_ui_executor /
    /// set_timer to inject platform services BEFORE load_modules(), otherwise
    /// AsyncCommand-bearing VMs (e.g. login) will throw at construction time.
    explicit AppCore(std::string i18nBaseDir, std::string initialLang = "zh-CN");
    ~AppCore();

    AppCore(const AppCore&) = delete;
    AppCore& operator=(const AppCore&) = delete;

    /// Inject platform executors (must be called BEFORE load_modules()).
    /// QtAppShell sets QtDispatcher (which doubles as IExecutor +
    /// IDelayedScheduler) so AsyncCommand gets a UI-thread co_await target
    /// that satisfies the graph thread-affinity invariant (InlineExecutor
    /// fallback would trip it when worker runs on a different thread).
    void set_ui_executor(aria::async::IExecutor* e) { hub_.set_ui_executor(e); }
    void set_timer(aria::IDelayedScheduler* t)     { hub_.set_timer(t); }

    /// Register the manifest modules, their page factories and contributions,
    /// then build each primary VM. A failing step rolls back every earlier
    /// step (aria::app::ModuleLifecycle); a later call may retry.
    /// Idempotent once started: calling again is a no-op.
    void load_modules();

    [[nodiscard]] const std::vector<ModuleEntry>& modules() const { return entries_; }
    [[nodiscard]] wb::infra::ServiceHub& services() { return hub_; }
    [[nodiscard]] aria::i18n::LocaleContext& i18n() { return hub_.i18n(); }
    /// Composition registries (views / mounts / routes / navigator).
    [[nodiscard]] wb::module_api::ModuleContext& context() { return ctx_; }

    /// Get a module's navigation title (current language, from the common module's nav_ key).
    [[nodiscard]] std::string nav_title(const std::string& navKey);

    /// Create a *fresh* ViewModel instance of `moduleId`, independent of the
    /// cached primary (main-tab) VM. Returns nullptr if the id is unknown.
    [[nodiscard]] std::shared_ptr<aria::binding::ViewModel>
    create_module_vm(const std::string& moduleId);

private:
    wb::infra::ServiceHub                          hub_;
    wb::module_api::ModuleContext                  ctx_;
    aria::app::ModuleRegistry<wb::module_api::IModule> modules_;
    // Registration handles per startup step, released in reverse order.
    aria::SubscriptionBag                          module_handles_;
    aria::SubscriptionBag                          page_factories_;
    aria::SubscriptionBag                          contributions_;
    std::vector<ModuleEntry>                       entries_;
    aria::app::ModuleLifecycle                     lifecycle_;
};

}  // namespace wb::core
