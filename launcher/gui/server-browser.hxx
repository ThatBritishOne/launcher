// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QDateTime>
#include <QStringList>
#include <QVariantList>
#include <QUrl>

class ServerBrowser: public QObject
{
  Q_OBJECT
  Q_PROPERTY(QVariantList servers READ servers NOTIFY changed)
  Q_PROPERTY(QStringList modes READ modes NOTIFY changed)
  Q_PROPERTY(int total READ total NOTIFY changed)
  Q_PROPERTY(int players READ players NOTIFY changed)
  Q_PROPERTY(bool loading READ loading NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(QString updated READ updated NOTIFY changed)
  Q_PROPERTY(int sortColumn READ sortColumn NOTIFY changed)
  Q_PROPERTY(bool sortDescending READ sortDescending NOTIFY changed)
public:
  explicit ServerBrowser (QObject* parent = nullptr,
    QUrl endpoint = QUrl ("https://master.iw4x.io/v1/servers/iw4x?protocol=153"));
  QVariantList servers () const {return visible_;}
  QStringList modes () const {return modes_;}
  int total () const {return all_.size ();}
  int players () const {return players_;}
  bool loading () const {return loading_;}
  QString error () const {return error_;}
  QString updated () const {return updated_;}
  Q_INVOKABLE void refresh ();
  int sortColumn () const {return order_;}
  bool sortDescending () const {return descending_;}
  Q_INVOKABLE void filter (QString query, QString mode, bool occupied);
  Q_INVOKABLE void sort (int column);
  Q_INVOKABLE void join (const QString& address);
  Q_INVOKABLE void copyAddress (const QString& address);
Q_SIGNALS:
  void changed ();
  void joinRequested (QString address);
private:
  void rebuild ();
  bool known (const QString&) const;
  QNetworkAccessManager network_;
  QUrl endpoint_;
  QVariantList all_, visible_;
  QStringList modes_;
  QString error_, updated_, query_, mode_;
  int players_ {0}, order_ {0};
  bool loading_ {false}, occupied_ {false};
  bool descending_ {true};
};
