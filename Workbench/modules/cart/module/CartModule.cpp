#include "module/CartModule.h"
#include "viewmodels/CartVm.h"

#include "module_api/capabilities/cart/ICartPage.h"
#include "module_api/capabilities/dashboard/DashboardSlots.h"

namespace wb::cart {

std::shared_ptr<aria::binding::ViewModel>
CartModule::create_view_model(wb::module_api::ModuleContext& ctx) {
    return std::make_shared<CartVm>(ctx.i18n_context(), ctx.bus());
}

void CartModule::contribute(wb::module_api::ModuleContext& ctx,
                            aria::SubscriptionBag& handles) {
    // Cart is a navigation target for ICartPage. The factory creates a
    // *fresh* CartVm per navigation; params are delivered via on_navigate.
    handles += ctx.routes().add<wb::module_api::ICartPage>(
        id(),
        [](wb::module_api::ModuleContext& context) -> std::shared_ptr<aria::binding::ViewModel> {
            return std::make_shared<CartVm>(context.i18n_context(), context.bus());
        });

    // Cart provides UI for the dashboard's "content" extension point. The
    // dashboard never includes cart headers — it only knows the slot id;
    // cart never knows who the host is. The mounted VM is the PRIMARY cart
    // instance (shared with the main cart tab): mounted UI and the tab
    // show/edit the SAME data, and side-channel command routing (Android
    // typing / addItem) works without any mount-aware dispatch layer.
    // A null primary (page factory not registered) leaves the slot unmounted.
    handles += ctx.mounts().provide(
        wb::module_api::DashboardSlots::kContent, id(),
        [](wb::module_api::ModuleContext& context) {
            return context.views().get("cart");
        });
}

std::shared_ptr<wb::module_api::IModule> make_cart_module() {
    return std::make_shared<CartModule>();
}

}  // namespace wb::cart