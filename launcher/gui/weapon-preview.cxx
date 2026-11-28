// SPDX-License-Identifier: GPL-3.0-or-later
#include "weapon-preview.hxx"
#include "camo-preview.hxx"
#include <QBuffer>
#include <QVector3D>
#include <algorithm>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace
{
  void require (bool valid) {if (!valid) throw std::runtime_error ("The bundled UMP45 model could not be read.");}
  quint32 word (const QByteArray& b, qsizetype p)
  {require (p >= 0 && p + 4 <= b.size ()); return qFromLittleEndian<quint32> (b.constData () + p);}
}

WeaponPreview::WeaponPreview () = default;

void WeaponPreview::configure (const QString&)
{opened_ = false; Q_EMIT changed ();}

void WeaponPreview::setCamo (const QByteArray& bytes)
{camo_ = camo_preview::decodeIwi (bytes); if (ready ()) refreshTexture ();}

void WeaponPreview::open ()
{
  opened_ = true;
  if (!ready ())
  {
    QFile texture (":/weapon/ump45-base.iwi");
    if (texture.open (QIODevice::ReadOnly)) base_ = camo_preview::decodeIwi (texture.readAll ());
    if (base_.isNull ()) message_ = tr ("The bundled UMP45 texture could not be loaded.");
    else load (":/weapon/ump45.glb");
  }
  Q_EMIT changed ();
}

void WeaponPreview::close () {opened_ = false; Q_EMIT changed ();}

void WeaponPreview::load (const QString& path)
{
  try
  {
    QFile file (path); require (file.open (QIODevice::ReadOnly) && file.size () < 16 * 1024 * 1024);
    const QByteArray bytes (file.readAll ());
    require (word (bytes, 0) == 0x46546c67 && word (bytes, 4) == 2 && word (bytes, 8) == bytes.size () && word (bytes, 16) == 0x4e4f534a);
    const auto jsonSize (word (bytes, 12)); require (jsonSize < bytes.size () - 28);
    const auto document (QJsonDocument::fromJson (bytes.mid (20, jsonSize))); require (document.isObject ());
    const auto root (document.object ()); const auto accessors (root["accessors"].toArray ()), views (root["bufferViews"].toArray ());
    const qsizetype start (28 + jsonSize); require (word (bytes, 24 + jsonSize) == 0x004e4942);
    const auto binarySize (word (bytes, 20 + jsonSize)); require (start + binarySize == bytes.size ());
    auto accessor = [&] (int index, int component, const QString& type, int width) -> QByteArray
    {
      require (index >= 0 && index < accessors.size ()); const auto a (accessors[index].toObject ());
      require (a["componentType"].toInt () == component && a["type"].toString () == type && !a.contains ("sparse"));
      const int vi (a["bufferView"].toInt (-1)), count (a["count"].toInt ()); require (vi >= 0 && vi < views.size () && count > 0 && count <= 200000);
      const auto v (views[vi].toObject ()); const qsizetype offset (v["byteOffset"].toInteger (0) + a["byteOffset"].toInteger (0));
      const int stride (v["byteStride"].toInt (width));
      require (v["buffer"].toInt () == 0 && stride >= width && stride <= 256 && offset >= 0 && offset + qint64 (count - 1) * stride + width <= binarySize);
      require (a["byteOffset"].toInteger (0) >= 0 && a["byteOffset"].toInteger (0) + qint64 (count - 1) * stride + width <= v["byteLength"].toInteger ());
      QByteArray packed (count * width, Qt::Uninitialized);
      for (int i (0); i < count; ++i) std::memcpy (packed.data () + i * width, bytes.constData () + start + offset + i * stride, width);
      return packed;
    };
    const auto materials (root["materials"].toArray ());
    QByteArray vertices;
    QVector3D low (1e9, 1e9, 1e9), high (-1e9, -1e9, -1e9);
    for (const auto& m: root["meshes"].toArray ()) for (const auto& p: m.toObject ()["primitives"].toArray ())
    {
      const auto primitive (p.toObject ()); const int mi (primitive["material"].toInt (-1));
      require (mi >= 0 && mi < materials.size ());
      if (materials[mi].toObject ()["name"] != "mc/mtl_weapon_ump45_desert") continue; // Exclude hidden attachment meshes.
      require (primitive["mode"].toInt (4) == 4);
      const auto attributes (primitive["attributes"].toObject ());
      const auto positions (accessor (attributes["POSITION"].toInt (-1), 5126, "VEC3", 12));
      const auto normals (accessor (attributes["NORMAL"].toInt (-1), 5126, "VEC3", 12));
      const auto uv (accessor (attributes["TEXCOORD_0"].toInt (-1), 5126, "VEC2", 8));
      require (normals.size () == positions.size () && uv.size () / 8 == positions.size () / 12);
      const int ii (primitive["indices"].toInt (-1)); require (ii >= 0 && ii < accessors.size ());
      const int component (accessors[ii].toObject ()["componentType"].toInt ()), width (component == 5123 ? 2 : 4);
      require (component == 5123 || component == 5125);
      const auto indices (accessor (ii, component, "SCALAR", width)); require (indices.size () % (3 * width) == 0);
      for (qsizetype n (0); n < indices.size (); n += width)
      {
        const quint32 i (width == 2 ? qFromLittleEndian<quint16> (indices.constData () + n) : word (indices, n));
        require (i < positions.size () / 12 && vertices.size () < 32 * 1000000);
        float v[8];
        std::memcpy (v, positions.constData () + i * 12, 12);
        std::memcpy (v + 3, normals.constData () + i * 12, 12);
        std::memcpy (v + 6, uv.constData () + i * 8, 8);
        for (float x: v) require (std::isfinite (x) && std::abs (x) < 100000);
        for (int axis (0); axis < 3; ++axis) {low[axis] = std::min (low[axis], v[axis]); high[axis] = std::max (high[axis], v[axis]);}
        vertices.append (reinterpret_cast<const char*> (v), sizeof v);
      }
    }
    require (!vertices.isEmpty ());
    // Positions are already in bind-pose model space in OAT's GLB export.
    const auto center ((low + high) / 2); const float size ((high - low).length ()); require (size > 0);
    for (qsizetype i (0); i < vertices.size (); i += 32)
    {
      float v[8]; std::memcpy (v, vertices.constData () + i, 32);
      for (int axis (0); axis < 3; ++axis) v[axis] = (v[axis] - center[axis]) * 100 / size;
      std::memcpy (vertices.data () + i, v, 32);
    }
    auto geometry (std::make_unique<QQuick3DGeometry> ());
    geometry->setStride (32); geometry->setVertexData (vertices);
    geometry->setPrimitiveType (QQuick3DGeometry::PrimitiveType::Triangles);
    geometry->setBounds ((low - center) * 100 / size, (high - center) * 100 / size);
    using A = QQuick3DGeometry::Attribute;
    geometry->addAttribute (A::PositionSemantic, 0, A::F32Type);
    geometry->addAttribute (A::NormalSemantic, 12, A::F32Type);
    geometry->addAttribute (A::TexCoord0Semantic, 24, A::F32Type);
    geometry_ = std::move (geometry);
    message_ = tr ("Original MW2 UMP45 mesh and UVs - preview lighting differs from the game");
    refreshTexture ();
  }
  catch (const std::exception& e) {message_ = QString::fromUtf8 (e.what ()); geometry_.reset ();}
}

