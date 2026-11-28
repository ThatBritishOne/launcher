// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QImage>
#include <QtQuick3D/QQuick3DGeometry>
#include <QtQuick3D/QQuick3DTextureData>
#include <memory>

// Standalone bundled preview; no installed game or exporter is required.
class WeaponPreview: public QObject
{
  Q_OBJECT
  Q_PROPERTY(bool opened READ opened NOTIFY changed)
  Q_PROPERTY(bool ready READ ready NOTIFY changed)
  Q_PROPERTY(QString message READ message NOTIFY changed)
  Q_PROPERTY(QQuick3DTextureData* textureData READ textureData NOTIFY changed)
  Q_PROPERTY(QQuick3DGeometry* geometry READ geometry NOTIFY changed)
public:
  WeaponPreview ();
  bool opened () const {return opened_;}
  bool ready () const {return geometry_ != nullptr;}
  QString message () const {return message_;}
  QString texture () const {return texture_;}
  QQuick3DTextureData* textureData () {return texture_data_.get ();}
  QQuick3DGeometry* geometry () const {return geometry_.get ();}
  void configure (const QString& game);
  void setCamo (const QByteArray&);
  Q_INVOKABLE void open ();
  Q_INVOKABLE void close ();
Q_SIGNALS:
  void changed ();
private:
  void load (const QString&);
  void refreshTexture ();
  QString message_, texture_;
  QImage base_, camo_;
  std::unique_ptr<QQuick3DTextureData> texture_data_;
  bool opened_ {false};
  std::unique_ptr<QQuick3DGeometry> geometry_;
};
