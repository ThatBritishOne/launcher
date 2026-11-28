// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QVariantList>
#include <QtQuick3D/QQuick3DGeometry>
#include <memory>
#include <vector>

// Decode the website's immutable, quantized mesh bundle for native Qt rendering.
// No network requests, game-file extraction or browser engine are involved.
class HeroMap: public QObject
{
  Q_OBJECT
  Q_PROPERTY(QVariantList surfaces READ surfaces NOTIFY loaded)
  Q_PROPERTY(QString mapId READ mapId WRITE setMapId NOTIFY mapChanged)
  Q_PROPERTY(QString assetBase READ assetBase NOTIFY mapChanged)
  Q_PROPERTY(QString fallbackSource READ fallbackSource NOTIFY mapChanged)
  Q_PROPERTY(QVariantMap shot READ shot NOTIFY loaded)
  Q_PROPERTY(bool ready READ ready NOTIFY loaded)
public:
  using QObject::QObject;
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
private:
  QString map_id_ {"mp_highrise"};
  QVariantMap shot_;
  QVariantList surfaces_;
  std::vector<std::unique_ptr<QQuick3DGeometry>> geometry_;
};
