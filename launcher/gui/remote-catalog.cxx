// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "remote-catalog.hxx"
#include "mod-catalog.hxx"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTimer>
#include <stdexcept>

RemoteCatalog::RemoteCatalog (QString directory): cache_directory_ (std::move (directory)) {}
RemoteCatalog::~RemoteCatalog ()
{
  if (reply_) {reply_->disconnect (this); reply_->abort ();}
}
void RemoteCatalog::notify () {if (changed) changed ();}
QString RemoteCatalog::cacheFile () const
{
  return cache_directory_ + '/' + QString::fromLatin1 (
    QCryptographicHash::hash (url_.toUtf8 (), QCryptographicHash::Sha256).toHex ()) + ".json";
}
void RemoteCatalog::configure (QString text)
{
  if (loading_ || downloading_) throw std::runtime_error ("Wait for the catalogue operation to finish first.");
  text = text.trimmed ();
  const QUrl url (text);
  if (!text.isEmpty () && (!url.isValid () || url.host ().isEmpty () || !url.userInfo ().isEmpty () || url.hasFragment () ||
      !(url.scheme () == "https" || (url.scheme () == "http" && (url.host () == "127.0.0.1" || url.host () == "::1")))))
    throw std::runtime_error ("Use the raw HTTPS URL of your catalogue JSON file.");
  url_ = text; items_ = {}; cached_ = false; last_refresh_ = {};
  status_ = "No catalogue source configured. Add a repository URL in Settings.";
  if (!url_.isEmpty ())
  {
    status_ = "Ready to refresh catalogue.";
    QFile cache (cacheFile ());
    if (cache.open (QIODevice::ReadOnly) && cache.size () <= 1024 * 1024)
    {
      try {items_ = mod_catalog::parseRemote (cache.readAll (), url); cached_ = true; status_ = "Showing saved catalogue.";}
      catch (const std::exception&) {status_ = "Saved catalogue could not be read. Refresh to try again.";}
    }
  }
  notify ();
}
void RemoteCatalog::fetch (QUrl url, qint64 limit, std::function<void(QByteArray, QString)> done)
{
  response_.clear (); fetch_error_.clear ();
  QNetworkRequest request (url);
  request.setHeader (QNetworkRequest::UserAgentHeader, "IW4x-Launcher");
  request.setAttribute (QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setMaximumRedirectsAllowed (5);
  request.setTransferTimeout (15000);
  auto* reply (network_.get (request)); reply_ = reply;
  reply->setReadBufferSize (64 * 1024);
  QTimer::singleShot (30000, reply, [reply] {if (!reply->isFinished ()) reply->abort ();});
  connect (reply, &QNetworkReply::readyRead, this, [this, reply, limit]
  {
    response_ += reply->readAll ();
    if (response_.size () > limit) {fetch_error_ = "Download exceeds the supported size limit."; reply->abort ();}
  });
  connect (reply, &QNetworkReply::finished, this, [this, reply, limit, done = std::move (done)] () mutable
  {
    response_ += reply->readAll ();
    QString error (fetch_error_);
    if (error.isEmpty () && response_.size () > limit) error = "Download exceeds the supported size limit.";
    if (error.isEmpty () && (reply->error () != QNetworkReply::NoError || reply->attribute (QNetworkRequest::HttpStatusCodeAttribute).toInt () != 200))
      error = "Could not download catalogue content: " + reply->errorString ();
    auto data (std::move (response_)); reply_ = nullptr; reply->deleteLater ();
    done (std::move (data), error);
  });
}
void RemoteCatalog::refresh (bool force)
{
  if (url_.isEmpty () || loading_ || downloading_) return;
  if (!force && last_refresh_.isValid () && last_refresh_.secsTo (QDateTime::currentDateTimeUtc ()) < 600) return;
  loading_ = true; last_refresh_ = QDateTime::currentDateTimeUtc (); status_ = "Refreshing catalogue..."; notify ();
  fetch (QUrl (url_), 1024 * 1024, [this] (QByteArray data, QString error)
  {
    if (error.isEmpty ())
    {
      try
      {
        const auto checked (mod_catalog::parseRemote (data, QUrl (url_)));
        items_ = checked; cached_ = true;
        status_ = "Catalogue up to date.";
        QSaveFile file (cacheFile ());
        if (!QDir ().mkpath (cache_directory_) || !file.open (QIODevice::WriteOnly) || file.write (data) != data.size () || !file.commit ())
          status_ = "Catalogue updated, but the offline copy could not be saved.";
      }
      catch (const std::exception& e) {error = QString::fromUtf8 (e.what ());}
    }
    if (!error.isEmpty ()) status_ = error + (cached_ ? " Showing saved catalogue." : " No catalogue is available offline yet.");
    loading_ = false; notify ();
  });
}
void RemoteCatalog::download (const QString& id, std::function<void(QString, QString)> done)
{
  if (loading_ || downloading_) {done ({}, "Wait for the catalogue operation to finish first."); return;}
  files_ = {};
  for (const auto& value: items_) if (value.toObject ()["id"].toString () == id) files_ = value.toObject ()["files"].toArray ();
  if (files_.isEmpty ()) {done ({}, "This remote mod is not in the catalogue."); return;}
  if (!QDir ().mkpath (cache_directory_)) {done ({}, "Cannot prepare the mod download directory."); return;}
  payload_ = std::make_unique<QTemporaryDir> (cache_directory_ + "/download-XXXXXX");
  if (!payload_->isValid ()) {payload_.reset (); done ({}, "Cannot stage the mod download."); return;}
  completed_ = std::move (done); downloading_ = true; file_index_ = 0; downloaded_ = 0; nextFile ();
}
void RemoteCatalog::nextFile ()
{
  if (file_index_ == files_.size ()) {finishDownload ({}); return;}
  status_ = QString ("Downloading mod: file %1 of %2").arg (file_index_ + 1).arg (files_.size ()); notify ();
  const auto file (files_[file_index_].toObject ());
  fetch (QUrl (file["url"].toString ()), 64 * 1024 * 1024, [this, file] (QByteArray data, QString error)
  {
    downloaded_ += data.size ();
    if (error.isEmpty () && downloaded_ > 512 * 1024 * 1024) error = "The mod exceeds the supported total size limit.";
    if (error.isEmpty () && QCryptographicHash::hash (data, QCryptographicHash::Sha256).toHex () != file["sha256"].toString ().toLatin1 ())
      error = "The mod download checksum does not match the catalogue. Nothing was installed.";
    if (error.isEmpty ())
    {
      const QString path (payload_->path () + '/' + file["path"].toString ());
      QSaveFile output (path);
      if (!QDir ().mkpath (QFileInfo (path).absolutePath ()) || !output.open (QIODevice::WriteOnly) || output.write (data) != data.size () || !output.commit ())
        error = "Could not save a downloaded mod file.";
    }
    if (!error.isEmpty ()) {finishDownload (error); return;}
    ++file_index_; nextFile ();
  });
}
void RemoteCatalog::finishDownload (QString error)
{
  downloading_ = false;
  status_ = error.isEmpty () ? "Mod download verified." : error;
  auto done (std::move (completed_));
  done (error.isEmpty () ? payload_->path () : QString (), error);
  payload_.reset (); notify ();
}
