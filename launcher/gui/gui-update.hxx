// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QCryptographicHash>
#include <QJsonObject>
#include <QDateTime>
#include <functional>
#include <memory>

class GuiUpdate: public QObject
{
  Q_OBJECT
  Q_PROPERTY(QString version READ version CONSTANT)
  Q_PROPERTY(QString status READ status NOTIFY changed)
  Q_PROPERTY(bool available READ available NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(bool installing READ installing NOTIFY changed)
  Q_PROPERTY(double progress READ progress NOTIFY changed)
public:
  explicit GuiUpdate (QObject* parent = nullptr, QNetworkAccessManager* transport = nullptr, QString releaseFile = {});
  ~GuiUpdate ();
  QString version () const {return version_;}
  QString status () const {return status_;}
  bool available () const {return !asset_.isEmpty ();}
  bool busy () const {return busy_;}
  bool installing () const {return installing_;}
  double progress () const {return progress_;}
  Q_INVOKABLE void check ();
  Q_INVOKABLE void install ();
  Q_INVOKABLE void cancel ();
  static bool newer (QString candidate, QString current);
  static QJsonObject findRelease (const QByteArray&, const QString& current, const QString& assetName);
  static QString checksum (const QByteArray&, const QString& name, const QString& githubDigest = {});
  static QString executable ();
  std::function<bool ()> canInstall;
Q_SIGNALS:
  void changed ();
private:
  void fail (QString);
  void request (QUrl, qint64 limit, std::function<void (QByteArray)>);
  void download ();
  void activate ();
  QNetworkAccessManager default_network_;
  QNetworkAccessManager* network_;
  QPointer<QNetworkReply> reply_;
  QString version_, status_, expected_hash_, download_path_;
  QJsonObject asset_;
  std::unique_ptr<QTemporaryDir> temporary_;
  std::unique_ptr<QSaveFile> file_;
  std::unique_ptr<QCryptographicHash> hash_;
  bool busy_ = false;
  bool installing_ = false;
  double progress_ = 0;
  QDateTime retry_after_;
};
