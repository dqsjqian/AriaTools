#pragma once
//
// IMountArgs — free-form JSON parameters for an extension-point mount.
//
// aria::app::MountRegistry is payload-agnostic: `resolve<I>(slot, payload)`
// requires the mounted VM to implement `I::on_mount(payload)` and return
// true. This interface is Workbench's JSON channel for that contract:
//
//   auto mounted = ctx.mounts().resolve<IMountArgs>(slot, nlohmann::json{...});
//
// Typed channels (for example IMountCartArgs) follow the same shape with a
// struct payload. A plain `resolve(slot)` mounts without parameters.
//
#include <nlohmann/json.hpp>

namespace wb::module_api {

class IMountArgs {
public:
    virtual ~IMountArgs() = default;
    /// Return true when the arguments were consumed; false rejects the mount.
    virtual bool on_mount(const nlohmann::json& args) = 0;
};

}  // namespace wb::module_api
