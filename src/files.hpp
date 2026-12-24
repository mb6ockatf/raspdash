/* files.hpp -- regular files and atomic replacement.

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

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "util.hpp"

namespace files
{
struct Contents
{
    std::string body;
    util::TimePoint modified;
};

Contents read_regular (const std::filesystem::path &path);
void replace (const std::filesystem::path &path, std::string_view body,
              bool sync);
}
