/* files.cpp -- regular files and atomic replacement.

   Copyright (C) 2026 mb6ockatf

   This file is part of raspdash.

   raspdash is free software: you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by the
   Free Software Foundation, either version 3 of the License, or (at your
   option) any later version.

   raspdash is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with raspdash.  If not, see <https://www.gnu.org/licenses/>.  */

#include <config.h>

#include "files.hpp"

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <random>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace fs = std::filesystem;

namespace files
{
namespace
{
struct Descriptor
{
    int value;

    explicit Descriptor (int descriptor) : value (descriptor) {}
    Descriptor (const Descriptor &) = delete;
    Descriptor &operator= (const Descriptor &) = delete;

    ~Descriptor ()
    {
        if (value >= 0)
            ::close (value);
    }
};

[[noreturn]] void
fail (const fs::path &path, int error = errno)
{
    throw fs::filesystem_error ("regular file", path,
                                std::error_code (error, std::generic_category ()));
}

Descriptor
open_parent (const fs::path &path, bool create)
{
    const auto name = path.filename ();
    if (name.empty () || name == "." || name == ".."
            || path.native ().contains ('\0'))
        fail (path, EINVAL);

    Descriptor parent (AT_FDCWD);
    for (const auto &part : path.parent_path ())
        {
            constexpr int flags = O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
            int child = ::openat (parent.value, part.c_str (), flags);
            if (child < 0 && errno == ENOENT && create && part != "..")
                {
                    if (::mkdirat (parent.value, part.c_str (), 0700) != 0
                            && errno != EEXIST)
                        fail (path);
                    child = ::openat (parent.value, part.c_str (), flags);
                }
            if (child < 0)
                fail (path);
            if (parent.value >= 0)
                ::close (parent.value);
            parent.value = child;
        }
    return Descriptor (std::exchange (parent.value, -1));
}

void
write_all (const fs::path &path, int descriptor, std::string_view body)
{
    while (!body.empty ())
        {
            auto written = ::write (descriptor, body.data (), body.size ());
            if (written < 0 && errno == EINTR)
                continue;
            if (written <= 0)
                fail (path, written < 0 ? errno : EIO);
            body.remove_prefix (static_cast<std::size_t> (written));
        }
}
}

Contents
read_regular (const fs::path &path)
{
    auto parent = open_parent (path, false);
    Descriptor input (::openat (parent.value, path.filename ().c_str (),
                                O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC));
    if (input.value < 0)
        fail (path);
    struct stat status;
    if (::fstat (input.value, &status) != 0)
        fail (path);
    if (!S_ISREG (status.st_mode))
        fail (path, EINVAL);

    using namespace std::chrono;
    Contents result{{}, time_point_cast<util::Clock::duration> (
        sys_seconds{seconds{status.st_mtim.tv_sec}}
        + nanoseconds{status.st_mtim.tv_nsec})};
    char buffer[8192];
    for (;;)
        {
            auto count = ::read (input.value, buffer, sizeof buffer);
            if (count < 0 && errno == EINTR)
                continue;
            if (count < 0)
                fail (path);
            if (!count)
                return result;
            result.body.append (buffer, static_cast<std::size_t> (count));
        }
}

void
replace (const fs::path &path, std::string_view body, bool sync)
{
    auto parent = open_parent (path, true);
    auto name = path.filename ();
    struct stat status;
    if (::fstatat (parent.value, name.c_str (), &status, AT_SYMLINK_NOFOLLOW) == 0)
        {
            if (!S_ISREG (status.st_mode))
                fail (path, EINVAL);
        }
    else if (errno != ENOENT)
        fail (path);

    std::string temp = ".raspdash-" + std::to_string (std::random_device{} ());
    Descriptor output (::openat (parent.value, temp.c_str (),
                                 O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
    if (output.value < 0)
        fail (path);
    try
        {
            write_all (path, output.value, body);
            if (sync && ::fsync (output.value) != 0)
                fail (path);
            if (::close (std::exchange (output.value, -1)) != 0
                    || ::renameat (parent.value, temp.c_str (),
                                   parent.value, name.c_str ()) != 0)
                fail (path);
        }
    catch (...)
        {
            ::unlinkat (parent.value, temp.c_str (), 0);
            throw;
        }
}
}
