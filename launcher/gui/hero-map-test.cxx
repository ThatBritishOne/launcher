// SPDX-License-Identifier: GPL-3.0-or-later
#include "hero-map.hxx"
#include <QTemporaryDir>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QTimer>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace
{
  void require (bool value, const char* message) {if (!value) throw std::runtime_error (message);}
  class Reply: public QNetworkReply
  {
    QByteArray data_; qint64 offset_ = 0;
  public:
    Reply (const QNetworkRequest& request, QByteArray data, bool exists, QObject* parent)
        : QNetworkReply (parent), data_ (std::move (data))
    {
      setRequest (request); setUrl (request.url ()); setOperation (QNetworkAccessManager::GetOperation);
      setAttribute (QNetworkRequest::HttpStatusCodeAttribute, exists ? 200 : 404);
      if (!exists) setError (ContentNotFoundError, "Missing fixture");
      open (QIODevice::ReadOnly | QIODevice::Unbuffered);
      QTimer::singleShot (0, this, [this] {if (!isFinished ()) {Q_EMIT readyRead (); if (!isFinished ()) {setFinished (true); Q_EMIT finished ();}}});
    }
    void abort () override {if (!isFinished ()) {setError (OperationCanceledError, "Cancelled fixture"); setFinished (true); Q_EMIT finished ();}}
    bool isSequential () const override {return true;}
    qint64 bytesAvailable () const override {return data_.size () - offset_ + QNetworkReply::bytesAvailable ();}
    qint64 readData (char* output, qint64 size) override
    {const auto count (std::min (size, qint64 (data_.size () - offset_))); if (!count) return -1; std::memcpy (output, data_.constData () + offset_, count); offset_ += count; return count;}
  };
  class Transport: public QNetworkAccessManager
  {
  public:
    QMap<QString, QByteArray> responses;
    QStringList requests;
    QNetworkReply* createRequest (Operation, const QNetworkRequest& request, QIODevice*) override
    {
      const auto url (request.url ().toString ()); requests << url;
      return new Reply (request, responses.value (url), responses.contains (url), this);
    }
  };
  bool wait (const std::function<bool ()>& done)
  {QElapsedTimer timer; timer.start (); while (!done () && timer.elapsed () < 5000) {QCoreApplication::processEvents (); QThread::msleep (1);} return done ();}
  void write (const QString& path, const QByteArray& data)
  {QFile file (path); require (file.open (QIODevice::WriteOnly) && file.write (data) == data.size (), "cannot create fixture");}
}
int main (int argc, char** argv)
{
  QCoreApplication app (argc, argv);
  try
  {
    QTemporaryDir directory; require (directory.isValid (), "cannot create background fixture");
    Transport network;
    const QByteArray payload ("expected-resource-pack");
    const QString hash (QString::fromLatin1 (QCryptographicHash::hash (payload, QCryptographicHash::Sha256).toHex ()));
    const QString asset ("IW4x-backgrounds-windows.rcc");
    const QString url ("https://github.com/ThatBritishOne/launcher/releases/download/gui-v0.2.0/" + asset);
    const QString cache (directory.filePath ("cache"));
    write (directory.filePath ("background-pack.json"), QJsonDocument (QJsonObject {
      {"version", "0.2.0"}, {"asset", asset}, {"sha256", hash}, {"size", payload.size ()}
    }).toJson ());
    HeroMap maps (nullptr, &network, directory.path (), cache);
    require (maps.downloadAvailable () && !maps.packInstalled () && network.requests.isEmpty (), "startup downloaded optional assets");
    network.responses[url] = QByteArray (payload.size (), 'x');
    maps.downloadPack ();
    require (wait ([&] {return !maps.downloading ();}) && !maps.packInstalled () &&
      !QFile::exists (cache + "/" + hash + ".rcc"), "corrupt resource pack was cached");
    network.responses[url] = payload.left (3);
    maps.downloadPack ();
    require (wait ([&] {return !maps.downloading ();}) && !QFile::exists (cache + "/" + hash + ".rcc"), "truncated resource pack was cached");
    maps.downloadPack (); maps.cancelDownload ();
    require (wait ([&] {return !maps.downloading ();}) && maps.packStatus ().contains ("cancelled"), "background cancellation failed");
    write (directory.filePath ("background-pack.json"), QJsonDocument (QJsonObject {
      {"version", "0.2.0-test.1"}, {"asset", asset}, {"sha256", hash}, {"size", payload.size ()}
    }).toJson ());
    HeroMap testing (nullptr, &network, directory.path (), cache);
    require (testing.downloadAvailable (), "test release background downloads were disabled");
    write (directory.filePath ("background-pack.json"), "{}");
    HeroMap development (nullptr, &network, directory.path (), cache);
    const auto requests (network.requests.size ()); development.downloadPack ();
    require (!development.downloadAvailable () && network.requests.size () == requests, "development build requested an unpublished asset");
    std::cout << "Optional background download checks passed\n";
    return 0;
  }
  catch (const std::exception& error) {std::cerr << error.what () << '\n'; return 1;}
}
