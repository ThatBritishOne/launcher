// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QStringList>

namespace hero
{
  // Display order is alphabetical; persisted values use stable map identifiers.
  inline const QStringList& ids ()
  {
    static const QStringList value {"mp_afghan", "mp_derail", "mp_estate", "mp_favela",
      "mp_highrise", "mp_invasion", "mp_checkpoint", "mp_quarry", "mp_rundown", "mp_rust",
      "mp_boneyard", "mp_nightshift", "mp_subbase", "mp_terminal", "mp_underpass", "mp_brecourt"};
    return value;
  }
  inline const QStringList& names ()
  {
    static const QStringList value {"Afghan", "Derail", "Estate", "Favela", "Highrise", "Invasion",
      "Karachi", "Quarry", "Rundown", "Rust", "Scrapyard", "Skidrow", "Sub Base", "Terminal", "Underpass", "Wasteland"};
    return value;
  }
}
