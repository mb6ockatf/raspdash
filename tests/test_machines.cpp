/* test_machines.cpp -- stats parsing, Keenetic login hash, subprocesses.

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

#include <csignal>

#include "check.hpp"
#include "machines.hpp"

using namespace std::chrono;

namespace
{
using namespace machines;

void
test_hosts ()
{
    Stats laptop = parse_stats (check::data ("machines-linux-laptop.txt"));
    CHECK (laptop.hostname == "laptop");
    CHECK (laptop.os == "Debian GNU/Linux 13 (trixie)");
    CHECK (laptop.ncpu == 8);
    CHECK (laptop.load1 && *laptop.load1 > 5.5 && *laptop.load1 < 5.6);
    CHECK (laptop.cpu_pct && *laptop.cpu_pct > 99);
    CHECK (laptop.mem_total == 16000000000ULL);
    CHECK (laptop.mem_avail == 9000000000ULL);
    CHECK (laptop.disk_total && laptop.disk_used && *laptop.disk_used < *laptop.disk_total);
    CHECK (laptop.battery_pct == 100 && laptop.battery_status == "Not charging");

    CHECK (laptop.temps.size () == 6);
    CHECK (laptop.temps.front ().celsius == 58.0);
    CHECK (laptop.temps.back ().chip == "nvme");
    bool has_pkg = false;
    for (const Temp &temp : laptop.temps)
        if (temp.chip == "coretemp" && temp.label == "Package_id_0")
            has_pkg = true;
    CHECK (has_pkg);

    Stats pi = parse_stats (check::data ("machines-linux-pi.txt"));
    CHECK (pi.hostname == "pi");
    CHECK (pi.temps.size () == 1 && pi.temps[0].chip == "cpu_thermal");
    CHECK (!pi.battery_pct);

    Stats mac = parse_stats (check::data ("machines-darwin.txt"));
    CHECK (mac.os == "macOS 15.6");
    CHECK (mac.ncpu == 8);
    CHECK (mac.mem_avail == 6442450000ULL);
    CHECK (mac.temps.empty ());
    CHECK (mac.battery_status == "discharging");

    bool threw = false;
    try
        {
            parse_stats ("sh: 1: raspdash-stats: not found\n");
        }
    catch (const std::runtime_error &)
        {
            threw = true;
        }
    CHECK (threw);
}

void
test_router_addresses ()
{
    CHECK (keenetic_base ("192.168.1.1") == "https://192.168.1.1");
    CHECK (keenetic_base ("router.example.org:8443") == "https://router.example.org:8443");
    CHECK (keenetic_base ("https://[::1]/") == "https://[::1]");
    CHECK (keenetic_base ("http://router/") == "http://router");
    for (auto address :
            {"", "https://", "ftp://router", "user@router", "router/path",
             "router?query", "https://router#fragment"
            })
        {
            bool rejected = false;
            try
                {
                    keenetic_base (address);
                }
            catch (const std::runtime_error &)
                {
                    rejected = true;
                }
            CHECK (rejected);
        }
}

void
test_keenetic ()
{
    CHECK (md5_hex ("") == "d41d8cd98f00b204e9800998ecf8427e");
    CHECK (sha256_hex ("abc") == "ba7816bf8f01cfea414140de5dae2223"
           "b00361a396177a9cb410ff61f20015ad");

    CHECK (keenetic_password ("admin", "Keenetic Starter", "s3cret",
                              "qERe5XlKNmeUeKxFiTVRJiIUgO10KYNC")
           == "419c1bd3799eb71e639659cf5311dc14"
           "f070951b915a0f7f1283627c6a670690");

    Stats router = parse_keenetic (check::data ("machines-keenetic-system.json"),
                                   check::data ("machines-keenetic-version.json"));
    CHECK (router.hostname == "Keenetic-1234");
    CHECK (router.cpu_pct == 7.0);
    CHECK (router.mem_total == 131072ULL * 1024);
    CHECK (router.mem_avail == (70212ULL + 4096 + 15176) * 1024);
    CHECK (!router.swap_total);
    CHECK (router.uptime_s == 431220.0);
    CHECK (router.os == "Starter · KeeneticOS 4.2.5");

    Stats legacy = parse_keenetic (R"({"cpuload": 3, "memory": "100/400",
                                  "uptime": 60})");
    CHECK (legacy.mem_total == 400ULL * 1024 && legacy.mem_avail == 300ULL * 1024);
    CHECK (legacy.os == "KeeneticOS");
}

void
test_commands ()
{
    CommandResult result = run_command ({"/bin/sh", "-s"}, "echo out; echo err >&2;"
                                        " exit 3\n", 5s);
    CHECK (result.status == 3 && result.out == "out\n" && result.err == "err\n");
    CHECK (!result.timed_out);

    std::string big (1 << 20, '#');
    result = run_command ({"/bin/sh", "-c", "echo agent=1"}, big, 5s);
    CHECK (result.status == 0 && result.out == "agent=1\n");

    std::string payload (128 * 1024, '!');
    result = run_command ({"/bin/cat"}, payload, 5s);
    CHECK (!result.timed_out && result.status == 0 && result.out == payload);

    auto t0 = steady_clock::now ();
    result = run_command ({"/bin/sh", "-c", "sleep 10"}, "", 300ms);
    CHECK (result.timed_out);
    CHECK (steady_clock::now () - t0 < 3s);

    bool threw = false;
    try
        {
            run_command ({"/nonexistent/raspdash-no-such-binary"}, "", 1s);
        }
    catch (const std::runtime_error &)
        {
            threw = true;
        }
    CHECK (threw);
}
}

int
main ()
{
    std::signal (SIGPIPE, SIG_IGN);
    return check::run ([]
    {
        test_hosts ();
        test_router_addresses ();
        test_keenetic ();
        test_commands ();
    });
}
