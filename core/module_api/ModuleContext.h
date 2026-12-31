#pragma once
//
// ModuleContext — Context injected into each module.
//
// Modules obtain stable services (ServiceHub) and the event bus through this;
// they never new services themselves and don't know concrete implementations.
// The context also owns the application's composition registries, all of them
// Aria's own types (aria::app) bound to this context:
//
//   views()     page ViewModel factories + cached primary (main-tab) VMs
//   mounts()    extension-point slots (one provider per slot)
//   routes()    typed cross-module navigation targets
//   navigator() the shared navigation stack the View shells render
//
// navigate<I>() is the only Workbench addition: it resolves a typed route and
// pushes the result with Workbench presentation metadata (NavigationEntryVm).
//
#include "infra/ServiceHub.h"
#include "module_api/NavigationEntryVm.h"
#include "aria/app/mount_registry.hpp"
#if __has_include(<aria/app/feature_provider.hpp>)
#include <aria/app/feature_provider.hpp>
#else
#include <aria/app/view_model_provider.hpp>
#endif
#include "aria/binding/navigation.hpp"
#include "aria/binding/view_model.hpp"
#include "aria/runtime/event_bus.hpp"
#include "aria/scheduler.hpp"

#include <memory>
#include <string>
#include <utility>

namespace wb::module_api {

class ModuleContext {
public:
#if __has_include(<aria/app/feature_provider.hpp>)
    using Views  = aria::app::FeatureProvider<ModuleContext>;
#else
    using Views  = aria::app::ViewModelProvider<ModuleContext>;
#endif
    using Mounts = aria::app::MountRegistry<ModuleContext>;
    using Routes = aria::app::TypedRouteRegistry<ModuleContext>;

    explicit ModuleContext(wb::infra::ServiceHub& hub) : hub_(hub) {}
    ModuleContext(const ModuleContext&) = delete;
    ModuleContext& operator=(const ModuleContext&) = delete;

    [[nodiscard]] wb::infra::ServiceHub& services() { return hub_; }
    [[nodiscard]] std::shared_ptr<aria::i18n::LocaleContext> i18n_context() {
        return hub_.i18n_context();
    }
    [[nodiscard]] aria::runtime::EventBus& bus() { return hub_.bus(); }

    /// UI-thread executor (platform-injected; InlineExecutor fallback).
    [[nodiscard]] aria::async::IExecutor& ui_exec() { return hub_.ui_exec(); }
    /// Shared worker thread pool.
    [[nodiscard]] aria::async::ThreadPoolExecutor& worker() { return hub_.worker(); }
    /// Delayed scheduler for debounce/throttle (platform-injected; immediate fallback).
    [[nodiscard]] aria::IDelayedScheduler& timer() { return hub_.timer(); }

    /// Fetch a stable service interface directly.
    template <typename I>
    [[nodiscard]] I& service() { return hub_.service<I>(); }

    /// Page factories: `get(id)` returns the cached primary VM (main tab,
    /// shared by extension-point providers); `create(id)` builds a fresh one.
    [[nodiscard]] Views& views() { return views_; }
    /// Extension-point slots. Hosts `resolve`; providers `provide` and keep the handle.
    [[nodiscard]] Mounts& mounts() { return mounts_; }
    /// Typed navigation targets. Providers `add<I>` and keep the handle.
    [[nodiscard]] Routes& routes() { return routes_; }
    /// Shared navigation stack; Views bind to `current` / `depth`.
    [[nodiscard]] aria::binding::Navigator& navigator() { return navigator_; }

    /// Resolve the provider of `Interface`, hand it `payload` through
    /// `Interface::on_navigate` and push it. Returns false when no provider is
    /// registered or the target did not consume the payload; the stack is then
    /// left untouched.
    template<class Interface, class Payload>
    bool navigate(const Payload& payload, NavOptions options = {}) {
        auto target = routes_.template resolve<Interface>(payload);
        if (!target) return false;
        const auto kind = options.presentation == Presentation::Modal
            ? aria::binding::Presentation::Modal : aria::binding::Presentation::Push;
        navigator_.push(std::make_shared<NavigationEntryVm>(
            std::move(target->provider_id), std::move(target->vm), options.presentation), kind);
        return true;
    }

private:
    wb::infra::ServiceHub& hub_;
    aria::binding::Navigator navigator_;
    Routes routes_{*this};
    Mounts mounts_{*this};
    // Declared last: cached primary VMs (which may observe the slots or the
    // navigator) are destroyed before the registries they use.
    Views views_{*this};
};

}  // namespace wb::module_api
