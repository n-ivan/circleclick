#include "storage/Files.hpp"

#include <cerrno>
#include <dirent.h>
#include <unistd.h>

namespace files {

int status(const std::string& path, struct stat& info)
{
#ifdef __3DS__
    return stat(path.c_str(), &info); // The SD filesystem has no links.
#else
    return lstat(path.c_str(), &info);
#endif
}

Kind kind(const std::string& path, struct stat* result)
{
    struct stat info{};
    if (status(path, info))
        return errno == ENOENT ? Kind::Missing : Kind::Other;
    if (result)
        *result = info;
    if (S_ISREG(info.st_mode))
        return Kind::File;
    return S_ISDIR(info.st_mode) ? Kind::Directory : Kind::Other;
}

bool entries(const std::string& directory, const std::function<bool(std::string_view)>& visit)
{
    auto dir = opendir(directory.c_str());
    if (!dir)
        return false;
    bool ok = true;
    while (true) {
        errno = 0;
        const auto entry = readdir(dir);
        if (!entry) {
            ok = errno == 0;
            break;
        }
        const std::string_view name(entry->d_name);
        if (name != "." && name != ".." && !visit(name))
            break;
    }
    return closedir(dir) == 0 && ok;
}

bool ensureDirectory(std::string path)
{
    if (path.empty())
        return false;
    const auto last = path.find_last_not_of('/');
    if (last != std::string::npos && path[last] != ':')
        path.resize(last + 1);
    const auto existing = kind(path);
    if (existing != Kind::Missing)
        return existing == Kind::Directory;
    const auto slash = path.rfind('/');
    if (slash != std::string::npos && slash > 0 && path[slash - 1] != ':' &&
        !ensureDirectory(path.substr(0, slash)))
        return false;
    return mkdir(path.c_str(), 0777) == 0 || (errno == EEXIST && kind(path) == Kind::Directory);
}

bool discard(const std::string& path)
{
    const auto type = kind(path);
    return type == Kind::Missing || (type == Kind::File && unlink(path.c_str()) == 0);
}

std::string pendingPath(const std::string& path)
{
    return path + ".new";
}

std::string backupPath(const std::string& path)
{
    return path + ".backup";
}

bool replace(const std::string& path, bool keepCurrent)
{
    const auto current = kind(path);
    if (current == Kind::File) {
        const auto backup = backupPath(path);
        if (keepCurrent ? !discard(backup) || std::rename(path.c_str(), backup.c_str()) != 0 : !discard(path))
            return false;
    } else if (current != Kind::Missing) {
        return false;
    }
    return std::rename(pendingPath(path).c_str(), path.c_str()) == 0;
}

}
