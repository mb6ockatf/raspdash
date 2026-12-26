/* test_files.cpp -- regular files and atomic replacement.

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

#include "check.hpp"
#include "files.hpp"
#include "source.hpp"
#include "tasks.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace
{
class TestSource : public Source
{
public:
    TestSource () : Source ("test", std::chrono::seconds{60}) {}
    using Source::cache_get;
    using Source::cache_put;
    void fetch () override {}
};

template <typename Function>
bool
rejected (Function action)
{
    try
        {
            action ();
        }
    catch (const fs::filesystem_error &)
        {
            return true;
        }
    return false;
}

void
test_tokens (const fs::path &directory)
{
    auto token = directory / "sub" / "token";
    auto other = directory / "client";
    tasks::Token sample{"access", "refresh"};
    files::replace (other, "unchanged", false);
    fs::create_directory (token.parent_path ());
    fs::create_symlink (other, token.string () + ".tmp");
    tasks::write_token_file (token, sample);
    CHECK (fs::is_symlink (token.string () + ".tmp"));
    CHECK (tasks::parse_token_file (tasks::read_file (token)) == "refresh");
    fs::remove (token);
    fs::create_symlink (other, token);
    CHECK (rejected ([&] { tasks::write_token_file (token, sample); }));
    CHECK (rejected ([&] { tasks::read_file (token); }));
    CHECK (tasks::read_file (other) == "unchanged");
    fs::create_directory_symlink (directory, directory / "link");
    auto indirect = directory / "link" / "client";
    CHECK (rejected ([&] { tasks::read_file (indirect); }));
    CHECK (rejected ([&] { tasks::write_token_file (indirect, sample); }));
    CHECK (tasks::read_file (other) == "unchanged");
    CHECK (rejected ([&] { tasks::read_file (directory); }));
    CHECK (::mkfifo ((directory / "pipe").c_str (), 0600) == 0);
    CHECK (rejected ([&] { tasks::read_file (directory / "pipe"); }));
}

void
test_cache (const fs::path &directory)
{
    auto cache = directory / "cache";
    Source::set_cache_dir (cache);
    TestSource source;
    const std::string body ("a\0b", 3);
    source.cache_put ("../value", body);
    CHECK (fs::exists (cache / "test-.._value"));
    auto entry = source.cache_get ("../value");
    CHECK (entry && entry->body == body);
    CHECK (entry && entry->saved == std::chrono::clock_cast<util::Clock> (
               fs::last_write_time (cache / "test-.._value")));
    fs::create_symlink (directory / "client", cache / "test-link");
    CHECK (!source.cache_get ("link"));
    source.cache_put ("link", "changed");
    CHECK (fs::is_symlink (cache / "test-link"));
    CHECK (tasks::read_file (directory / "client") == "unchanged");
    Source::set_cache_dir ({});
}
}

int
main ()
{
    return check::run ([]
    {
        auto pattern = (fs::temp_directory_path () / "raspdash-XXXXXX").string ();
        if (!::mkdtemp (pattern.data ()))
            throw std::runtime_error ("cannot create test directory");
        test_tokens (pattern);
        test_cache (pattern);
        fs::remove_all (pattern);
    });
}
