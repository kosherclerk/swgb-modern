// Which renderers not to use. Graphics drivers fail in two ways the game would
// otherwise never get out of:
//  - the driver crashes while it starts, and so every start of the game ends;
//  - the renderer starts, but showing a picture fails, again and again.
// The first is remembered in a small file: a renderer is entered before it is
// started and taken out once it has shown pictures for two seconds. One that is
// still in there from two starts in a row is left out, for a week or until
// another renderer is chosen. Software is never left out.
#pragma once
#include <windows.h>
#include <stdio.h>
#include <time.h>
#include <algorithm>
#include <map>
#include <string>

namespace swgbm {

class RendererGuard {
public:
    // setting: the renderer chosen in the settings; a new choice forgets everything.
    RendererGuard(const std::wstring& file, const std::string& setting) : file_(file), setting_(setting) {
        FILE* f = _wfopen(file.c_str(), L"r");
        char name[32] = "";
        int n = 0;
        long long since = 0;
        if (f && fscanf(f, "%31s %lld", name, &since) == 2 && setting == name && since <= began_ && began_ - since < 7 * 24 * 3600) {
            began_ = since;
            while (tries_.size() < 16 && fscanf(f, "%31s %d", name, &n) == 2) tries_[name] = n;
        }
        if (f) fclose(f);
    }
    ~RendererGuard() { Done(); }            // the game ends as it should
    bool LeftOut(const std::string& name) const {
        const auto t = tries_.find(name);
        const auto f = failures_.find(name);
        return name != "software" && ((t != tries_.end() && t->second >= 2) || (f != failures_.end() && f->second >= 3));
    }
    void Starting(const std::string& name) { tries_[name]++; Save(); trying_ = name; since_ = 0; }
    void NotStarted() { Done(); }           // it said so itself, which is no crash
    // A picture was shown (or not) at the time now, in ms.
    void Shown(ULONGLONG now) {
        if (trying_.empty()) return;
        if (!since_) since_ = now;
        else if (now - since_ >= 2000) Done();
    }
    void Failed(const std::string& name, ULONGLONG now) {
        if (now - lastFailure_ > 60000) failures_.clear();   // a reset now and then is normal
        lastFailure_ = now;
        failures_[name]++;
        Done();
    }

private:
    void Done() { if (!trying_.empty()) { tries_.erase(trying_); trying_.clear(); Save(); } }
    void Save() const {
        if (tries_.empty()) { DeleteFileW(file_.c_str()); return; }
        FILE* f = _wfopen(file_.c_str(), L"w");
        if (!f) return;
        fprintf(f, "%s %lld\n", setting_.c_str(), began_);
        for (const auto& t : tries_) fprintf(f, "%s %d\n", t.first.c_str(), t.second);
        fclose(f);
    }
    std::wstring file_;
    std::string setting_, trying_;
    long long began_ = (long long)time(nullptr);   // the first entry; now if there was none
    std::map<std::string, int> tries_, failures_;
    ULONGLONG since_ = 0, lastFailure_ = 0;
};

} // namespace swgbm
