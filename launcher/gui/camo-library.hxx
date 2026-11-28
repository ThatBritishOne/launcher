// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QJsonObject>
#include <QMap>
#include <QStringList>
namespace camo_library
{
  struct Library
  {
    QJsonObject manifest;
    QMap<QString, QByteArray> files;
    QString path, sha256;
  };
  QStringList slots ();
  Library load (const QString& archive);
  QJsonObject selection (const QString& game);
  void apply (const QString& game, const Library&, const QJsonObject& choices);
  void restore (const QString& game, const QString& library_id = {});
}
