// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// NeonNet.exe --uninstall: asks, removes the shortcuts and the registry entries, and starts the
// folder cleanup that runs after this process has exited. Also the folder purge the incognito
// window and its helper use.
//
// main.cpp passes where this copy is and where it was installed in Env; the names NeonNet
// registers under are the app's (resource.h). Nothing here reaches into main.cpp's global state.
#pragma once

#include <string>

namespace uninstall {

// What a removal takes from the app.
struct Env {
    std::wstring selfDir;       // the folder this NeonNet.exe runs from
    std::wstring installDir;    // the folder the installer registered (empty: the default one)
    std::wstring localAppData;  // %LOCALAPPDATA%
    bool machine = false;       // installed for all users
};

// Runs the removal. Returns the process exit code (0).
int Run(const Env& env);

// Deletes a folder and everything in it (best effort; files still in use are left for the next start).
void PurgeDir(const std::wstring& dir);

}  // namespace uninstall
