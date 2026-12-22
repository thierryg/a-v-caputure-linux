// SPDX-License-Identifier: MIT
#include "platform/BackendSelector.h"

#include "core/Logger.h"

#include <vector>

namespace lcs {

Result<std::unique_ptr<ICaptureBackend>> selectBackend(SessionType session,
                                                       BackendPreference preference,
                                                       const BackendFactories& factories) {
    struct Candidate {
        const char* name;
        const BackendFactories::Factory* create;
    };
    std::vector<Candidate> candidates;
    switch (preference) {
    case BackendPreference::X11:
        candidates = {{"X11", &factories.x11}};
        break;
    case BackendPreference::Portal:
        candidates = {{"portal", &factories.portal}};
        break;
    case BackendPreference::WaylandNative:
        candidates = {{"wayland", &factories.wayland}};
        break;
    case BackendPreference::XWayland:
        candidates = {{"XWayland", &factories.xwayland}};
        break;
    case BackendPreference::Automatic:
        if (session == SessionType::Wayland) {
            candidates = {{"portal", &factories.portal}, {"wayland", &factories.wayland}};
        } else {
            candidates = {{"X11", &factories.x11}, {"portal", &factories.portal}};
        }
        break;
    }
    std::string failures;
    for (const auto& candidate : candidates) {
        auto backend = (*candidate.create)();
        if (backend) {
            logInfo("platform.backend", "capture backend selected", {{"backend", candidate.name}});
            return backend;
        }
        logWarning("platform.backend", "capture backend unavailable",
                   {{"backend", candidate.name}, {"reason", backend.error().message()}});
        failures += std::string(failures.empty() ? "" : "; ") + candidate.name + ": " +
                    backend.error().message();
    }
    return Error(ErrorCode::UnsupportedDisplay, "no capture backend is usable (" + failures + ")");
}

} // namespace lcs
