// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <boost/asio.hpp>
#include <launcher/arch/arch-types.hxx>
#include <launcher/cache/cache-types.hxx>
#include <launcher/launcher-progress.hxx>
#include <exception>
#include <filesystem>
#include <optional>
#include <memory>
#include <string>
#include <vector>
#include <atomic>

namespace launcher
{
  struct update_failure
  {
    component_type component;
    std::string what;
    std::exception_ptr error;
  };

  struct sync_settings
  {
    std::shared_ptr<std::atomic_bool> cancelled;
    bool prerelease {false};
    std::size_t jobs {99};
    std::string proxy;
    // The CLI synchronizes both clients. A GUI operation selects one.
    std::optional<architecture> client;
  };

  bool required (architecture, component_type);

  class download_coordinator;
  class cache_coordinator;
  class manifest;

  // Apply an already reconciled plan using the same staged download path
  // as component synchronization (also useful for offline/local fixtures).
  boost::asio::awaitable<void>
  execute_plan (boost::asio::io_context&, download_coordinator&,
                progress_coordinator&, cache_coordinator&,
                std::vector<reconcile_item>, manifest, std::filesystem::path);

  // Cross-process guard shared by CLI and GUI. The lock is outside cache/,
  // because a launcher version change can recreate that directory.
  class installation_guard
  {
  public:
    explicit installation_guard (const std::filesystem::path& root);
    ~installation_guard ();
    installation_guard (const installation_guard&) = delete;
    installation_guard& operator= (const installation_guard&) = delete;
  private:
    struct impl;
    std::unique_ptr<impl> impl_;
  };

  struct run_request
  {
    std::filesystem::path root;
    architecture client {architecture::x86};
    bool launch {false};
    bool skip_remote {false};
    bool force_steam_runtime {false};
    sync_settings sync;
    std::vector<std::string> arguments;
  };

  struct run_result
  {
    std::vector<std::string> warnings;
  };

  // Explicit-root, single-client GUI workflow. No terminal prompt, launcher
  // self-update, shortcut refresh, registry changes or cwd changes.
  boost::asio::awaitable<run_result>
  run_installation (boost::asio::io_context&, run_request, progress_coordinator&);

  // Use the existing GitHub/CDN, manifest, cache and staged download flow.
  // Caller prepares the installation/cache before invoking this operation.
  boost::asio::awaitable<std::vector<update_failure>>
  synchronize_installation (boost::asio::io_context&, std::filesystem::path,
                            sync_settings, progress_coordinator&);

  boost::asio::awaitable<bool>
  check_self_update (boost::asio::io_context&, bool prerelease, bool only,
                     progress_coordinator&, std::vector<std::string> arguments);

  // Native process creation on Windows; Steam/Proton with Wine fallback on Linux.
  boost::asio::awaitable<void>
  execute (boost::asio::io_context&, std::filesystem::path root,
           std::string executable, std::vector<std::string> arguments,
           bool force_steam_runtime);
}
