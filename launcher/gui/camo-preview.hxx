// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QVariantList>
namespace camo_preview
{
  QRgb maskedCamo (QRgb base, QRgb detail);
  QImage decodeIwi (const QByteArray&);
  QString dataUrl (const QImage&);
  // Read only stock main/*.iwd files. Never export or bundle original assets.
  QVariantList originals (const QString& game);
}
