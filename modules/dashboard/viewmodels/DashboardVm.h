#pragma once
//
// DashboardVm — home overview. Text is dispatched by the VM via i18n (View has zero string literals).
//
// Cross-module: subscribes to ItemAddedToCart / OrderPlaced events from the
// EventBus so the home page can show a live "cart: N items" badge without
// any direct coupling to the cart module.
//
// Cross-module navigation: demonstrates typed, param-carrying routing that
// lives entirely in the VM layer. The VM only knows the *interface*
// (wb::module_api::ICartPage) from the framework kernel — it never includes
// the cart module's headers. Routing:
//     ctx.navigate<ICartPage>(params)   // cart implements it
// If no module implements ICartPage (module removed), navigate returns false.
//
#include "aria/aria.hpp"
#include "aria/binding/view_model.hpp"
#include "aria/i18n/i18n.hpp"
#include "module_api/ModuleContext.h"
#include "module_api/capabilities/cart/ICartPage.h"
#include "aria/subscription.hpp"

#include <memory>

namespace wb::dashboard {

class DashboardVm final : public aria::binding::ViewModel {
    wb::module_api::ModuleContext& ctx_;
    std::shared_ptr<aria::i18n::LocaleContext> locale_;

public:
    explicit DashboardVm(wb::module_api::ModuleContext& ctx);

    aria::Property<std::string> welcome;   ///< Welcome text (updates on language change)
    aria::Property<std::string> summary;   ///< Summary text (updates on language change)

    // ── Cross-module live state ────────────────────────────────────────
    /// "Cart: N items" badge text, refreshed by ItemAddedToCart events.
    aria::Property<std::string> cartBadge;
    /// Last order confirmation, refreshed by OrderPlaced events.
    aria::Property<std::string> lastOrder;
    /// Total cart items (int, for badge rendering).
    aria::Property<int> cartItemCount{0};

    // ── Cross-module extension point (mount) ───────────────────────────
    /// The mounted provider's module id for slot "dashboard.content"
    /// ("" = slot empty → View renders the placeholder). Mirrors
    /// ctx.mounts() for side-channel platforms.
    aria::Property<std::string> mountedModule;
    /// The mounted provider's ViewModel instance (nullptr when empty).
    /// The View builds the provider's UI from this via the View factory.
    aria::Property<std::shared_ptr<aria::binding::ViewModel>> mountedVm;
    /// Toggle the extension on/off (set_enabled — the provider stays
    /// registered, the host just flips the switch). Demonstrates live
    /// hot-plug of another module's UI into this page.
    aria::Command<> mountToggle;
    /// Status line: "mounted: cart" / "slot empty" (i18n).
    aria::Property<std::string> mountStatus;
    /// Button label for the toggle (i18n).
    aria::Property<std::string> mountToggleLabel;

    // ── Cross-module navigation (VM-layer routing) ─────────────────────
    /// Open the cart page as a modal dialog (Presentation::Modal).
    aria::Command<> modalCart;
    /// Open the cart page as a standalone window
    /// (Presentation::Window; mobile shells fall back to modal).
    aria::Command<> windowCart;
    /// Pop the navigation stack.
    aria::Command<> navBack;

    /// The shared navigator (ModuleContext-owned). View binds to current/depth.
    [[nodiscard]] aria::binding::Navigator& navigator() const {
        return ctx_.navigator();
    }

    /// Current pushed page's module id ("" when the stack is at root).
    /// Mirrors the navigator for side-channel platforms (Android) that
    /// cannot bind the Navigator directly.
    aria::Property<std::string> navCurrentModule;
    /// Navigation stack depth (mirrors navigator().depth).
    aria::Property<int> navDepth{0};
    /// Current entry's Presentation kind (0=Push, 1=Modal, 2=Window),
    /// mirrored for side-channel platforms.
    aria::Property<int> navPresentation{0};

    /// Button labels for the navigation demo (i18n).
    aria::Property<std::string> modalCartLabel;
    aria::Property<std::string> windowCartLabel;
    aria::Property<std::string> navBackLabel;

private:
    void sync_mount_state();

    // Cross-module subscriptions live for the VM's entire lifetime (not in
    // bag()) so the badge stays current even when the user is on another tab.
    aria::Subscription lang_sub_;
    aria::Subscription cart_sub_;
    aria::Subscription order_sub_;
    aria::Subscription qty_sub_;
    aria::Subscription nav_sync_sub_;
    aria::Subscription mount_sub_;
    aria::i18n::TextBindings texts_{locale_, "dashboard"};  // last
};

}  // namespace wb::dashboard