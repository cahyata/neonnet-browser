// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The bookmark rules of bookmarks.h, moved from store.cpp. Behaviour is unchanged; the clock and
// the id counter now come from the caller.
#include "bookmarks.h"
#include "listtext.h"

#include <algorithm>
#include <cstdlib>
#include <cwctype>

namespace bookmarks {
namespace {

bool SafeUrl(const std::wstring& url) {
    std::wstring l = listtext::Lower(url);
    return l.rfind(L"http://", 0) == 0 || l.rfind(L"https://", 0) == 0 || l.rfind(L"file:///", 0) == 0;
}

void EntryJson(std::string& o, const Item& e) {
    o += "{\"id\":" + std::to_string(e.id) + ",\"time\":" + std::to_string(e.time) +
         ",\"folder\":" + (e.folder ? "true" : "false") + ",\"url\":";
    listtext::Json(o, e.url);
    o += ",\"title\":";
    listtext::Json(o, e.title);
    o += ",\"parent\":";
    listtext::Json(o, e.parent);
    o += '}';
}

void ExportFolderHtml(std::string& o, const std::vector<Item>& all, const std::wstring& parent, int depth) {
    std::string pad(depth * 4, ' ');
    std::wstring lowP = listtext::Lower(parent);
    for (const Item& e : all) {
        if (listtext::Lower(e.parent) != lowP) continue;
        std::string sec = std::to_string(std::max(0LL, e.time / 1000));
        if (e.folder) {
            o += pad + "<DT><H3 ADD_DATE=\"" + sec + "\" LAST_MODIFIED=\"" + sec + "\">" + listtext::HtmlEsc(e.title) + "</H3>\n";
            o += pad + "<DL><p>\n";
            ExportFolderHtml(o, all, JoinPath(e.parent, e.title), depth + 1);
            o += pad + "</DL><p>\n";
        } else {
            o += pad + "<DT><A HREF=\"" + listtext::HtmlEsc(e.url) + "\" ADD_DATE=\"" + sec + "\">" + listtext::HtmlEsc(e.title.empty() ? e.url : e.title) + "</A>\n";
        }
    }
}

}  // namespace

bool Recordable(const std::wstring& url) {
    return SafeUrl(url) && listtext::Lower(url).rfind(L"https://neonnet.ui/", 0) != 0 && url.size() < 8192;
}

std::wstring CleanFolderName(const std::wstring& raw) {
    std::wstring s = listtext::Clean(raw, 120);
    for (wchar_t& c : s) if (c == L'/' || c == L'\\') c = L'-';
    return listtext::TrimW(std::move(s));
}

std::wstring CleanParentPath(const std::wstring& raw) {
    std::wstring out;
    size_t i = 0;
    while (i < raw.size()) {
        size_t sl = raw.find(L'/', i);
        if (sl == std::wstring::npos) sl = raw.size();
        std::wstring seg = CleanFolderName(raw.substr(i, sl - i));
        if (!seg.empty()) {
            if (!out.empty()) out += L'/';
            out += seg;
        }
        i = sl + 1;
    }
    return out;
}

std::wstring JoinPath(const std::wstring& parent, const std::wstring& name) {
    return parent.empty() ? name : parent + L'/' + name;
}

bool List::Parse(const std::string& text) {
    items_.clear();
    bool understood = true;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (line.empty()) continue;
        size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        if (t2 == std::string::npos) { understood = false; continue; }
        size_t t3 = line.find('\t', t2 + 1);
        Item e;
        e.time = _atoi64(line.substr(0, t1).c_str());
        e.url = listtext::Unesc(line.substr(t1 + 1, t2 - t1 - 1));
        e.title = listtext::Unesc(t3 == std::string::npos ? line.substr(t2 + 1) : line.substr(t2 + 1, t3 - t2 - 1));
        if (t3 != std::string::npos) e.parent = CleanParentPath(listtext::Unesc(line.substr(t3 + 1)));
        if (e.url == L"folder://") {
            e.folder = true;
            e.url.clear();
            e.title = CleanFolderName(e.title);
            if (e.title.empty() || e.time <= 0) { understood = false; continue; }
        } else if (e.url.empty() || e.time <= 0) {
            understood = false;
            continue;
        }
        e.id = NewId();
        items_.push_back(std::move(e));
    }
    return understood;
}

