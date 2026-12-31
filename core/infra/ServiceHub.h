#pragma once
//
// ServiceHub — Stable service layer aggregate (app-level low-level infrastructure).
//
// Responsibilities:
//   * Hold and assemble all "stable services" (locale/storage/secret/crypto/settings/sync);
//   * Use aria::runtime::Container for dependency injection (register_instance);
//   * Hold the single aria::runtime::EventBus for cross-module communication.
//
// Modules obtain a ServiceHub& only via ModuleContext, fetching interfaces
// through service<I>(); they never new services themselves and don't know
// concrete implementation types.
//
#include "infra/storage/IStorageService.h"
#include "infra/secret/ISecretStore.h"
#include "infra/crypto/ICryptoService.h"
#include "infra/settings/ISettingsService.h"
#include "infra/sync/ISyncService.h"
#include "infra/http/IHttpClient.h"

#include "aria/async/executor.hpp"
#include "aria/i18n/i18n.hpp"
#include "aria/runtime/container.hpp"
#include "aria/runtime/event_bus.hpp"
#include "aria/scheduler.hpp"

#include <memory>
#include <string>

namespace wb::infra {

/// Workbench locale policy on top of aria::i18n: XML resources under
/// `root/<domain>/strings[_<lang>].xml`, zh-CN as the default language,
/// `common` as the shared domain and domain-first fallback.
[[nodiscard]] std::shared_ptr<aria::i18n::LocaleContext>
make_locale(std::string root, std::string language = "zh-CN");

class ServiceHub {
public:
    /// i18nBaseDir: i18n resource root directory (per-module <mod>/ subdirectories).
    /// initialLang: startup language.
    explicit ServiceHub(std::string i18nBaseDir, std::string initialLang = "zh-CN");
    ~ServiceHub();

    ServiceHub(const ServiceHub&) = delete;
    ServiceHub& operator=(const ServiceHub&) = delete;

    /// Fetch a stable service (resolved via the DI Container).
    template <typename I>
    [[nodiscard]] I& service() { return *container_.resolve<I>(); }

    /// Cross-module event bus. MUST be the process-wide singleton so a
    /// publish from one module (via ctx.bus()) is received by a subscribe
    /// from another module that uses EventBus::global() directly. If this
    /// returned a private member instance, cart→dashboard cross-module
    /// events would silently never arrive (two different buses).
    [[nodiscard]] aria::runtime::EventBus& bus() {
        return aria::runtime::EventBus::global();
    }
    [[nodiscard]] aria::runtime::Container& container() { return container_; }

    // ── Platform executors (injected by each platform shell before the VMs
    //    are created; business VMs pull them from ModuleContext) ───────────
    /// UI-thread executor. Null → InlineExecutor (synchronous) fallback.
    void set_ui_executor(aria::async::IExecutor* e) { ui_exec_ = e; }
    /// Delayed scheduler (debounce/throttle), usually backed by the UI loop.
    /// Null → a no-op immediate scheduler fallback.
    void set_timer(aria::IDelayedScheduler* t) { timer_ = t; }

    [[nodiscard]] aria::async::IExecutor&     ui_exec();
    [[nodiscard]] aria::async::ThreadPoolExecutor& worker() { return worker_; }
    [[nodiscard]] aria::IDelayedScheduler&    timer();

    [[nodiscard]] std::shared_ptr<aria::i18n::LocaleContext> i18n_context() {
        return container_.resolve<aria::i18n::LocaleContext>();
    }

    // Convenience direct access (high-frequency services).
    [[nodiscard]] aria::i18n::LocaleContext&  i18n()     { return service<aria::i18n::LocaleContext>(); }
    [[nodiscard]] services::IStorageService&  storage()  { return service<services::IStorageService>(); }
    [[nodiscard]] services::ISecretStore&     secret()   { return service<services::ISecretStore>(); }
    [[nodiscard]] services::ICryptoService&   crypto()   { return service<services::ICryptoService>(); }
    [[nodiscard]] services::ISettingsService& settings() { return service<services::ISettingsService>(); }
    [[nodiscard]] services::ISyncService&     sync()     { return service<services::ISyncService>(); }
    [[nodiscard]] services::IHttpClient&      http()     { return service<services::IHttpClient>(); }

private:
    aria::runtime::Container container_;

    aria::async::IExecutor*          ui_exec_ = nullptr;   ///< injected by shell
    aria::IDelayedScheduler*         timer_   = nullptr;   ///< injected by shell
    aria::async::ThreadPoolExecutor  worker_{2};           ///< shared worker pool
    aria::async::InlineExecutor      inline_exec_;         ///< fallback for ui_exec
};

}  // namespace wb::infra