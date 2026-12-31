#pragma once
//
// ModulesManifest — Explicit list of module factories to assemble into the app.
//
// Why explicit (not global self-registration): modules are independent static
// libraries; global constructor self-registration gets stripped by the linker,
// requiring -force_load/whole-archive and is fragile across platforms. An
// explicit manifest is more reliable, and "add a module = add one line here";
// each module remains self-contained and independently buildable.
//
#include "module_api/IModule.h"

#include <memory>
#include <vector>

namespace wb::app {

/// Every enabled module, in manifest order. AppCore registers them in
/// aria::app::ModuleRegistry, which orders them by IModule::order().
[[nodiscard]] std::vector<std::shared_ptr<wb::module_api::IModule>> manifest_modules();

}  // namespace wb::app