std::string List::Serialize() const {
    std::string data;
    for (const Item& e : items_) {
        data += std::to_string(e.time) + '\t' + (e.folder ? "folder://" : listtext::Esc(e.url)) + '\t' + listtext::Esc(e.title);
        if (!e.parent.empty()) data += '\t' + listtext::Esc(e.parent);
        data += '\n';
    }
    return data;
}

bool List::FolderExists(const std::wstring& parent, const std::wstring& name, long long ignoreId) const {
    std::wstring low = listtext::Lower(name);
    for (const Item& e : items_)
        if (e.folder && e.id != ignoreId && listtext::Lower(e.parent) == listtext::Lower(parent) &&
            listtext::Lower(e.title) == low) return true;
    return false;
}

int List::EnsureFolder(const std::wstring& path, long long time) {
    std::wstring clean = CleanParentPath(path);
    if (clean.empty()) return 0;
    int added = 0;
    std::wstring cur;
    size_t i = 0;
    while (i < clean.size()) {
        size_t sl = clean.find(L'/', i);
        if (sl == std::wstring::npos) sl = clean.size();
        std::wstring seg = clean.substr(i, sl - i);
        if (!seg.empty()) {
            if (!FolderExists(cur, seg)) {
                Item f;
                f.id = NewId();
                f.time = time;
                f.folder = true;
                f.title = seg;
                f.parent = cur;
                items_.push_back(std::move(f));
                added++;
            }
            cur = JoinPath(cur, seg);
        }
        i = sl + 1;
    }
    return added;
}

void List::EnsureFolders() {
    std::vector<std::pair<std::wstring, long long>> need;
    for (const Item& e : items_) if (!e.parent.empty()) need.emplace_back(e.parent, e.time);
    for (const auto& p : need) EnsureFolder(p.first, p.second);
}

long long List::Find(const std::wstring& url) const {
    for (const Item& e : items_) if (!e.folder && e.url == url) return e.id;
    return 0;
}

bool List::HasBookmark(const std::wstring& url, const std::wstring& parent) const {
    std::wstring lowP = listtext::Lower(parent);
    for (const Item& e : items_) if (!e.folder && e.url == url && listtext::Lower(e.parent) == lowP) return true;
    return false;
}

long long List::Add(const std::wstring& url, const std::wstring& title, const std::wstring& parent, long long time) {
    if (!Recordable(url)) return 0;
    std::wstring p = CleanParentPath(parent);
    if (p.empty()) {
        for (const Item& e : items_) if (!e.folder && e.url == url) return e.id;
    } else {
        for (const Item& e : items_) if (!e.folder && e.url == url && listtext::Lower(e.parent) == listtext::Lower(p)) return e.id;
    }
    EnsureFolder(p, time);
    Item e;
    e.id = NewId();
    e.time = time;
    e.url = url;
    e.title = listtext::Clean(title.empty() ? url : title, 500);
    e.parent = p;
    items_.push_back(std::move(e));
    return items_.back().id;
}

long long List::AddFolder(const std::wstring& name, const std::wstring& parent, long long time) {
    std::wstring n = CleanFolderName(name);
    std::wstring p = CleanParentPath(parent);
    if (n.empty() || FolderExists(p, n)) return 0;
    EnsureFolder(p, time);
    Item f;
    f.id = NewId();
    f.time = time;
    f.folder = true;
    f.title = n;
    f.parent = p;
    items_.push_back(std::move(f));
    return items_.back().id;
}

bool List::Delete(long long id) {
    for (size_t i = 0; i < items_.size(); i++) {
        if (items_[i].id != id) continue;
        if (!items_[i].folder) {
            items_.erase(items_.begin() + i);
            return true;
        }
        std::wstring path = JoinPath(items_[i].parent, items_[i].title);
        std::wstring prefix = listtext::Lower(path) + L"/";
        std::wstring lowPath = listtext::Lower(path);
        items_.erase(std::remove_if(items_.begin(), items_.end(), [&](const Item& e) {
            if (e.id == id) return true;
            std::wstring ep = listtext::Lower(e.parent);
            return ep == lowPath || ep.rfind(prefix, 0) == 0;
        }), items_.end());
        return true;
    }
    return false;
}

