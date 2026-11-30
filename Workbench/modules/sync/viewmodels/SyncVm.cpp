#include "viewmodels/SyncVm.h"

namespace wb::sync {

namespace {
constexpr const char* kTokenKey = "gitee.token";
}

SyncVm::SyncVm(std::shared_ptr<aria::i18n::LocaleContext> locale, wb::services::ISyncService& sync,
               wb::services::ISettingsService& settings,
               wb::services::ISecretStore& secrets)
    : locale_(std::move(locale)), dataDir(""),
      remoteUrl(""),
      branch("main"),
      username(""),
      token(""),
      autoSync(true),
      encryptScope(0),
      log(""),
      saveConfig([this] { save_config_(); }),
      syncNow([this] {
          auto r = sync_.sync(settings_.sync(), token_(),
                              [this](const std::string& l) { append_log_(l); });
          status.set(r.message);
      }),
      pushOnly([this] {
          auto r = sync_.push(settings_.sync(), token_(),
                              [this](const std::string& l) { append_log_(l); });
          status.set(r.message);
      }),
      pullOnly([this] {
          auto r = sync_.pull(settings_.sync(), token_(),
                              [this](const std::string& l) { append_log_(l); });
          status.set(r.message);
      }),
      sync_(sync),
      settings_(settings),
      secrets_(secrets)
{
    texts_.text(title,         "title");
    texts_.text(hint,          "hint");
    texts_.text(dataDirLabel,  "data_dir");
    texts_.text(remoteLabel,   "remote");
    texts_.text(branchLabel,   "branch");
    texts_.text(usernameLabel, "username");
    texts_.text(tokenLabel,    "token");
    texts_.text(autoSyncLabel, "auto_sync");
    texts_.text(saveLabel,     "save_config");
    texts_.text(syncLabel,     "sync_now");
    texts_.text(pullLabel,     "pull");
    texts_.text(pushLabel,     "push");
    texts_.localize([this] { status.set(locale_->tr("sync", "ready")); });

    load_config_();
}

void SyncVm::on_activate() { load_config_(); }

void SyncVm::load_config_() {
    const auto& s = settings_.sync();
    dataDir.set(s.dataDir);
    remoteUrl.set(s.remoteUrl);
    branch.set(s.branch);
    username.set(s.username);
    autoSync.set(s.autoSync);
    encryptScope.set(static_cast<int>(s.encryptScope));
    if (auto tk = secrets_.retrieve(kTokenKey)) token.set(*tk);
}

void SyncVm::save_config_() {
    auto& s = settings_.sync();
    s.dataDir     = dataDir.get();
    s.remoteUrl   = remoteUrl.get();
    s.branch      = branch.get();
    s.username    = username.get();
    s.autoSync    = autoSync.get();
    s.encryptScope = static_cast<wb::services::EncryptScope>(encryptScope.get());
    settings_.save();
    if (!token.get().empty()) secrets_.store(kTokenKey, token.get());
    status.set(locale_->tr("sync", "config_saved"));
}

void SyncVm::append_log_(const std::string& line) {
    log.set(log.get() + line + "\n");
}

std::string SyncVm::token_() const {
    if (auto tk = secrets_.retrieve(kTokenKey)) return *tk;
    return "";
}

}  // namespace wb::sync