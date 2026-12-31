#pragma once
//
// CartModule — IModule implementation + factory declaration.
//
#include "module_api/IModule.h"

namespace wb::cart {

class CartModule final : public wb::module_api::IModule {
public:
    std::string id() const override { return "cart"; }
    std::string nav_key() const override { return "nav_cart"; }
    int order() const override { return 8; }
    std::shared_ptr<aria::binding::ViewModel>
        create_view_model(wb::module_api::ModuleContext& ctx) override;

    /// Registers the cart page as a cross-module navigation target
    /// (ICartPage; other modules call `ctx.navigate<ICartPage>(params)`) and
    /// provides cart UI for the dashboard's "content" extension point
    /// (hosts call `ctx.mounts().resolve(...)`).
    void contribute(wb::module_api::ModuleContext& ctx,
                    aria::SubscriptionBag& handles) override;
};

}  // namespace wb::cart

namespace wb::module_api { class IModule; }
namespace wb::cart {
std::shared_ptr<wb::module_api::IModule> make_cart_module();
}