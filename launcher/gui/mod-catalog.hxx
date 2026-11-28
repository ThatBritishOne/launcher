// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>
#include <QJsonArray>
#include <QUrl>
#include <QVariantList>

namespace mod_catalog
{
  QJsonArray parseRemote (const QByteArray&, const QUrl& source);
  QVariantList entries (const QString& game_root, const QJsonArray& remote = {});
  QString configurationPath (const QString& game_root, const QString& id, const QJsonArray& remote);
  void install (const QString& game_root, const QString& id, const QJsonArray& remote = {}, const QString& downloaded = {});
  void update (const QString& game_root, const QString& id, const QJsonArray& remote, const QString& downloaded);
  QStringList recover (const QString& game_root);
  void uninstall (const QString& game_root, const QString& id, const QJsonArray& remote = {});
}
