// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
// Bundle decoding follows iw4x/website www/hero/scene.js (see resources/HERO.md).
#include "hero-map.hxx"
#include "hero-catalog.hxx"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVector3D>
#include <QtEndian>
#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace
{
  QByteArray read (const QString& name)
  {
    QFile file (name);
    if (!file.open (QIODevice::ReadOnly)) throw std::runtime_error ("Missing hero resource");
    return file.readAll ();
  }
  QVector3D vector (const QJsonArray& a)
  {return QVector3D (a[0].toDouble (), a[1].toDouble (), a[2].toDouble ());}
  const char* range (const QByteArray& bytes, qsizetype offset, qsizetype count)
  {
    if (offset < 0 || count < 0 || offset > bytes.size () || count > bytes.size () - offset)
      throw std::runtime_error ("Invalid hero geometry range");
    return bytes.constData () + offset;
  }
  float number (const char* data)
  {
    const quint32 bits (qFromLittleEndian<quint32> (data));
    float value;
    std::memcpy (&value, &bits, sizeof (value));
    return value;
  }
}

bool HeroMap::load ()
{
  if (ready ()) return true;
  try
  {
    const auto doc (QJsonDocument::fromJson (read (":/hero/maps/" + map_id_ + "/scene.json")));
    const auto manifest (doc.object ());
    const auto binary (read (":/hero/maps/" + map_id_ + "/scene.bin"));
    auto shot (QJsonDocument::fromJson (read (":/hero/maps/" + map_id_ + "/shot.json")).object ());
    shot["sun"] = manifest["sun"];
    shot_ = shot.toVariantMap ();
    const auto bounds (manifest["bounds"].toObject ());
    const auto minimum (vector (bounds["min"].toArray ()));
    const auto extent (vector (bounds["max"].toArray ()) - minimum);
    const auto groups (manifest["groups"].toArray ());
    if (groups.isEmpty () || groups.size () > 1000) throw std::runtime_error ("Invalid hero groups");
    for (const auto& entry: groups)
    {
      const auto group (entry.toObject ());
      const int count (group["count"].toInt ());
      const int triangles (group["tris"].toInt ());
      if (count < 1 || count > 1000000 || triangles < 1 || triangles > 2000000)
        throw std::runtime_error ("Invalid hero vertex count");
      const char* positions (range (binary, group["pos"].toInt (), count * 8));
      const char* normals (range (binary, group["nrm"].toInt (), count * 4));
      const char* uv (range (binary, group["uv"].toInt (), count * 8));
      const char* lm (group.contains ("lm") ? range (binary, group["lm"].toInt (), count * 4) : nullptr);
      QByteArray vertices (count * 10 * sizeof (float), Qt::Uninitialized);
      QVector3D lower (1e20f, 1e20f, 1e20f), upper (-1e20f, -1e20f, -1e20f);
      for (int i (0); i < count; ++i)
      {
        float vertex[10];
        for (int axis (0); axis < 3; ++axis)
        {
          vertex[axis] = minimum[axis] + qFromLittleEndian<quint16> (positions + i * 8 + axis * 2) / 65535.0f * extent[axis];
          vertex[axis + 3] = std::max (-1.0f, static_cast<qint8> (normals[i * 4 + axis]) / 127.0f);
          lower[axis] = std::min (lower[axis], vertex[axis]);
          upper[axis] = std::max (upper[axis], vertex[axis]);
        }
        vertex[6] = number (uv + i * 8); vertex[7] = number (uv + i * 8 + 4);
        vertex[8] = lm ? qFromLittleEndian<quint16> (lm + i * 4) / 65535.0f : 0;
        vertex[9] = lm ? qFromLittleEndian<quint16> (lm + i * 4 + 2) / 65535.0f : 0;
        std::memcpy (vertices.data () + i * sizeof (vertex), vertex, sizeof (vertex));
      }
      const bool short_index (group["idx16"].toBool ());
      const int index_bytes (triangles * 3 * (short_index ? 2 : 4));
      const char* index (range (binary, group["idx"].toInt (), index_bytes));
      auto geometry (std::make_unique<QQuick3DGeometry> ());
      geometry->setPrimitiveType (QQuick3DGeometry::PrimitiveType::Triangles);
      geometry->setStride (10 * sizeof (float));
      geometry->setVertexData (vertices);
      geometry->setIndexData (QByteArray (index, index_bytes));
      geometry->setBounds (lower, upper);
      using A = QQuick3DGeometry::Attribute;
      geometry->addAttribute (A::PositionSemantic, 0, A::F32Type);
      geometry->addAttribute (A::NormalSemantic, 12, A::F32Type);
      geometry->addAttribute (A::TexCoord0Semantic, 24, A::F32Type);
      geometry->addAttribute (A::TexCoord1Semantic, 32, A::F32Type);
      geometry->addAttribute (A::IndexSemantic, 0, short_index ? A::U16Type : A::U32Type);
      const QString kind (group["kind"].toString ());
      const QStringList kinds {"opaque", "cutout", "unlit", "multiply", "add", "blend", "cloud", "water"};
      const QString texture (group["tex"].toString ());
      const int lightmap (group["lmap"].toInt (-1));
      const auto tint (group["tint"].toArray ());
      surfaces_.append (QVariantMap {{"geometry", QVariant::fromValue (geometry.get ())},
        {"texture", texture.isEmpty () ? QString () : assetBase () + "/tex/" + texture + ".png"},
        {"lightmap", lightmap}, {"kind", std::max (0, static_cast<int> (kinds.indexOf (kind)))},
        {"tint", QVariant::fromValue (tint.size () == 3 ? vector (tint) : QVector3D (1, 1, 1))}});
      geometry_.push_back (std::move (geometry));
    }
    Q_EMIT loaded ();
    return true;
  }
  catch (const std::exception&)
  {
    surfaces_.clear (); geometry_.clear ();
    Q_EMIT loaded ();
    return false;
  }
}

void HeroMap::setMapId (const QString& value)
{
  if (value == map_id_ || !hero::ids ().contains (value)) return;
  surfaces_.clear (); shot_.clear (); Q_EMIT loaded ();
  // Release old geometry after the repeater has removed its models.
  for (auto& geometry: geometry_) geometry.release ()->deleteLater ();
  geometry_.clear (); map_id_ = value; Q_EMIT mapChanged ();
}
QString HeroMap::fallbackSource () const
{
  return QFile::exists (":/hero/maps/" + map_id_ + "/fallback.jpg")
    ? assetBase () + "/fallback.jpg" : "qrc:/artwork/highrise-fallback.jpg";
}
