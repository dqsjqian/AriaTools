#pragma once
//
// LoginVm — Tab 6: simulated login
//
// Framework features
//   - binding::ViewModel         is_active / on_activate / on_deactivate
//   - binding::ViewModelScope    cancels every in-flight coroutine on
//                                VM destruction via scope.cancel()
//   - AsyncCommand<R, Args...>   three-state Property fan-out plus
//                                built-in cancellation support
//

#include "aria/aria.hpp"
#include "aria/command.hpp"
#include "aria/i18n/i18n.hpp"
#include "aria/async/async_command.hpp"
#include "aria/async/executor.hpp"
#include "aria/async/task.hpp"
#include "aria/binding/view_model.hpp"
#include "aria/binding/view_model_scope.hpp"

#include <string>

namespace wb::login {

struct LoginResult {
    std::string welcome;
    friend bool operator==(const LoginResult& a, const LoginResult& b) noexcept {
        return a.welcome == b.welcome;
    }
};

class LoginVm : public aria::binding::ViewModel {
    std::shared_ptr<aria::i18n::LocaleContext> locale_;

public:
    // UI text (i18n, auto-refresh on language change).
    aria::Property<std::string> title;
    aria::Property<std::string> desc;
    LoginVm(std::shared_ptr<aria::i18n::LocaleContext> locale, aria::async::IExecutor& ui, aria::async::IExecutor& worker);
    [[nodiscard]] aria::i18n::LocaleContext& i18n() const { return *locale_; }

    aria::Property<std::string> username{"alice"};
    aria::Property<std::string> password{""};

    aria::async::AsyncCommand<LoginResult, std::string, std::string> login;

    /// Parameterless command wrapper around submit(); lets every platform
    /// drive the login button via the same bind_command surface.
    aria::Command<> submitCmd{[this]{ submit(); }};

    /// Reject submission while the VM is suspended.
    void submit();

private:
    aria::binding::ViewModelScope scope_;
    aria::i18n::TextBindings texts_{locale_, "login"};  // last
};

}  // namespace wb::login