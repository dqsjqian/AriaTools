// dashboard navigation tests — cross-module routing lives in the VM layer,
// typed through framework-kernel interfaces (no business headers needed).
// Two INDEPENDENT payload channels are exercised:
//   1. typed struct:  navigate<ICartPage>(CartArgs{...}) → on_navigate(const CartArgs&)
//   2. raw json:      navigate<ICartPage>(json{...})     → on_navigate(const json&)
// Plus the graceful-degradation contract for unregistered target interfaces
// and the extension-point (aria::app::MountRegistry) semantics.
#include "module_api/IMountArgs.h"
#include "module_api/ModuleContext.h"
#include "module_api/NavigationEntryVm.h"
#include "module_api/capabilities/cart/ICartPage.h"
#include "module_api/capabilities/dashboard/DashboardSlots.h"
#include "viewmodels/DashboardVm.h"

#include "module/DashboardModule.h"
#include "module/CartModule.h"

#include "viewmodels/CartVm.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace {

int g_failures = 0;

void check(bool cond, const char* what) {
    if (!cond) {
        std::printf("[dashboard-tests] FAIL: %s\n", what);
        ++g_failures;
    } else {
        std::printf("[dashboard-tests] ok: %s\n", what);
    }
}

/// Read the pushed CartVm from the navigation stack top.
wb::cart::CartVm* top_cart(aria::binding::Navigator& nav) {
    auto* entry = dynamic_cast<wb::module_api::NavigationEntryVm*>(nav.current.get().get());
    if (!entry) return nullptr;
    return dynamic_cast<wb::cart::CartVm*>(&entry->inner());
}

}  // namespace

