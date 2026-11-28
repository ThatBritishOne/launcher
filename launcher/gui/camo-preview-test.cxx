// SPDX-License-Identifier: GPL-3.0-or-later
#include "camo-preview.hxx"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <miniz.h>
#include <iostream>
#include <stdexcept>

namespace
{
  void require (bool ok, const char* message) {if (!ok) throw std::runtime_error (message);}
  QByteArray iwi (int format, const QByteArray& pixels, int width = 4, int height = 4)
  {
    QByteArray data (32, '\0'); data.replace (qsizetype (0), qsizetype (4), QByteArray ("IWi\x08", 4));
    auto* h (reinterpret_cast<uchar*> (data.data ()));
    qToLittleEndian<quint32> (3, h + 4); h[8] = static_cast<uchar> (format);
    qToLittleEndian<quint16> (width, h + 10); qToLittleEndian<quint16> (height, h + 12); qToLittleEndian<quint16> (1, h + 14);
    for (int i (0); i < 4; ++i) qToLittleEndian<quint32> (data.size () + pixels.size (), h + 16 + i * 4);
    return data + pixels;
  }
  QByteArray colors ()
  {QByteArray data (8, '\0'); data[0] = 0; data[1] = char (0xf8); return data;}
  void write (const QString& file, const QByteArray& data)
  {QFile output (file); require (output.open (QIODevice::WriteOnly) && output.write (data) == data.size (), "cannot write fixture");}
  QByteArray archive (const QByteArray& image)
  {
    mz_zip_archive zip {}; require (mz_zip_writer_init_heap (&zip, 0, 0), "cannot create test archive");
    require (mz_zip_writer_add_mem (&zip, "images/weapon_camo_menu_desert.iwi", image.data (), image.size (), MZ_DEFAULT_COMPRESSION), "cannot add original preview");
    void* memory (nullptr); size_t size (0);
    require (mz_zip_writer_finalize_heap_archive (&zip, &memory, &size), "cannot finish original archive");
    QByteArray result (static_cast<const char*> (memory), size); mz_free (memory); mz_zip_writer_end (&zip); return result;
  }
}

int main (int argc, char** argv)
try
{
  QCoreApplication app (argc, argv);
  // Original shader reference values: zero coverage preserves metal; full
  // coverage adds/subtracts detail around 0.5, even on dark weapon pixels.
  require (camo_preview::maskedCamo (qRgba (20, 80, 140, 0), qRgb (255, 0, 255)) == qRgb (20, 80, 140), "camo changed an unpainted area");
  require (camo_preview::maskedCamo (qRgba (20, 80, 140, 255), qRgb (255, 0, 255)) == qRgb (148, 0, 255), "full-coverage camo does not match MW2 shader");
  require (camo_preview::maskedCamo (qRgba (50, 100, 200, 128), qRgb (255, 0, 255)) == qRgb (114, 36, 255), "partial camo coverage does not match MW2 shader");
  require (camo_preview::maskedCamo (qRgba (0, 0, 0, 255), qRgb (255, 255, 255)) == qRgb (128, 128, 128), "dark weapon pixels incorrectly suppress paint");
  const auto red (iwi (11, colors ()));
  auto image (camo_preview::decodeIwi (red));
  require (image.size () == QSize (4, 4) && image.pixel (3, 3) == qRgba (255, 0, 0, 255), "DXT1 red block decoded incorrectly");
  QByteArray transparent (8, char (0xff)); transparent[0] = transparent[1] = 0;
  require (qAlpha (camo_preview::decodeIwi (iwi (11, transparent)).pixel (0, 0)) == 0, "DXT1 transparency lost");
  require (qAlpha (camo_preview::decodeIwi (iwi (12, QByteArray (8, char (0x88)) + colors ())).pixel (2, 2)) == 136, "DXT3 alpha decoded incorrectly");
  QByteArray alpha (8, '\0'); alpha[0] = char (255);
  image = camo_preview::decodeIwi (iwi (13, alpha + colors (), 3, 2));
  require (image.size () == QSize (3, 2) && image.pixel (2, 1) == qRgba (255, 0, 0, 255), "DXT5 partial block decoded incorrectly");
  require (camo_preview::decodeIwi (iwi (1, QByteArray::fromHex ("0033ff80"), 1, 1)).pixel (0, 0) == qRgba (255, 51, 0, 128), "BGRA pixels decoded incorrectly");
  require (camo_preview::decodeIwi ("bad").isNull () && camo_preview::decodeIwi (red.left (34)).isNull () && camo_preview::decodeIwi (iwi (11, colors (), 4096, 4096)).isNull (), "invalid or oversized image accepted");
  QTemporaryDir temp (QDir::currentPath () + "/original-camo-preview-XXXXXX"); require (temp.isValid (), "cannot create preview fixture");
  const auto missing (camo_preview::originals (temp.path ()));
  require (missing.size () == 8 && missing[0].toMap ()["thumbnailUrl"].toString ().isEmpty (), "missing original preview was fabricated");
  QDir ().mkpath (temp.path () + "/main"); QDir ().mkpath (temp.path () + "/userraw/images");
  const auto bytes (archive (red));
  write (temp.path () + "/main/iw_07.iwd", bytes);
  write (temp.path () + "/userraw/images/weapon_camo_menu_desert.iwi", "replacement should not be read");
  write (temp.path () + "/main/broken.iwd", "invalid archive");
  const auto originals (camo_preview::originals (temp.path ()));
  const auto url (originals[0].toMap ()["thumbnailUrl"].toString ());
  image = QImage::fromData (QByteArray::fromBase64 (url.section (',', 1).toLatin1 ()));
  require (!image.isNull () && qRed (image.pixel (0, 0)) == 255 && qGreen (image.pixel (0, 0)) == 0, "original preview not read from game archive");
  QFile unchanged (temp.path () + "/main/iw_07.iwd"); require (unchanged.open (QIODevice::ReadOnly) && unchanged.readAll () == bytes, "original archive was modified");
  std::cout << "MW2 camo coverage/blending, IWI DXT1/3/5, bitmap, malformed-image, stock-archive and unavailable-preview checks passed\n";
  return 0;
}
catch (const std::exception& e) {std::cerr << e.what () << '\n'; return 1;}
