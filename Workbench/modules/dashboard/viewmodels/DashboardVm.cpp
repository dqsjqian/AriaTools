#include "viewmodels/DashboardVm.h"

#include "events/CrossModuleEvents.h"

#include "module_api/NavigationEntryVm.h"
#include "module_api/capabilities/dashboard/DashboardSlots.h"

#include "aria/runtime/event_bus.hpp"

namespace wb::dashboard {

DashboardVm::DashboardVm(wb::module_api::ModuleContext& ctx)
    : ctx_(ctx),
      locale_(ctx.i18n_context()),
      modalCart([this] {
          // Same navigation, presented as a modal dialog: the View renders
          // the entry as an overlay (Qt QDialog / iOS present / Compose Dialog).
          ctx_.navigate<wb::module_api::ICartPage>(
              wb::module_api::CartArgs{.product = "Apple", .price = 2.5},
              wb::module_api::NavOptions{
                  .presentation = wb::module_api::Presentation::Modal});
      }),
      windowCart([this] {
          // Same navigation, presented as a standalone top-level window
          // (desktop shells). Mobile shells fall back to a modal.
          ctx_.navigate<wb::module_api::ICartPage>(
              wb::module_api::CartArgs{.product = "Apple", .price = 2.5},
              wb::module_api::NavOptions{
                  .presentation = wb::module_api::Presentation::Window});
      }),
      navBack([this] { ctx_.navigator().pop(); }),
      mountToggle([this] {
          // Flip the extension on/off. The cart module registered the slot's
          // provider factory at load time; we only toggle the switch — no
          // knowledge of the provider needed (decoupled both ways).
          const bool enable = mountedModule.get().empty();
          ctx_.mounts().set_enabled(wb::module_api::DashboardSlots::kContent, enable);
      })
{
    texts_.text(welcome, "welcome");
    texts_.text(summary, "summary");
    texts_.text(modalCartLabel, "modal_cart");
    texts_.text(windowCartLabel, "window_cart");
    texts_.text(navBackLabel, "back");
    texts_.text(mountToggleLabel, "mount_toggle");
    // Seed the badge with zero items.
    cartBadge.set(locale_->tr("dashboard", "cart_empty"));
    lastOrder.set(locale_->tr("dashboard", "no_orders"));

    // Seed the extension state from what the cart module registered at
    // load time (dashboard.content is provided by cart's contribute()).
    sync_mount_state();
    mount_sub_ = ctx_.mounts().on_changed([this] { sync_mount_state(); });

    // Cross-module: subscribe to cart events so the home badge updates live
    // whenever the user adds items in the cart module (no direct coupling).
    // Subscription is kept on a standalone member (not bag()) so it survives
    // tab switches — we want the badge to stay current even when the user
    // is on another tab.
    auto& bus = aria::runtime::EventBus::global();
    lang_sub_ = locale_->on_language_changed([this](const std::string&) {
        if (cartItemCount.get() == 0) {
            cartBadge.set(locale_->tr("dashboard", "cart_empty"));
        } else {
            cartBadge.set(locale_->tr("dashboard", "cart_items")
                         + " " + std::to_string(cartItemCount.get()));
        }
    });
    cart_sub_ = bus.subscribe<wb::shared::events::CartStateChanged>(
        [this](const wb::shared::events::CartStateChanged& ev) {
            // Adopt the CURRENT count from the cart module — NOT a running
            // sum. A running sum goes stale when items are removed (the
            // counting bug: deleting a cart item didn't decrement the badge).
            if (ev.origin && ctx_.views().get("cart").get() != ev.origin) return;
            cartItemCount.set(ev.itemCount);
            if (ev.itemCount == 0) {
                cartBadge.set(locale_->tr("dashboard", "cart_empty"));
            } else {
                cartBadge.set(locale_->tr("dashboard", "cart_items")
                             + " " + std::to_string(ev.itemCount));
            }
        });
    // Keep ItemAddedToCart / ItemQtyChanged subscriptions for the richer
    // "what happened" detail (chat / notes use them); the badge count itself
    // is driven by CartStateChanged above.
    order_sub_ = bus.subscribe<wb::shared::events::OrderPlaced>(
        [this](const wb::shared::events::OrderPlaced& ev) {
            lastOrder.set(locale_->tr("dashboard", "order_placed")
                         + ": " + ev.orderId
                         + " (" + std::to_string(ev.itemCount) + " items, "
                         + std::to_string(ev.total) + ")");
        });
    qty_sub_ = bus.subscribe<wb::shared::events::ItemQtyChanged>(
        [this](const wb::shared::events::ItemQtyChanged& ev) {
            lastOrder.set(locale_->tr("dashboard", "qty_changed")
                         + ": " + ev.productName);
        });

    // Mirror the navigation stack to side-channel platforms (Android).
    // Subscribe to `depth` (updated *after* `current` in Navigator::publish_)
    // so both mirrors read fresh values in the same callback.
    auto& nav = ctx_.navigator().current;
    auto& depth = ctx_.navigator().depth;
    auto sync_nav = [this, &nav, &depth] {
        auto* cur = nav.get().get();
        auto* entry = dynamic_cast<wb::module_api::NavigationEntryVm*>(cur);
        navCurrentModule.set(entry ? entry->module_id() : std::string{});
        navPresentation.set(entry
                                ? static_cast<int>(entry->presentation())
                                : 0);
        navDepth.set(static_cast<int>(depth.get()));
    };
    nav_sync_sub_ = depth.on_changed([sync_nav](const auto&) { sync_nav(); });
    sync_nav();
}

void DashboardVm::sync_mount_state() {
    const auto mod =
        ctx_.mounts().module_of(wb::module_api::DashboardSlots::kContent);
    mountedModule.set(mod.value_or(""));
    if (mod) {
        // Extension points carry parameters via TWO channels (mirroring
        // navigation): typed struct — resolve<IMountCartArgs>(slot,
        // CartArgs{...}) — and free-form json. The dashboard uses the typed
        // channel to pre-fill the mounted cart with a product; a host would
        // normally pass its own state.
        auto m = ctx_.mounts().resolve<wb::module_api::IMountCartArgs>(
            wb::module_api::DashboardSlots::kContent,
            wb::module_api::CartArgs{.product = "Mounted Apple",
                                     .price   = 7.5});
        mountedVm.set(m ? std::move(m->vm) : nullptr);
        mountStatus.set(locale_->tr("dashboard", "mount_mounted")
                        + " " + *mod);
    } else {
        mountedVm.set(nullptr);
        mountStatus.set(locale_->tr("dashboard", "mount_empty"));
    }
}

}  // namespace wb::dashboard