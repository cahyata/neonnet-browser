// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What each site may do (camera, location, ...): allow, block, or no answer yet, kept per origin
// in sitepermissions.txt. The lock icon in the address bar and neonnet://permissions change them.
//
// Everything is safe on any thread, except Load(), which comes before anything else.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace permissions {

// In the order the site panel lists them.
enum class Kind {
    Location, Camera, Microphone, Notifications, Clipboard, Popups, Javascript, Sensors, Screen, CameraControl, Midi,
    KeyboardLock, PointerLock, MultipleDownloads, LocalFonts, IdleDetection, WindowManagement, FileSystem,
    EmbeddedStorage, ProtectedMedia, ProtocolHandler, LocalNetwork, Other,
    Count
};

struct Info {
    Kind kind;
    const wchar_t* key;     // its name in the file and in NeonNet's pages
    const wchar_t* label;
    const wchar_t* ask;     // ends "this site wants to ..."
    bool common;            // listed in the site panel even without an answer
};
const Info& About(Kind kind);
const Info* Find(const std::wstring& key);   // null for a key no permission has

// An answer.
const int ASK = 0, ALLOW = 1, BLOCK = 2;

// An origin whose answers are saved: http or https, and nothing after the host and port.
bool ValidOrigin(const std::wstring& origin);

// Called when an answer was given or taken back, whoever asked for it. An empty `key` means that
// every answer of the site was taken back.
using Listener = std::function<void(const std::wstring& origin, const std::wstring& key, int answer)>;

// Reads <folder>\sitepermissions.txt. An incognito window starts with no answers and keeps its own
// in memory.
void Load(const std::wstring& folder, bool incognito, Listener onChange);

int Get(const std::wstring& origin, const std::wstring& key);
void Set(const std::wstring& origin, const std::wstring& key, int answer);   // ASK removes the entry
void Reset(const std::wstring& origin);
void Clear();

struct Answer { std::wstring origin, key; int value; };
std::vector<Answer> All();

// For neonnet://permissions: {"sites":[{"origin":"https://x.example","perms":[{"k":"camera","l":"Camera","v":1}]}]}
std::string ListJson();
// For the site panel, an array like "perms" above: the common permissions, then any other one that
// has an answer (v is 0 without one).
std::string SiteJson(const std::wstring& origin);

}  // namespace permissions
