// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
// Bundle decoding follows iw4x/website www/hero/scene.js (see resources/HERO.md).
#include "hero-map.hxx"
#include "hero-catalog.hxx"
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QResource>
#include <QRegularExpression>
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

HeroMap::HeroMap (QObject* parent, QNetworkAccessManager* transport, QString assetDirectory, QString cacheDirectory)
    : QObject (parent), transport_ (transport ? transport : &network_)
{
  const QString directory (assetDirectory.isEmpty () ? QCoreApplication::applicationDirPath () : assetDirectory);
  pack_installed_ = QFile::exists (":/hero/maps/mp_highrise/scene.json") ||
    QResource::registerResource (directory + "/launcher-maps.rcc");
  QFile metadata (directory + "/background-pack.json");
  if (metadata.open (QIODevice::ReadOnly) && metadata.size () < 4096)
  {
    const auto manifest (QJsonDocument::fromJson (metadata.readAll ()).object ());
    pack_hash_ = manifest["sha256"].toString ();
    pack_size_ = manifest["size"].toInteger ();
    const QString version (manifest["version"].toString ());
    const QString asset (manifest["asset"].toString ());
    if (QRegularExpression ("^[0-9a-f]{64}$").match (pack_hash_).hasMatch () &&
        QRegularExpression ("^[0-9]+\\.[0-9]+\\.[0-9]+(?:-test\\.[0-9]+)?$").match (version).hasMatch () &&
        (asset == "IW4x-backgrounds-windows.rcc" || asset == "IW4x-backgrounds-linux.rcc") &&
        pack_size_ > 0 && pack_size_ <= 512LL * 1024 * 1024)
    {
      pack_url_ = "https://github.com/ThatBritishOne/launcher/releases/download/gui-v" + version + "/" + asset;
      pack_path_ = (cacheDirectory.isEmpty () ? QStandardPaths::writableLocation (QStandardPaths::AppLocalDataLocation) + "/backgrounds" : cacheDirectory) + "/" + pack_hash_ + ".rcc";
      QFile cached (pack_path_);
      if (!pack_installed_ && cached.open (QIODevice::ReadOnly) && cached.size () == pack_size_)
      {
        QCryptographicHash digest (QCryptographicHash::Sha256);
        if (digest.addData (&cached) && QString::fromLatin1 (digest.result ().toHex ()) == pack_hash_)
          pack_installed_ = QResource::registerResource (pack_path_);
      }
    }
  }
  status_ = pack_installed_ ? tr ("3D backgrounds installed. Available offline.") :
    pack_url_.isEmpty () ? tr ("Static background enabled. Optional 3D downloads are available in published releases.") :
    tr ("Optional 3D backgrounds: %1 MB. One download includes all maps.").arg ((pack_size_ + 1048575) / 1048576);
}

void HeroMap::downloadPack ()
{
  if (reply_ || pack_installed_ || pack_url_.isEmpty ()) return;
  if (!QDir ().mkpath (QFileInfo (pack_path_).absolutePath ()))
  {status_ = tr ("Cannot create the background download folder."); Q_EMIT packChanged (); return;}
  output_ = std::make_unique<QSaveFile> (pack_path_);
  if (!output_->open (QIODevice::WriteOnly))
  {status_ = tr ("Cannot save the background download."); output_.reset (); Q_EMIT packChanged (); return;}
  hash_.reset (); received_ = 0; progress_ = 0; cancelled_ = false;
  QNetworkRequest request {QUrl (pack_url_)};
  request.setTransferTimeout (60000);
  request.setAttribute (QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  reply_ = transport_->get (request);
  status_ = tr ("Downloading optional 3D backgrounds…"); Q_EMIT packChanged ();
  QObject::connect (reply_, &QNetworkReply::readyRead, this, [this]
  {
    const auto bytes (reply_->readAll ());
    received_ += bytes.size ();
    if (received_ > pack_size_ || output_->write (bytes) != bytes.size ()) {reply_->abort (); return;}
    hash_.addData (bytes);
    progress_ = double (received_) / pack_size_; Q_EMIT packChanged ();
  });
  QObject::connect (reply_, &QNetworkReply::finished, this, [this]
  {
    const bool verified (reply_->error () == QNetworkReply::NoError && received_ == pack_size_ &&
      QString::fromLatin1 (hash_.result ().toHex ()) == pack_hash_);
    const bool saved (verified && output_->commit ());
    if (!saved) output_->cancelWriting ();
    output_.reset (); reply_->deleteLater (); reply_ = nullptr;
    pack_installed_ = saved && QResource::registerResource (pack_path_);
    status_ = pack_installed_ ? tr ("3D backgrounds installed. Available offline.") :
      cancelled_ ? tr ("Download cancelled. Static background enabled.") :
      tr ("Background download failed or could not be verified. You can retry; the static background is still available.");
    if (pack_installed_) {load (); Q_EMIT mapChanged ();}
    Q_EMIT packChanged ();
  });
}

void HeroMap::cancelDownload ()
{
  if (reply_) {cancelled_ = true; reply_->abort ();}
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
  const QString staticMap ("artwork/maps/" + map_id_ + ".jpg");
  if (QFile::exists (":/" + staticMap)) return "qrc:/" + staticMap;
  return QFile::exists (":/hero/maps/" + map_id_ + "/fallback.jpg")
    ? assetBase () + "/fallback.jpg" : "qrc:/artwork/highrise-fallback.jpg";
}