int main() {
    using namespace wb::dashboard;
    using namespace wb::module_api;
    const auto slot = DashboardSlots::kContent;

    // A temp i18n dir is enough: translations fall back to [module/key]
    // when files are missing, which the VM tolerates.
    auto tmp = std::filesystem::current_path() / "dashboard-fixtures";
    std::filesystem::remove_all(tmp);
    std::filesystem::create_directories(tmp);

    {
    wb::infra::ServiceHub hub(tmp.string());
    ModuleContext ctx(hub);
    aria::SubscriptionBag handles;

    // As AppCore does: register page factories, then the contributions.
    // Only dashboard + cart are needed here.
    auto dashboardModule = wb::dashboard::make_dashboard_module();
    auto cartModule = wb::cart::make_cart_module();
    handles += ctx.views().add("cart", [cartModule](ModuleContext& context) {
        return cartModule->create_view_model(context);
    });
    auto mainCartVm = ctx.views().get("cart");
    check(mainCartVm != nullptr && ctx.views().get("cart") == mainCartVm,
          "views().get caches the primary cart VM");
    dashboardModule->contribute(ctx, handles);
    cartModule->contribute(ctx, handles);

    aria::SubscriptionBag duplicate;
    bool rejected = false;
    try { cartModule->contribute(ctx, duplicate); } catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "contributing the same route/slot twice throws");
    check(ctx.mounts().module_of(slot) == std::optional<std::string>("cart"),
          "rejected duplicate leaves the original provider in place");

    auto vm = std::static_pointer_cast<DashboardVm>(dashboardModule->create_view_model(ctx));
    auto& nav = ctx.navigator();

    check(vm->navigator().current.get() == nullptr, "nav root is empty");
    check(vm->navDepth.get() == 0, "nav depth 0 at root");
    check(vm->navCurrentModule.get().empty(), "navCurrentModule empty at root");
    check(vm->navPresentation.get() == 0, "navPresentation 0 at root");

    // ── Channel 1: typed struct ─────────────────────────────────────────
    check(ctx.navigate<ICartPage>(CartArgs{.product = "Apple", .price = 2.5}),
          "typed struct navigate succeeds");
    auto* entry = dynamic_cast<NavigationEntryVm*>(vm->navigator().current.get().get());
    check(entry != nullptr, "current is a NavigationEntryVm");
    check(entry && entry->module_id() == "cart", "entry targets cart module");
    check(entry && entry->presentation() == Presentation::Push,
          "default presentation is Push (embedded, backward compatible)");
    check(vm->navDepth.get() == 1, "nav depth 1 after push");
    check(vm->navCurrentModule.get() == "cart", "navCurrentModule mirrors cart");
    check(vm->navPresentation.get() == 0, "navPresentation mirrors Push(0)");
    check(entry && entry->inner().is_active().get(), "pushed cart VM is active");

    auto* cart = top_cart(nav);
    check(cart != nullptr, "pushed entry inner is CartVm");
    check(cart && cart != mainCartVm.get(), "navigation builds a fresh cart VM");
    check(cart && cart->draftName.get() == "Apple",
          "typed channel prefilled draft name (CartArgs.product)");
    check(cart && cart->draftPrice.get() == 2.5,
          "typed channel prefilled draft price (CartArgs.price)");

    // ── Channel 2: raw json (free-form, caller/consumer independent) ──
    // The caller sends MORE fields than the consumer needs ("note" is
    // ignored by CartVm) — json payloads are not tied to any struct shape.
    check(ctx.navigate<ICartPage>(
              nlohmann::json{{"product", "Pear"}, {"price", 1.5}, {"note", "from dashboard"}}),
          "raw-json navigate succeeds");
    check(vm->navDepth.get() == 2, "nav depth 2 after json push");
    auto* cart2 = top_cart(nav);
    check(cart2 && cart2->draftName.get() == "Pear",
          "json channel prefilled draft name (parsed from json)");
    check(cart2 && cart2->draftPrice.get() == 1.5,
          "json channel prefilled draft price (parsed from json)");

    // ── Presentation kinds: modal / window ─────────────────────────────
    // Stack is [cart(Apple), cart(Pear)] at this point (depth 2).
    check(vm->navBack.can_execute(), "navBack enabled while stacked");
    vm->modalCart.execute();
    auto* mEntry = dynamic_cast<NavigationEntryVm*>(vm->navigator().current.get().get());
    check(mEntry != nullptr, "modal cart entry pushed");
    check(mEntry && mEntry->presentation() == Presentation::Modal,
          "modalCart uses Presentation::Modal");
    check(vm->navPresentation.get() == 1, "navPresentation mirrors Modal(1)");
    vm->navBack.execute();
    check(vm->navDepth.get() == 2, "modal pop returns to previous entry");
    check(vm->navCurrentModule.get() == "cart", "previous cart visible after modal pop");

    vm->windowCart.execute();
    auto* wEntry = dynamic_cast<NavigationEntryVm*>(vm->navigator().current.get().get());
    check(wEntry != nullptr, "window cart entry pushed");
    check(wEntry && wEntry->presentation() == Presentation::Window,
          "windowCart uses Presentation::Window");
    check(vm->navPresentation.get() == 2, "navPresentation mirrors Window(2)");
    vm->navBack.execute();
    check(vm->navDepth.get() == 2, "window pop returns to previous entry");

    vm->navBack.execute();
    check(vm->navDepth.get() == 1, "nav depth 1 after popping json cart");
    vm->navBack.execute();
    check(vm->navDepth.get() == 0, "nav depth 0 back at root");
    check(vm->navigator().current.get() == nullptr, "nav root empty after pops");

    // ── Graceful degradation: unregistered target interface ────────────
    struct UnregisteredTarget : INavigationTarget {
        bool on_navigate(const nlohmann::json&) override { return false; }
    };
    check(!ctx.navigate<UnregisteredTarget>(nlohmann::json{}),
          "navigate to unregistered target returns false");
    check(vm->navDepth.get() == 0, "failed navigation leaves stack untouched");

    // ── Success signalling: target that does NOT implement a channel ───
    // A target registering ICartPage but only handling json: navigating with
    // a typed CartArgs must FAIL (target reports not consumed), so the caller
    // knows its payload was not delivered — not a silent no-op push.
    class JsonOnlyCart : public aria::binding::ViewModel,
                         public ICartPage {
    public:
        bool on_navigate(const nlohmann::json& payload) override {
            lastProduct_ = payload.value(ICartPage::kParamProduct, std::string{});
            return true;
        }
        std::string lastProduct_;
    };
    check(ctx.routes().remove<ICartPage>(), "explicitly remove previous route before replacing it");
    auto jsonRoute = ctx.routes().add<ICartPage>(
        "jsoncart",
        [](ModuleContext&) -> std::shared_ptr<aria::binding::ViewModel> {
            return std::make_shared<JsonOnlyCart>();
        });
    check(ctx.navigate<ICartPage>(nlohmann::json{{"product", "Kiwi"}}),
          "json navigate to json-only target succeeds");
    check(vm->navDepth.get() == 1, "json-only push landed on stack");
    check(nav.pop(), "pop json-only page");
    check(!ctx.navigate<ICartPage>(CartArgs{.product = "Mango", .price = 9.0}),
          "typed navigate to json-only target returns false (not consumed)");
    check(vm->navDepth.get() == 0, "unconsumed typed push leaves stack untouched");
    jsonRoute.release();
    check(!ctx.navigate<ICartPage>(nlohmann::json{{"product", "Kiwi"}}),
          "releasing the route handle unregisters the target");

    // ── Extension points: aria::app::MountRegistry semantics ───────────
    // cart's contribute() provided slot "dashboard.content"; the host
    // (dashboard) resolves it without knowing the provider.
    auto& mounts = ctx.mounts();
    check(mounts.provided(slot), "cart provided the dashboard.content slot");
    check(mounts.module_of(slot) == std::optional<std::string>("cart"),
          "module_of resolves to the provider module id");
    auto mounted = mounts.resolve(slot);
    check(mounted.has_value(), "resolve builds the mounted VM");
    check(mounted && mounted->provider_id == "cart", "resolved mount is cart");
    check(mounted && mounted->vm == mainCartVm, "resolved mount is the primary cart VM");
    check(!mounts.resolve("no.such.slot").has_value(),
          "unknown slot resolves to nullopt (graceful degradation)");
    check(!mounts.set_enabled("no.such.slot", false),
          "set_enabled on unknown slot returns false");
    check(mounts.set_enabled(slot, false),
          "set_enabled disables a live slot without dropping its provider");
    check(!mounts.provided(slot), "disabled slot reports not provided");
    check(!mounts.resolve(slot).has_value(), "disabled slot resolves to nullopt");
    check(mounts.set_enabled(slot, true),
          "set_enabled re-enables the slot (provider factory preserved)");
    check(mounts.provided(slot), "re-enabled slot reports provided again");

    // ── Extension points: dashboard VM mount toggle ────────────────────
    // Fresh VM: the slot is provided (enabled) by cart at load time, so the
    // dashboard reflects it immediately.
    auto vm2 = std::static_pointer_cast<DashboardVm>(dashboardModule->create_view_model(ctx));
    check(vm2->mountedModule.get() == "cart", "dashboard sees the mounted provider");
    check(vm2->mountedVm.get() != nullptr, "dashboard holds the mounted VM");
    check(!vm2->mountStatus.get().empty(), "mount status is set");
    // Shared-instance semantics: the mounted VM is the provider's PRIMARY
    // (main-tab) VM, so Android command routing needs no mount-aware
    // dispatch — typing / addItem on the mounted cart edits the same VM.
    check(vm2->mountedVm.get() == mainCartVm,
          "mounted VM is the provider's primary (shared) instance");

    vm2->mountToggle.execute();  // disable the extension
    check(vm2->mountedModule.get().empty(), "toggle off clears the mounted module");
    check(vm2->mountedVm.get() == nullptr, "toggle off clears the mounted VM");

    vm2->mountToggle.execute();  // re-enable
    check(vm2->mountedModule.get() == "cart", "toggle on restores the mounted module");
    check(vm2->mountedVm.get() == mainCartVm,
          "toggle re-mounts the shared primary instance");

    // ── Extension points: json mount parameters (IMountArgs) ───────────
    // The host passes json args to the provider via on_mount; the mounted
    // cart prefills draftName/draftPrice from them.
    auto mArgs = mounts.resolve<IMountArgs>(
        slot, nlohmann::json{{"product", "From Mount"}, {"price", 4.2}});
    check(mArgs.has_value(), "resolve<IMountArgs> with json args succeeds");
    check(mArgs && mArgs->vm == mainCartVm,
          "arg-resolved mount is still the shared primary VM");
    auto* cartMounted = mArgs ? dynamic_cast<wb::cart::CartVm*>(mArgs->vm.get()) : nullptr;
    check(cartMounted && cartMounted->draftName.get() == "From Mount",
          "mount args prefilled draftName via on_mount");
    check(cartMounted && cartMounted->draftPrice.get() == 4.2,
          "mount args prefilled draftPrice via on_mount");

    // TYPED mount channel: resolve<IMountCartArgs>(slot, CartArgs{...}) —
    // compile-time checked struct fields, no json round-trip.
    auto mTyped = mounts.resolve<IMountCartArgs>(
        slot, CartArgs{.product = "Typed Mount", .price = 6.6});
    check(mTyped.has_value(), "typed resolve succeeds");
    auto* cartTyped = mTyped ? dynamic_cast<wb::cart::CartVm*>(mTyped->vm.get()) : nullptr;
    check(cartTyped && cartTyped->draftName.get() == "Typed Mount",
          "typed mount prefilled draftName via IMountCartArgs");
    check(cartTyped && cartTyped->draftPrice.get() == 6.6,
          "typed mount prefilled draftPrice via IMountCartArgs");

    // Releasing the contribution handles removes the slot; the host refreshes.
    handles.clear();
    check(!mounts.provided(slot), "released handles revoke the slot");
    check(vm2->mountedVm.get() == nullptr && vm2->mountedModule.get().empty(),
          "host observes the revoked slot");
    }

    std::filesystem::remove_all(tmp);

    std::puts(g_failures == 0 ? "[dashboard-tests] PASS" : "[dashboard-tests] FAIL");
    return g_failures == 0 ? 0 : 1;
}
