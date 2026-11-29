// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QStringList>

namespace game_discovery
{
  // Explicit roots make discovery deterministic in tests. No directory is created.
  QStringList installations (const QStringList& steamRoots);
  QStringList steamRoots ();
}
