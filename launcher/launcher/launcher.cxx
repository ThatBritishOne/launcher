// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later

#ifdef _WIN32
#  include <winsock2.h>
#  include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include <boost/asio.hpp>
#include <boost/asio/experimental/awaitable_operators.hpp>

#include <boost/process/v2/process.hpp>
#include <boost/process/v2/start_dir.hpp>
#include <boost/process/v2/environment.hpp>

#include <launcher/arch/arch.hxx>

#include <launcher/launcher-cache.hxx>
#include <launcher/launcher-connect-protocol.hxx>
#include <launcher/launcher-download.hxx>
#include <launcher/launcher-github.hxx>
#include <launcher/launcher-http.hxx>
#include <launcher/launcher-installation.hxx>
#include <launcher/launcher-log.hxx>
#include <launcher/launcher-manifest.hxx>
#include <launcher/launcher-options.hxx>
#include <launcher/launcher-progress.hxx>
#include <launcher/launcher-service.hxx>
#include <launcher/launcher-shortcut.hxx>
#include <launcher/launcher-update.hxx>
#include <launcher/launcher-utility.hxx>

#ifdef __linux__
#  include <launcher/launcher-steam-proton.hxx>
#endif

#include <launcher/version.hxx>

namespace bp = boost::process::v2;
namespace asio = boost::asio;
namespace views = std::views;
namespace ranges = std::ranges;

using namespace std;
using namespace std::filesystem;
using namespace boost::asio::experimental::awaitable_operators;

namespace launcher
{
  namespace
  {
    // Log in the launcher category.
    //
    constexpr auto
    info ([] (auto&&... args)
    {
      log::info (categories::launcher (),
                 std::forward<decltype (args)> (args)...);
    });

    constexpr auto
    trace_l2 ([] (auto&&... args)
    {
      log::trace_l2 (categories::launcher (),
                     std::forward<decltype (args)> (args)...);
    });

    constexpr auto
    error ([] (auto&&... args)
    {
      log::error (categories::launcher (),
                  std::forward<decltype (args)> (args)...);
    });

    constexpr auto
    warning ([] (auto&&... args)
    {
      log::warning (categories::launcher (),
                  std::forward<decltype (args)> (args)...);
    });

    // Return the path of the running executable.
    //
    path
    self_path ()
    {
      error_code ec;

#ifdef _WIN32
      vector<wchar_t> b (32768);
      DWORD n (GetModuleFileNameW (nullptr,
                                   b.data (),
                                   static_cast<DWORD> (b.size ())));

      if (n == 0)
        throw system_error (GetLastError (),
                            system_category (),
                            "GetModuleFileNameW failed");

      path p (wstring_view (b.data (), n));
#else
      path p (canonical ("/proc/self/exe", ec));

      if (ec)
        throw system_error (ec, "failed to resolve /proc/self/exe");
#endif

      if (p.empty ())
        throw runtime_error ("executable path resolved to an empty string");

      return p;
    }

    // Change the working directory to the directory of the running
    // executable, which is the installation root.
    //
    void
    reanchor_cwd ()
    {
      error_code ec;

      path d (self_path ().parent_path ());
      current_path (d, ec);

      if (ec)
        throw system_error (ec,
                            "failed to change working directory to: " +
                              to_utf8 (d));

      trace_l2 ("changed working directory to: {}", to_utf8 (d));
    }

    // Return the client that the command line selects. Without one, prompt
    // the user, assuming the x86 client if there is no terminal to prompt
    // on. Return nullopt if the user cancels the prompt.
    //
    optional<architecture>
    resolve_architecture (const options& opt)
    {
      if (opt.arch_specified ())
      {
        info ("client selected on the command line: {}",
              to_string (opt.arch ()));

        return opt.arch ();
      }

      if (!interactive ())
      {
        warning ("no terminal to prompt on, assuming the {} client",
                 to_string (architecture::x86));

        return architecture::x86;
      }

      optional<architecture> a (prompt_architecture ());

      if (a)
        info ("client selected at the prompt: {}", to_string (*a));
      else
        info ("launch cancelled at the client prompt");

      return a;
    }

  }
}

using namespace launcher;

