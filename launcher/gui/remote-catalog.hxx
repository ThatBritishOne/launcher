// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonArray>
#include <QDateTime>
#include <QTemporaryDir>
#include <functional>
#include <memory>

// A data-only HTTPS catalogue. QObject supplies lifetime-scoped connections;
// the controller exposes its state to QML without a second settings store.
class RemoteCatalog: public QObject
{
public:
  explicit RemoteCatalog (QString cache_directory);
  ~RemoteCatalog ();
  void configure (QString url);
  void refresh (bool force = false);
  void cancel () {if (downloading_ && reply_) reply_->abort ();}
  void download (const QString& id, std::function<void(QString directory, QString error)>);
  QString url () const {return url_;}
  QString status () const {return status_;}
  bool loading () const {return loading_;}
  bool downloading () const {return downloading_;}
  QJsonArray items () const {return items_;}
  std::function<void()> changed;
private:
  void fetch (QUrl, qint64 limit, std::function<void(QByteArray, QString)>);
  void nextFile ();
  void finishDownload (QString error);
  QString cacheFile () const;
  void notify ();
  QNetworkAccessManager network_;
  QNetworkReply* reply_ {nullptr};
  QByteArray response_;
  QString fetch_error_, cache_directory_, url_, status_;
  QJsonArray items_, files_;
  QDateTime last_refresh_;
  bool loading_ {false}, downloading_ {false}, cached_ {false};
  qsizetype file_index_ {0};
  qint64 downloaded_ {0};
  std::unique_ptr<QTemporaryDir> payload_;
  std::function<void(QString, QString)> completed_;
};
