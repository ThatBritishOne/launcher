// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QStringList>
#include <optional>
struct StartupOptions
{
  QString root, server, proxy;
  QStringList gameArguments;
  std::optional<int> architecture, jobs;
  quint32 waitPid = 0;
  bool launch = false, skipLaunch = false, offline = false, prerelease = false;
  bool noSelfUpdate = false, selfUpdateOnly = false, noProtocol = false, forceSteamRuntime = false;
};
StartupOptions parseStartupOptions (const QStringList&);