bool List::Edit(long long id, const std::wstring& title, const std::wstring& url,
                const std::wstring& parent, bool updateParent, long long time) {
    size_t idx = items_.size();
    for (size_t i = 0; i < items_.size(); i++) if (items_[i].id == id) { idx = i; break; }
    if (idx == items_.size()) return false;

    std::wstring targetParent = updateParent ? CleanParentPath(parent) : items_[idx].parent;
    if (items_[idx].folder) {
        std::wstring newName = CleanFolderName(title);
        if (newName.empty()) return false;
        std::wstring oldPath = JoinPath(items_[idx].parent, items_[idx].title);
        std::wstring lowOld = listtext::Lower(oldPath), lowTarget = listtext::Lower(targetParent);
        if (lowTarget == lowOld || lowTarget.rfind(lowOld + L"/", 0) == 0) return false;
        if (FolderExists(targetParent, newName, id)) return false;
        EnsureFolder(targetParent, time);
        items_[idx].title = newName;
        items_[idx].parent = targetParent;
        std::wstring newPath = JoinPath(targetParent, newName);
        if (newPath != oldPath) {
            std::wstring oldPrefix = lowOld + L"/";
            for (Item& e : items_) {
                std::wstring ep = listtext::Lower(e.parent);
                if (ep == lowOld) e.parent = newPath;
                else if (ep.rfind(oldPrefix, 0) == 0) e.parent = newPath + e.parent.substr(oldPath.size());
            }
        }
        return true;
    }
    if (!Recordable(url)) return false;
    EnsureFolder(targetParent, time);
    items_[idx].title = listtext::Clean(title.empty() ? url : title, 500);
    items_[idx].url = url;
    items_[idx].parent = targetParent;
    return true;
}

bool List::Edit(long long id, const std::wstring& title, const std::wstring& url, long long time) {
    return Edit(id, title, url, L"", false, time);
}

std::string List::Json() const {
    std::string o = "[";
    for (size_t i = 0; i < items_.size(); i++) {
        if (i) o += ',';
        EntryJson(o, items_[i]);
    }
    return o + "]";
}

std::string List::BarJson(const std::wstring& parent) const {
    std::wstring p = listtext::Lower(CleanParentPath(parent));
    std::string o = "[";
    bool first = true;
    for (const Item& e : items_) {
        if (listtext::Lower(e.parent) != p) continue;
        if (!first) o += ',';
        first = false;
        o += "{\"id\":" + std::to_string(e.id) + ",\"folder\":" + (e.folder ? "true" : "false") +
             ",\"title\":";
        listtext::Json(o, e.title);
        o += ",\"url\":";
        listtext::Json(o, e.url);
        o += ",\"path\":";
        listtext::Json(o, e.folder ? JoinPath(e.parent, e.title) : L"");
        o += '}';
    }
    return o + "]";
}

std::string List::ExportHtml(long long nowMs) const {
    std::string now = std::to_string(std::max(0LL, nowMs / 1000));
    std::string o =
        "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n"
        "<!-- This is an automatically generated file.\n"
        "     It will be read and overwritten.\n"
        "     DO NOT EDIT! -->\n"
        "<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n"
        "<TITLE>Bookmarks</TITLE>\n"
        "<H1>Bookmarks</H1>\n"
        "<DL><p>\n"
        "    <DT><H3 ADD_DATE=\"" + now + "\" LAST_MODIFIED=\"" + now + "\" PERSONAL_TOOLBAR_FOLDER=\"true\">Bookmarks bar</H3>\n"
        "    <DL><p>\n";
    ExportFolderHtml(o, items_, L"", 2);
    o += "    </DL><p>\n</DL><p>\n";
    return o;
}

