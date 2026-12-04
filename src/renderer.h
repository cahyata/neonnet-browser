// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The renderer sub-process half of NeonNet: `Handler()` is what NeonApp::GetRenderProcessHandler()
// returns, and NeonApp is what main.cpp passes to CefExecuteProcess() in every process. The scripts
// it installs in each page, and the messages they send back, live in renderer.cpp.
#pragma once

#include "include/cef_render_process_handler.h"

namespace renderer {

// The one CefRenderProcessHandler of this process, created on the first call.
CefRefPtr<CefRenderProcessHandler> Handler();

}  // namespace renderer
