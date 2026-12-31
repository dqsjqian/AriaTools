#pragma once
//
// IModule — Workbench page contribution contract (statically assembled).
// Aria application modules are generic and do not require this page interface.
// Each module implements this and exports a make_<mod>_module() factory.
// The generated application manifest supplies the modules; AppCore registers
// them in aria::app::ModuleRegistry and owns the startup transaction.
//
#include "aria/binding/view_model.hpp"
#include "aria/subscription.hpp"
#include "module_api/ModuleContext.h"

#include <memory>
#include <string>

namespace wb::module_api {

class IModule {
public:
    virtual ~IModule() = default;

    /// Module id (= i18n subdirectory name, e.g. "notes").
    [[nodiscard]] virtual std::string id() const = 0;

    /// Navigation text key (in the common module, e.g. "nav_notes").
    [[nodiscard]] virtual std::string nav_key() const = 0;

    /// Navigation order (ascending).
    [[nodiscard]] virtual int order() const = 0;

    /// Create this module's ViewModel (injecting services / event bus).
    [[nodiscard]] virtual std::shared_ptr<aria::binding::ViewModel>
        create_view_model(ModuleContext& ctx) = 0;

    /// Cross-module contributions: navigation targets and extension-point
    /// providers, e.g.
    ///   handles += ctx.routes().add<ICartPage>(id(), factory);
    ///   handles += ctx.mounts().provide(DashboardSlots::kContent, id(), factory);
    /// Add every returned handle to `handles`; AppCore releases them on
    /// shutdown or when a later startup step fails. Duplicate or invalid
    /// registrations throw and roll the whole startup back. Called once per
    /// startup, after all page factories are registered; default: none.
    virtual void contribute(ModuleContext& ctx, aria::SubscriptionBag& handles) {
        (void)ctx;
        (void)handles;
    }
};

}  // namespace wb::module_api