bool List::ImportHtml(const std::string& html, long long nowMs, int& addedBookmarks, int& addedFolders) {
    addedBookmarks = 0;
    addedFolders = 0;
    std::wstring w = listtext::DecodeHtmlBytes(html);
    if (w.empty()) return false;

    std::vector<std::wstring> stack;
    std::wstring pendingFolder;
    bool pendingToolbar = false;
    long long pendingTime = 0;
    long long now = nowMs;

    for (size_t i = 0; i < w.size();) {
        size_t lt = w.find(L'<', i);
        if (lt == std::wstring::npos) break;
        size_t gt = w.find(L'>', lt + 1);
        if (gt == std::wstring::npos) break;
        std::wstring tag = w.substr(lt + 1, gt - lt - 1);
        i = gt + 1;

        size_t n0 = 0;
        while (n0 < tag.size() && iswspace(tag[n0])) n0++;
        size_t n1 = n0;
        while (n1 < tag.size() && !iswspace(tag[n1]) && tag[n1] != L'/') n1++;
        std::wstring name = listtext::Lower(tag.substr(n0, n1 - n0));
        if (name.empty() && n0 < tag.size() && tag[n0] == L'/') {
            n1 = n0 + 1;
            while (n1 < tag.size() && !iswspace(tag[n1])) n1++;
            name = listtext::Lower(tag.substr(n0, n1 - n0));
        }

        if (name == L"h3") {
            size_t close = std::wstring::npos;
            for (size_t p = i; (p = w.find(L'<', p)) != std::wstring::npos; p++) {
                if (p + 4 < w.size() && listtext::Lower(w.substr(p, 4)) == L"</h3") { close = p; break; }
            }
            if (close != std::wstring::npos) {
                pendingFolder = CleanFolderName(listtext::StripTags(w.substr(i, close - i)));
                pendingToolbar = listtext::Lower(listtext::HtmlAttr(tag, L"PERSONAL_TOOLBAR_FOLDER")) == L"true";
                long long sec = _wtoi64(listtext::HtmlAttr(tag, L"ADD_DATE").c_str());
                pendingTime = sec > 0 ? sec * 1000 : now;
                size_t endGt = w.find(L'>', close);
                if (endGt != std::wstring::npos) i = endGt + 1;
            }
        } else if (name == L"dl") {
            std::wstring cur = stack.empty() ? L"" : stack.back();
            if (!pendingFolder.empty()) {
                // Top-level PERSONAL_TOOLBAR_FOLDER maps directly to NeonNet's Bookmarks bar (root)
                if (pendingToolbar && cur.empty()) {
                    stack.push_back(L"");
                } else {
                    std::wstring nextPath = JoinPath(cur, pendingFolder);
                    addedFolders += EnsureFolder(nextPath, pendingTime);
                    stack.push_back(nextPath);
                }
                pendingFolder.clear();
                pendingToolbar = false;
            } else {
                stack.push_back(cur);
            }
        } else if (name == L"/dl") {
            if (!stack.empty()) stack.pop_back();
            pendingFolder.clear();
            pendingToolbar = false;
        } else if (name == L"a") {
            size_t close = std::wstring::npos;
            for (size_t p = i; (p = w.find(L'<', p)) != std::wstring::npos; p++) {
                if (p + 3 < w.size() && listtext::Lower(w.substr(p, 3)) == L"</a") { close = p; break; }
            }
            if (close != std::wstring::npos) {
                std::wstring href = listtext::TrimW(listtext::HtmlAttr(tag, L"href"));
                std::wstring title = listtext::StripTags(w.substr(i, close - i));
                long long sec = _wtoi64(listtext::HtmlAttr(tag, L"ADD_DATE").c_str());
                long long tm = sec > 0 ? sec * 1000 : now;
                std::wstring cur = stack.empty() ? L"" : stack.back();
                if (Recordable(href) && !HasBookmark(href, cur)) {
                    addedFolders += EnsureFolder(cur, tm);
                    Item e;
                    e.id = NewId();
                    e.time = tm;
                    e.url = href;
                    e.title = listtext::Clean(title.empty() ? href : title, 500);
                    e.parent = cur;
                    items_.push_back(std::move(e));
                    addedBookmarks++;
                }
                size_t endGt = w.find(L'>', close);
                if (endGt != std::wstring::npos) i = endGt + 1;
            }
        }
    }
    return true;
}

}  // namespace bookmarks
