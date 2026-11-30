// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QVariantList>
#include <QtQuick3D/QQuick3DGeometry>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QCryptographicHash>
#include <memory>
#include <vector>

// Decode the website's immutable, quantized mesh bundle for native Qt rendering.
// The optional resource pack is downloaded only at the user's request.
class HeroMap: public QObject
{
  Q_OBJECT
  Q_PROPERTY(QVariantList surfaces READ surfaces NOTIFY loaded)
  Q_PROPERTY(QString mapId READ mapId WRITE setMapId NOTIFY mapChanged)
  Q_PROPERTY(QString assetBase READ assetBase NOTIFY mapChanged)
  Q_PROPERTY(QString fallbackSource READ fallbackSource NOTIFY mapChanged)
  Q_PROPERTY(QVariantMap shot READ shot NOTIFY loaded)
  Q_PROPERTY(bool ready READ ready NOTIFY loaded)
  Q_PROPERTY(bool packInstalled READ packInstalled NOTIFY packChanged)
  Q_PROPERTY(bool downloading READ downloading NOTIFY packChanged)
  Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY packChanged)
  Q_PROPERTY(QString packStatus READ packStatus NOTIFY packChanged)
  Q_PROPERTY(bool downloadAvailable READ downloadAvailable CONSTANT)
public:
  explicit HeroMap (QObject* parent = nullptr, QNetworkAccessManager* transport = nullptr,
                    QString assetDirectory = {}, QString cacheDirectory = {});
  bool downloadAvailable () const {return !pack_url_.isEmpty ();}
  bool packInstalled () const {return pack_installed_;}
  bool downloading () const {return reply_ != nullptr;}
  double downloadProgress () const {return progress_;}
  QString packStatus () const {return status_;}
  Q_INVOKABLE void downloadPack ();
  Q_INVOKABLE void cancelDownload ();
  QString mapId () const {return map_id_;}
  void setMapId (const QString&);
  QString assetBase () const {return "qrc:/hero/maps/" + map_id_;}
  QString fallbackSource () const;
  QVariantMap shot () const {return shot_;}
  QVariantList surfaces () const {return surfaces_;}
  bool ready () const {return !surfaces_.isEmpty ();}
  Q_INVOKABLE bool load ();
Q_SIGNALS:
  void loaded ();
  void mapChanged ();
  void packChanged ();
private:
  QNetworkAccessManager network_;
  QNetworkAccessManager* transport_;
  QNetworkReply* reply_ {nullptr};
  std::unique_ptr<QSaveFile> output_;
  QCryptographicHash hash_ {QCryptographicHash::Sha256};
  QString pack_url_, pack_hash_, pack_path_, status_;
  qint64 pack_size_ {0}, received_ {0};
  double progress_ {0};
  bool pack_installed_ {false}, cancelled_ {false};
  QString map_id_ {"mp_highrise"};
  QVariantMap shot_;
  QVariantList surfaces_;
  std::vector<std::unique_ptr<QQuick3DGeometry>> geometry_;
};
