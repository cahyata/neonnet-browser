// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "updfetch.h"
#include "updater.h"   // upd::ParseLatest() and upd::ParseShaFile(): pure, the only outside code used

namespace updfetch {

Outcome Run(Host& host, const Config& config, bool download) {
    Outcome out;

    std::string json;
    unsigned long status = 0;
    if (!host.GetText(L"https://api.github.com/repos/" + config.repo + L"/releases/latest",
                      2 * 1024 * 1024, json, status)) {
        out.error = status == 404 ? L"no release published yet"
                  : status ? L"server answered " + std::to_wstring(status)
                           : L"no connection";
        return out;
    }
    host.Checked(host.NowMs());

    upd::Release rel;
    std::wstring err;
    if (!upd::ParseLatest(json, config.repo, rel, err)) {
        out.error = err;
        return out;
    }
    out.version = rel.version;
    out.page = rel.pageUrl;
    if (upd::CompareVersions(rel.version, config.currentVersion) <= 0) {
        out.kind = Outcome::Kind::UpToDate;
        return out;
    }
    if (!download) {
        out.kind = Outcome::Kind::Available;
        return out;
    }

    std::string shaText;
    if (!host.GetText(rel.shaUrl, 4096, shaText, status)) {
        out.error = L"checksum download failed";
        return out;
    }
    const std::string want = upd::ParseShaFile(shaText);
    if (want.empty()) {
        out.error = L"checksum file is invalid";
        return out;
    }

    host.EnsureDir(config.updatesDir);
    const std::wstring dest = config.updatesDir + L"\\NeonNet-Setup-" + rel.version + L".exe";
    std::string have;
    if (!(host.Sha256(dest, have) && have == want)) {
        const std::wstring part = dest + L".part";
        int last = -1;
        const std::wstring version = rel.version;
        const Downloaded got = host.Download(rel.installerUrl, part, [&](unsigned long long received, unsigned long long total) {
            const int percent = total ? (int)(received * 100 / total) : 0;
            if (percent != last) {
                last = percent;
                host.Progress(percent, version);
            }
        }, status);
        if (got == Downloaded::CannotCreate) {
            out.error = L"cannot write the update";
            return out;
        }
        const bool ok = got == Downloaded::Ok;
        if (!ok || !host.Sha256(part, have) || have != want || !host.HasPayloadFooter(part)) {
            host.Remove(part);
            out.error = ok ? L"download did not match its checksum" : L"download failed";
            return out;
        }
        host.Remove(dest);
        if (!host.Replace(part, dest)) {
            out.error = L"cannot store the update";
            return out;
        }
    }
    out.kind = Outcome::Kind::Ready;
    out.path = dest;
    out.sha = want;
    return out;
}

}  // namespace updfetch
