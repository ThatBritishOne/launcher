// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui-update.hxx"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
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
    Reply (const QNetworkRequest& request, QByteArray data, bool exists, QObject* parent, bool limited = false)
        : QNetworkReply (parent), data_ (std::move (data))
    {
      setRequest (request); setUrl (request.url ()); setOperation (QNetworkAccessManager::GetOperation);
      setAttribute (QNetworkRequest::HttpStatusCodeAttribute, exists ? 200 : 404);
      if (!exists) setError (ContentNotFoundError, "Missing fixture");
      if (limited) {
        setAttribute (QNetworkRequest::HttpStatusCodeAttribute, 403);
        setRawHeader ("X-RateLimit-Remaining", "0");
        setRawHeader ("X-RateLimit-Reset", QByteArray::number (QDateTime::currentSecsSinceEpoch () + 600));
        setError (ContentAccessDenied, "Forbidden");
      }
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
    bool limited = false;
    QMap<QString, QByteArray> responses;
    QStringList requests;
    QNetworkReply* createRequest (Operation, const QNetworkRequest& request, QIODevice*) override
    {
      const auto url (request.url ().toString ()); requests << url;
      return new Reply (request, responses.value (url), responses.contains (url), this, limited);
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
    QTemporaryDir directory; require (directory.isValid (), "cannot create update fixture directory");
    const QString metadata (directory.filePath ("gui-release.json"));
    write (metadata, "{\"repository\":\"ThatBritishOne/launcher\",\"version\":\"0.1.0\"}");
#ifdef _WIN32
    const QString name ("IW4x-Launcher-windows-x64-setup.exe");
#else
    const QString name ("IW4x-Launcher-x86_64.AppImage");
    const auto previousImage (qgetenv ("APPIMAGE")), previousDirectory (qgetenv ("APPDIR"));
    const QString current (directory.filePath ("Current.AppImage")); write (current, "old-version");
    qputenv ("APPDIR", app.applicationDirPath ().toUtf8 ()); qputenv ("APPIMAGE", current.toUtf8 ());
#endif
    const QByteArray payload ("correct-package");
    const QString url ("https://github.com/ThatBritishOne/launcher/releases/download/gui-v0.2.0/" + name);
    const auto hash (QCryptographicHash::hash (payload, QCryptographicHash::Sha256).toHex ());
    Transport network;
    const QJsonArray assets {QJsonObject {{"name", name}, {"size", payload.size ()}, {"browser_download_url", url}},
      QJsonObject {{"name", name + ".sha256"}, {"size", 100}, {"browser_download_url", url + ".sha256"}}};
    network.responses["https://api.github.com/repos/ThatBritishOne/launcher/releases?per_page=100"] = QJsonDocument (QJsonArray {
      QJsonObject {{"tag_name", "gui-v0.2.0"}, {"assets", assets}, {"draft", false}, {"prerelease", false}}}).toJson ();
    network.responses[url + ".sha256"] = hash + "  " + name.toUtf8 () + '\n';
    network.responses[url] = "damaged-package";
    GuiUpdate updater (nullptr, &network, metadata);
    require (updater.version () == "0.1.0", "packaged GUI version was not read");
    updater.check ();
    require (updater.busy () && !updater.installing (), "background release discovery blocks game operations");
    require (wait ([&] {return !updater.busy ();}) && updater.available (), "release discovery failed");
    int gates (0); updater.canInstall = [&] {return ++gates == 1;};
    updater.install ();
    require (updater.installing (), "installer download did not reserve the launcher");
    require (wait ([&] {return !updater.busy ();}) && !updater.installing () && gates == 1 && updater.status ().contains ("verification failed"), "corrupt package reached the activation step");
    network.responses[url] = payload; gates = 0;
    updater.install ();
    require (wait ([&] {return !updater.busy ();}) && gates == 2 && updater.status ().contains ("Finish the game operation"), "verified download bypassed the final operation guard");
    network.responses[url] = payload.left (5); gates = 0; updater.install ();
    require (wait ([&] {return !updater.busy ();}) && gates == 1 && updater.status ().contains ("verification failed"), "truncated package reached the activation step");
    updater.check (); require (updater.busy (), "cancel fixture was not started"); updater.cancel ();
    require (wait ([&] {return !updater.busy ();}) && !updater.installing (), "update cancellation kept the GUI locked");
    network.limited = true;
    GuiUpdate limited (nullptr, &network, metadata); limited.check ();
    require (wait ([&] {return !limited.busy ();}) && limited.status ().contains ("limit has been reached"), "rate limit response did not show a clear retry message");
    const auto requestCount (network.requests.size ()); limited.check ();
    require (network.requests.size () == requestCount && !limited.busy (), "rate limit cooldown sent another request");
    network.limited = false;
    write (metadata, "{\"repository\":\"iw4x/launcher\",\"version\":\"1.1.9\"}");
    GuiUpdate wrong (nullptr, &network, metadata); const auto before (network.requests.size ()); wrong.check ();
    require (wrong.version ().isEmpty () && network.requests.size () == before, "CLI metadata triggered GUI update traffic");
#ifndef _WIN32
    QFile old (current); require (old.open (QIODevice::ReadOnly) && old.readAll () == "old-version", "failed update changed the current AppImage");
    if (previousImage.isNull ()) qunsetenv ("APPIMAGE"); else qputenv ("APPIMAGE", previousImage);
    if (previousDirectory.isNull ()) qunsetenv ("APPDIR"); else qputenv ("APPDIR", previousDirectory);
#endif
    std::cout << "GUI update network, checksum, truncation, cancellation and activation guards passed\n";
    return 0;
  }
  catch (const std::exception& e) {std::cerr << e.what () << '\n'; return 1;}
}