int
main (int argc, char* argv[])
try
{
  options opt (argc, argv);

  // Handle --build2-metadata (see also buildfile).
  //
  if (opt.build2_metadata_specified ())
  {
    auto& o (cout);

    // Note that the export.metadata variable should be the first non-
    // blank/comment line.
    //
    o << "# build2 buildfile iw4x-launcher" << "\n"
      << "export.metadata = 1 launcher" << "\n"
      << "launcher.name = [string] iw4x-launcher" << "\n"
      << "launcher.version = [string] '" << LAUNCHER_VERSION_FULL << "'\n"
      << "launcher.checksum = [string] '" << LAUNCHER_VERSION_FULL << "'\n";

    return 0;
  }

  // Handle --version.
  //
  if (opt.version ())
  {
    auto& o (cout);

    o << "Launcher " << LAUNCHER_VERSION_ID << "\n";

    return 0;
  }

  // Handle --help.
  //
  if (opt.help ())
  {
    auto& o (cout);

    o << "usage: launcher [options]" << "\n"
      << "options:" << "\n";

    opt.print_usage (o);

    return 0;
  }

  // Give the process that keeps our files locked some time to exit (see
  // --wait-pid).
  //
#ifdef _WIN32
  if (opt.wait_pid_specified () && !opt.wait_pid ().empty ())
  {
    unsigned long pid (std::strtoul (opt.wait_pid ().c_str (), nullptr, 10));
    if (pid != 0)
    {
      if (HANDLE h = OpenProcess (SYNCHRONIZE, FALSE, pid))
      {
        WaitForSingleObject (h, 30000);
        CloseHandle (h);
      }
    }
  }
#endif

  reanchor_cwd ();

  // The installation root is the working directory (see reanchor_cwd()).
  //
  // Note that we have no logger yet, so we report the failures of these
  // steps to stderr ourselves.
  //
  path root;
  {
    path cwd (current_path ());

    error_code ec;
    root = canonical (cwd, ec);

    if (ec)
    {
      cerr << "error: unable to canonicalize installation root '"
           << to_utf8 (cwd) << "': " << ec.message () << endl;
      return 1;
    }
  }

  installation ins (root);

  // Make sure the launcher is in the game directory before we create our
  // cache there and install the clients into it. Users regularly run it
  // from wherever they downloaded it to or from the directory that they
  // extracted it into within the game directory. In the latter case point
  // them to the game directory.
  //
  if (!ins.contains_game ())
  {
    string e ("no iw4mp.exe in '" + to_utf8 (root) + "'");
    vector<string> is;

    path p (root.parent_path ());

    if (p != root && installation (p).contains_game ())
    {
      is.push_back ("Modern Warfare 2 is in parent directory '" +
                    to_utf8 (p) + "'");
      is.push_back ("consider moving " +
                    to_utf8 (self_path ().filename ()) + " there");
    }
    else
      is.push_back ("launcher must be in Modern Warfare 2 directory, next "
                    "to iw4mp.exe");

    cerr << "error: " << e << endl;

    for (const string& i: is)
      cerr << "  info: " << i << endl;

#ifdef _WIN32
    // If the console is ours alone, then we were started from Explorer
    // (e.g., by double-clicking) and the console window closes as soon as
    // we exit, taking the diagnostics with it. So in this case we also show
    // them in a message box.
    //
    DWORD ps[2];
    if (GetConsoleProcessList (ps, 2) == 1)
    {
      string m (e);
      m += '\n';

      for (const string& i: is)
      {
        m += '\n';
        m += i;
      }

      MessageBoxW (nullptr,
                   from_utf8 (m).wstring ().c_str (),
                   L"IW4x Launcher",
                   MB_OK | MB_ICONERROR);
    }
#endif

    return 1;
  }

  {
    error_code ec;
    create_directories (path ("cache"), ec);
  }

  active_logger = new logger;

  info ("installation root: {}", to_utf8 (root));

  asio::io_context io;

  if ((!opt.no_self_update () || opt.self_update_only ()) && !opt.skip_remote ())
  {
    progress_coordinator pc (io);
    exception_ptr ex;
    bool restarted (false);

    vector<string> args (argv + 1, argv + argc);

    asio::co_spawn (io,
                    [&io, &opt, &pc, &args, &restarted] ()
                      -> asio::awaitable<void>
    {
      exception_ptr ep;

      try
      {
        restarted = co_await check_self_update (io,
                                                opt.prerelease (),
                                                opt.self_update_only (),
                                                pc,
                                                args);
      }
      catch (...)
      {
        ep = current_exception ();
      }

      co_await pc.stop ();

      if (ep)
        rethrow_exception (ep);

    } (), [&ex] (exception_ptr ep) { ex = ep; });

    io.restart ();
    io.run ();
    io.restart ();

    if (ex)
      rethrow_exception (ex);

    // The new launcher carries on from here.
    //
    if (restarted || opt.self_update_only ())
      return 0;
  }

  // Start afresh if the cache belongs to another launcher version.
  //
  installation_guard guard (root);
  ins.remove_retired ();
  ins.reset_cache (LAUNCHER_VERSION_ID);

  if (!opt.no_shortcuts ())
  {
    shortcut_coordinator sc (self_path (), root);
    sc.refresh ();
  }

  ins.migrate_clients ();

  // Updating each component requires its release, which GitHub and the CDN
  // serve. If they are unavailable, then we can still launch an installed
  // client, so we carry on past the components that we could not update and
  // decide once we know the client (see below).
  //
  vector<update_failure> failures;

  if (!opt.skip_remote ())
  {
    progress_coordinator pc (io);
    sync_settings settings;
    settings.prerelease = opt.prerelease ();
    settings.jobs = opt.jobs ();
    settings.proxy = opt.proxy ();
    exception_ptr sync_ex;
    asio::co_spawn (io, synchronize_installation (io, root, settings, pc),
      [&sync_ex, &failures] (exception_ptr ep, vector<update_failure> result)
      {
        sync_ex = ep;
        failures = std::move (result);
      });
    io.restart ();
    io.run ();
    if (sync_ex)
      rethrow_exception (sync_ex);
  }

  else
  {
    info ("skipping remote checks and reconciliation (--skip-remote)");
  }

  if (!opt.no_connect_protocol ())
  {
    refresh_connect_protocol (
      root / from_utf8 (architecture_executable (architecture::x86)));
  }

  // Without the launch the updates are all there is, so a failed one is an
  // error.
  //
  if (opt.skip_launch ())
  {
    if (!failures.empty ())
      rethrow_exception (failures.front ().error);

    info ("updates completed, skipping game launch as requested and exiting");
    return 0;
  }

  string exe (opt.game_exe ());

  if (exe.empty ())
  {
    optional<architecture> arch (resolve_architecture (opt));

    if (!arch)
      return 0;

    exe = architecture_executable (*arch);

    // Launch the installed version of each component that the client
    // requires and that we could not update. Note that we don't know what a
    // client specified with --game-exe requires.
    //
    if (!failures.empty ())
    {
      cache_coordinator cc (root);

      for (const update_failure& f : failures)
      {
        if (!required (*arch, f.component))
          continue;

        if (!cc.installed (f.component))
        {
          error ("{} is not installed and could not be updated",
                 f.what);
          rethrow_exception (f.error);
        }

        warning ("launching the installed {} since it could not be updated",
                 f.what);
      }
    }
  }

  exception_ptr exec_ex;

  asio::co_spawn (
    io,
    [&io, &root, &opt, &exe] () -> asio::awaitable<void>
  {
    co_await execute (
        io,
        root,
        exe,
        opt.game_args (),
        opt.force_steam_runtime ());

  } (), [&io, &exec_ex] (exception_ptr ep) { exec_ex = ep; io.stop (); });

  io.restart ();
  io.run ();

  if (exec_ex)
    rethrow_exception (exec_ex);

  info ("execution payload dispatched, terminating launcher");

  return 0;
}
catch (const cli::exception& ex)
{
  cerr << "error: " << ex << endl;
  return 1;
}
catch (const exception& ex)
{
  error ("exception caught in main: {}",
         to_utf8_system_message (ex.what ()));
  error ("please report this to the IW4x developers on Discord: "
         "https://discord.com/invite/2ETE8engZM");
  return 1;
}
catch (...)
{
  error ("You've run into a launcher bug we didn't see coming. Since this "
         "isn't something a restart can fix, please report it to our team so "
         "we can investigate.");
  error ("please report this to the IW4x developers on Discord: "
         "https://discord.com/invite/2ETE8engZM");
  return 1;
}
