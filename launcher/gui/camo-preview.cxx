// SPDX-License-Identifier: GPL-3.0-or-later
#include "camo-preview.hxx"
#include <algorithm>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QtEndian>
#include <miniz.h>
#include <array>
#include <limits>

namespace
{
  quint16 u16 (const uchar* data) {return qFromLittleEndian<quint16> (data);}
  quint32 u32 (const uchar* data) {return qFromLittleEndian<quint32> (data);}
  QRgb rgb565 (quint16 color)
  {
    const int r ((color >> 11) & 31), g ((color >> 5) & 63), b (color & 31);
    return qRgba ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2), 255);
  }
  QRgb blend (QRgb a, QRgb b, int wa, int wb, int divisor)
  {return qRgba ((qRed (a) * wa + qRed (b) * wb) / divisor, (qGreen (a) * wa + qGreen (b) * wb) / divisor, (qBlue (a) * wa + qBlue (b) * wb) / divisor, 255);}
  size_t archiveRead (void* opaque, mz_uint64 offset, void* buffer, size_t count)
  {
    auto* file (static_cast<QFile*> (opaque));
    if (offset > static_cast<mz_uint64> (std::numeric_limits<qint64>::max ()) || count > static_cast<size_t> (std::numeric_limits<qint64>::max ()) || !file->seek (static_cast<qint64> (offset))) return 0;
    const auto read (file->read (static_cast<char*> (buffer), static_cast<qint64> (count)));
    return read < 0 ? 0 : static_cast<size_t> (read);
  }
}

QImage camo_preview::decodeIwi (const QByteArray& bytes)
{
  if (bytes.size () < 32 || !bytes.startsWith ("IWi\x08")) return {};
  const auto* header (reinterpret_cast<const uchar*> (bytes.constData ()));
  const int width (u16 (header + 10)), height (u16 (header + 12)), depth (u16 (header + 14)), format (header[8]);
  if (width < 1 || height < 1 || width > 2048 || height > 2048 || depth != 1 || (u32 (header + 4) & (0x30000 | 0x7000000)) != 0) return {};
  const bool compressed (format == 11 || format == 12 || format == 13);
  if (!compressed && format != 1 && format != 2 && format != 3 && format != 4 && format != 5) return {};
  const int blockBytes (format == 11 ? 8 : 16);
  const int channels (format == 1 ? 4 : format == 2 ? 3 : format == 3 ? 2 : 1);
  const qsizetype size (compressed ? ((width + 3) / 4) * ((height + 3) / 4) * blockBytes : width * height * channels);
  if (bytes.size () < 32 + size) return {};
  // IWI stores mipmaps smallest first. The full-size level is the final one.
  const auto* pixels (reinterpret_cast<const uchar*> (bytes.constData () + bytes.size () - size));
  QImage image (width, height, QImage::Format_ARGB32);
  if (image.isNull ()) return {};
  if (!compressed)
  {
    for (int y (0); y < height; ++y) for (int x (0); x < width; ++x)
    {
      const auto* p (pixels + (y * width + x) * channels);
      const QRgb color (format == 1 ? qRgba (p[2], p[1], p[0], p[3]) : format == 2 ? qRgba (p[2], p[1], p[0], 255) :
        format == 3 ? qRgba (p[0], p[0], p[0], p[1]) : format == 4 ? qRgba (p[0], p[0], p[0], 255) : qRgba (255, 255, 255, p[0]));
      image.setPixel (x, y, color);
    }
    return image;
  }
  for (int by (0); by < (height + 3) / 4; ++by) for (int bx (0); bx < (width + 3) / 4; ++bx)
  {
    const auto* block (pixels + (by * ((width + 3) / 4) + bx) * blockBytes);
    const auto* colors (block + (format == 11 ? 0 : 8));
    const quint16 c0 (u16 (colors)), c1 (u16 (colors + 2));
    std::array<QRgb, 4> table {rgb565 (c0), rgb565 (c1), 0, 0};
    if (format != 11 || c0 > c1)
    {table[2] = blend (table[0], table[1], 2, 1, 3); table[3] = blend (table[0], table[1], 1, 2, 3);}
    else {table[2] = blend (table[0], table[1], 1, 1, 2); table[3] = qRgba (0, 0, 0, 0);}
    const quint32 indices (u32 (colors + 4));
    std::array<int, 8> alpha {block[0], block[1], 0, 0, 0, 0, 0, 0};
    quint64 alphaIndices (0);
    if (format == 13)
    {
      if (alpha[0] > alpha[1]) for (int i (1); i <= 6; ++i) alpha[i + 1] = ((7 - i) * alpha[0] + i * alpha[1]) / 7;
      else {for (int i (1); i <= 4; ++i) alpha[i + 1] = ((5 - i) * alpha[0] + i * alpha[1]) / 5; alpha[6] = 0; alpha[7] = 255;}
      for (int i (0); i < 6; ++i) alphaIndices |= quint64 (block[i + 2]) << (8 * i);
    }
    for (int i (0); i < 16; ++i)
    {
      const int x (bx * 4 + i % 4), y (by * 4 + i / 4);
      if (x >= width || y >= height) continue;
      const auto color (table[(indices >> (2 * i)) & 3]);
      const int a (format == 12 ? ((block[i / 2] >> ((i % 2) * 4)) & 15) * 17 : format == 13 ? alpha[(alphaIndices >> (3 * i)) & 7] : qAlpha (color));
      image.setPixel (x, y, qRgba (qRed (color), qGreen (color), qBlue (color), a));
    }
  }
  return image;
}