void WeaponPreview::refreshTexture ()
{
  if (base_.isNull ()) return;
  QImage result (base_.size (), QImage::Format_RGB32);
  for (int y (0); y < result.height (); ++y) for (int x (0); x < result.width (); ++x)
  {
    const auto base (base_.pixelColor (x, y));
    const auto detail (camo_.isNull () ? QColor (128, 128, 128) : camo_.pixelColor (
      int (x * 2.4 * camo_.width () / result.width ()) % camo_.width (), int (y * 2.4 * camo_.height () / result.height ()) % camo_.height ()));
    result.setPixel (x, y, camo_preview::maskedCamo (base.rgba (), detail.rgba ()));
  }
  const auto rgba (result.convertToFormat (QImage::Format_RGBA8888));
  // Rebind the Texture to a fresh data object. Mutating the same external
  // TextureData object can leave this separate window's GPU texture cached.
  auto* previous (texture_data_.release ());
  texture_data_ = std::make_unique<QQuick3DTextureData> ();
  texture_data_->setSize (rgba.size ());
  texture_data_->setFormat (QQuick3DTextureData::RGBA8);
  texture_data_->setHasTransparency (false);
  texture_data_->setTextureData (QByteArray (reinterpret_cast<const char*> (rgba.constBits ()), rgba.sizeInBytes ()));
  QByteArray png; QBuffer buffer (&png); buffer.open (QIODevice::WriteOnly); result.save (&buffer, "PNG");
  texture_ = "data:image/png;base64," + QString::fromLatin1 (png.toBase64 ()); Q_EMIT changed ();
  if (previous) previous->deleteLater ();
}
