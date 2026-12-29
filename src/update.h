// Facet - updating to a newer build from the GitHub repo, and going back if you don't like it.
#pragma once
#include <memory>
#include <string>
#include <vector>

namespace facet {
std::string facetVersion();
bool newerVersion(const std::string& a, const std::string& b); // is a newer than b?

class Updater {
public:
    enum class State { Idle, Checking, UpToDate, Available, Downloading, Ready, Failed };
    struct Status { State state = State::Idle; std::string version, notes, error; size_t bytes = 0; };
    explicit Updater(std::string root);
    void check();                 // in the background
    void download();              // in the background, after check() found something
    Status status() const;
    bool gitCopy() const;         // a git clone updates itself with git pull instead
    // Swap the files. The running program can't overwrite itself, so it is renamed and the new one started after.
    bool install(std::string& error);
    std::string previousVersion() const; // kept from the last update, or empty
    bool goBack(std::string& error);
    void tidy();                  // clear up after an update (called at start)
private:
    struct Shared;
    std::shared_ptr<Shared> s_;
    std::string root_;
};
std::string sha256(const std::string& data);
bool startProgram(const std::string& exe, const std::string& folder, const std::string& options = "");
bool unpack(const std::string& pkg, const std::string& folder, std::string& error); // checks every file
} // namespace facet