QString camo_preview::dataUrl (const QImage& image)
{
  if (image.isNull ()) return {};
  QByteArray png; QBuffer buffer (&png); buffer.open (QIODevice::WriteOnly);
  if (!image.scaled (320, 160, Qt::KeepAspectRatio, Qt::SmoothTransformation).save (&buffer, "PNG")) return {};
  return "data:image/png;base64," + QString::fromLatin1 (png.toBase64 ());
}

QVariantList camo_preview::originals (const QString& game)
{
  const QStringList slots {"desert", "woodland", "digital", "red_urban", "blue_tiger", "red_tiger", "arctic", "orange_fall"};
  const QStringList names {"Desert", "Woodland", "Digital", "Urban", "Blue Tiger", "Red Tiger", "Arctic", "Fall"};
  QMap<QString, QString> found;
  const QFileInfo main (QDir (game).filePath ("main"));
  if (main.isDir () && !main.isSymLink () && !main.isJunction ())
  {
    const auto archives (QDir (main.filePath ()).entryInfoList ({"*.iwd"}, QDir::Files | QDir::NoSymLinks, QDir::Name | QDir::Reversed));
    for (const auto& archive: archives)
    {
      if (found.size () == 8) break;
      QFile file (archive.filePath ());
      if (!file.open (QIODevice::ReadOnly)) continue;
      mz_zip_archive zip {}; zip.m_pRead = archiveRead; zip.m_pIO_opaque = &file;
      if (!mz_zip_reader_init (&zip, file.size (), 0)) continue;
      for (const auto& slot: slots)
      {
        if (found.contains (slot)) continue;
        const auto path (QString ("images/weapon_camo_menu_") + slot + ".iwi");
        const int index (mz_zip_reader_locate_file (&zip, path.toUtf8 ().constData (), nullptr, 0));
        mz_zip_archive_file_stat stat {};
        if (index < 0 || !mz_zip_reader_file_stat (&zip, index, &stat) || stat.m_uncomp_size < 32 || stat.m_uncomp_size > 8 * 1024 * 1024) continue;
        QByteArray bytes (stat.m_uncomp_size, '\0');
        if (!mz_zip_reader_extract_to_mem (&zip, index, bytes.data (), bytes.size (), 0)) continue;
        const QString image (dataUrl (decodeIwi (bytes)));
        if (!image.isEmpty ()) found[slot] = image;
      }
      mz_zip_reader_end (&zip);
    }
  }
  QVariantList result;
  for (int i (0); i < 8; ++i) result.append (QVariantMap {{"slot", slots[i]}, {"name", names[i]}, {"thumbnailUrl", found.value (slots[i])}});
  return result;
}

QRgb camo_preview::maskedCamo (QRgb base, QRgb detail)
{
  // MW2 lp_fog_r0c0d0n0s0_sm3: base.rgb + (detail.rgb - 0.5) * base.a.
  // Verified against the original pixel shader's texld/add/mad instructions.
  // This is an additive detail layer, not a multiplicative colour tint.
  const float coverage (qAlpha (base) / 255.0f);
  auto channel = [coverage] (int b, int d)
  {return std::clamp (qRound (b + (d - 127.5f) * coverage), 0, 255);};
  return qRgb (channel (qRed (base), qRed (detail)), channel (qGreen (base), qGreen (detail)), channel (qBlue (base), qBlue (detail)));
}
