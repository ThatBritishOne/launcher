// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui-update.hxx"
#include <QCoreApplication>
#include <QTimeZone>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QUuid>
#include <stdexcept>
#include <limits>

namespace
{
  const QString repository ("ThatBritishOne/launcher");
  QString platformAsset ()
  {
#ifdef _WIN32
    return "IW4x-Launcher-windows-x64-setup.exe";
#else
    return "IW4x-Launcher-x86_64.AppImage";
#endif
  }
  bool validAsset (const QJsonObject& asset, const QString& tag, const QString& name)
  {
    const QUrl url (asset["browser_download_url"].toString ());
    return asset["name"] == name && url.scheme () == "https" && url.host () == "github.com" &&
      url.userInfo ().isEmpty () && !url.hasQuery () && !url.hasFragment () &&
      url.path () == '/' + repository + "/releases/download/" + tag + '/' + name;
  }
  QList<int> numbers (QString version)
  {
    version.remove (QRegularExpression ("^gui-v"));
    static const QRegularExpression syntax ("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)(?:-test\\.(0|[1-9][0-9]*))?$");
    const auto match (syntax.match (version)); QList<int> result;
    if (!match.hasMatch ()) return result;
    for (int i (1); i <= 3; ++i) {bool ok; const int value (match.captured (i).toInt (&ok)); if (!ok) return {}; result << value;}
    bool ok (true);
    const int stage (match.captured (4).isEmpty () ? std::numeric_limits<int>::max () : match.captured (4).toInt (&ok));
    if (!ok || stage == std::numeric_limits<int>::max () && !match.captured (4).isEmpty ()) return {};
    result << stage;
    return result;
  }
}
QString GuiUpdate::executable ()
{
#ifdef __linux__
  const QString directory (QFileInfo (qEnvironmentVariable ("APPDIR")).canonicalFilePath ());
  if (!qEnvironmentVariable ("APPIMAGE").isEmpty () && !directory.isEmpty () &&
      QFileInfo (QCoreApplication::applicationFilePath ()).canonicalFilePath ().startsWith (directory + '/'))
    return QFileInfo (qEnvironmentVariable ("APPIMAGE")).absoluteFilePath ();
#endif
  return QCoreApplication::applicationFilePath ();
}
GuiUpdate::GuiUpdate (QObject* parent, QNetworkAccessManager* transport, QString releaseFile)
    : QObject (parent), network_ (transport ? transport : &default_network_)
{
  QFile metadata (releaseFile.isEmpty () ? QCoreApplication::applicationDirPath () + "/gui-release.json" : releaseFile);
  if (metadata.open (QIODevice::ReadOnly) && metadata.size () < 4096)
  {
    const auto info (QJsonDocument::fromJson (metadata.readAll ()).object ());
    if (info["repository"] == repository && numbers (info["version"].toString ()).size () == 4)
      version_ = info["version"].toString ();
  }
  status_ = version_.isEmpty () ? tr ("Development build. Launcher updates are available in packaged releases.") : version_.contains ("-test.") ? tr ("Testing channel: checks include published test releases.") : tr ("Ready to check for launcher updates.");
}
GuiUpdate::~GuiUpdate () {if (reply_) {reply_->disconnect (this); reply_->abort ();}}
bool GuiUpdate::newer (QString candidate, QString current)
{
  const auto a (numbers (candidate)), b (numbers (current));
  return a.size () == 4 && b.size () == 4 && a > b;
}
QJsonObject GuiUpdate::findRelease (const QByteArray& data, const QString& current, const QString& assetName)
{
  QJsonParseError error;
  const auto document (QJsonDocument::fromJson (data, &error));
  if (error.error != QJsonParseError::NoError || !document.isArray ()) throw std::runtime_error ("GitHub returned an invalid release list.");
  QJsonObject result; QString best (current);
  for (const auto& value: document.array ())
  {
    const auto release (value.toObject ()); const auto tag (release["tag_name"].toString ());
    if (release["draft"].toBool () || ((release["prerelease"].toBool () || tag.contains ("-test.")) && !current.contains ("-test.")) || !tag.startsWith ("gui-v") || !newer (tag, best)) continue;
    QJsonObject package, checksum;
    for (const auto& item: release["assets"].toArray ())
    {
      const auto asset (item.toObject ());
      if (validAsset (asset, tag, assetName)) package = asset;
      if (validAsset (asset, tag, assetName + ".sha256")) checksum = asset;
    }
    const double size (package["size"].toDouble ());
    if (package.isEmpty () || checksum.isEmpty () || size <= 0 || size > 1024.0 * 1024 * 1024) continue;
    result = package; result["checksum_url"] = checksum["browser_download_url"];
    result["version"] = tag.mid (5); best = tag;
  }
  return result;
}
void GuiUpdate::fail (QString error)
{
  busy_ = false; installing_ = false; file_.reset (); hash_.reset (); temporary_.reset ();
  status_ = std::move (error); Q_EMIT changed ();
}
void GuiUpdate::request (QUrl url, qint64 limit, std::function<void (QByteArray)> finish)
{
  QNetworkRequest request (url);
  request.setHeader (QNetworkRequest::UserAgentHeader, "IW4x-GUI-Launcher");
  request.setRawHeader ("Accept", "application/vnd.github+json");
  request.setTransferTimeout (30000);
  auto* reply (network_->get (request)); reply_ = reply;
  connect (reply, &QNetworkReply::readyRead, this, [reply, limit] {if (reply->bytesAvailable () > limit) reply->abort ();});
  connect (reply, &QNetworkReply::finished, this, [this, reply, limit, finish = std::move (finish)]
  {
    reply->deleteLater (); if (reply_ == reply) reply_ = nullptr;
    const int status (reply->attribute (QNetworkRequest::HttpStatusCodeAttribute).toInt ());
    if (status == 429 || (status == 403 && reply->rawHeader ("X-RateLimit-Remaining") == "0"))
    {
      const auto now (QDateTime::currentDateTimeUtc ());
      bool ok (false);
      const auto reset (reply->rawHeader ("X-RateLimit-Reset").toLongLong (&ok));
      const qint64 delay (reply->rawHeader ("Retry-After").toLongLong ());
      retry_after_ = ok ? QDateTime::fromSecsSinceEpoch (reset, QTimeZone::UTC) : now.addSecs (delay > 0 ? delay : 900);
      if (retry_after_ < now.addSecs (60)) retry_after_ = now.addSecs (60);
      if (retry_after_ > now.addDays (1)) retry_after_ = now.addDays (1);
      fail (tr ("GitHub's update-check limit has been reached. Try again after %1. Your installed launcher is unchanged.").arg (retry_after_.toLocalTime ().toString ("HH:mm")));
      return;
    }
    if (reply->error () != QNetworkReply::NoError || reply->attribute (QNetworkRequest::HttpStatusCodeAttribute).toInt () != 200 || reply->bytesAvailable () > limit)
    {fail (tr ("Launcher update check failed. Your installed launcher is unchanged. %1").arg (status > 0 ? tr ("GitHub returned HTTP %1.").arg (status) : reply->errorString ())); return;}
    try {finish (reply->readAll ());} catch (const std::exception& e) {fail (QString::fromUtf8 (e.what ()));}
  });
}
void GuiUpdate::check ()
{
  if (busy_ || version_.isEmpty ()) return;
  if (retry_after_ > QDateTime::currentDateTimeUtc ()) {Q_EMIT changed (); return;}
  busy_ = true; asset_ = {}; progress_ = 0; status_ = tr ("Checking launcher releases…"); Q_EMIT changed ();
  request (QUrl ("https://api.github.com/repos/" + repository + "/releases?per_page=100"), 8 * 1024 * 1024, [this] (QByteArray data)
  {
    asset_ = findRelease (data, version_, platformAsset ()); busy_ = false;
    status_ = available () ? tr ("Launcher %1 is available.").arg (asset_["version"].toString ()) : tr ("Your launcher is up to date.");
    Q_EMIT changed ();
  });
}
void GuiUpdate::install ()
{
  if (busy_ || !available () || (canInstall && !canInstall ())) return;
#ifdef __linux__
  const QFileInfo current (executable ());
  if (qEnvironmentVariable ("APPIMAGE").isEmpty () || !current.isFile () || current.isSymLink () || !current.fileName ().endsWith (".AppImage"))
  {fail (tr ("Automatic Linux updates require the packaged AppImage. Download the new release instead.")); return;}
  temporary_ = std::make_unique<QTemporaryDir> (current.absolutePath () + "/.iw4x-update-XXXXXX");
#else
  temporary_ = std::make_unique<QTemporaryDir> (QDir::tempPath () + "/IW4x-launcher-update-XXXXXX");
#endif
  if (!temporary_->isValid ()) {fail (tr ("The launcher location is not writable. Download and install the new release manually.")); return;}
  busy_ = true; installing_ = true; status_ = tr ("Verifying the launcher update checksum…"); Q_EMIT changed ();
  request (QUrl (asset_["checksum_url"].toString ()), 4096, [this] (QByteArray data)
  {
    expected_hash_ = checksum (data, platformAsset (), asset_["digest"].toString ());
    download ();
  });
}
QString GuiUpdate::checksum (const QByteArray& data, const QString& name, const QString& githubDigest)
{
  static const QRegularExpression pattern ("^([a-fA-F0-9]{64})[ \\t]+\\*?([^\\r\\n]+)$");
  const auto match (pattern.match (QString::fromUtf8 (data).trimmed ()));
  if (!match.hasMatch () || match.captured (2) != name) throw std::runtime_error ("Invalid launcher checksum file.");
  const QString hash (match.captured (1).toLower ());
  if (!githubDigest.isEmpty () && githubDigest.toLower () != "sha256:" + hash) throw std::runtime_error ("GitHub's asset digest differs from the release checksum.");
  return hash;
}
void GuiUpdate::download ()
{
  download_path_ = temporary_->filePath (platformAsset ());
  file_ = std::make_unique<QSaveFile> (download_path_);
  if (!file_->open (QIODevice::WriteOnly)) {fail (tr ("Cannot create the launcher update download.")); return;}
  hash_ = std::make_unique<QCryptographicHash> (QCryptographicHash::Sha256);
  QNetworkRequest request (QUrl (asset_["browser_download_url"].toString ()));
  request.setTransferTimeout (30000);
  auto* reply (network_->get (request)); reply_ = reply;
  const qint64 size (static_cast<qint64> (asset_["size"].toDouble ()));
  auto received (std::make_shared<qint64> (0));
  const auto drain ([this, reply, received, size]
  {
    const auto chunk (reply->readAll ()); *received += chunk.size ();
    if (*received > size || file_->write (chunk) != chunk.size ()) {reply->abort (); return;}
    hash_->addData (chunk); progress_ = double (*received) / size;
    status_ = tr ("Downloading launcher update… %1%").arg (qRound (progress_ * 100)); Q_EMIT changed ();
  });
  connect (reply, &QNetworkReply::readyRead, this, drain);
  connect (reply, &QNetworkReply::finished, this, [this, reply, drain, received, size]
  {
    reply->deleteLater (); reply_ = nullptr;
    if (reply->error () != QNetworkReply::NoError) {fail (tr ("Launcher download stopped. Your installed launcher is unchanged.")); return;}
    drain ();
    if (*received != size || QString::fromLatin1 (hash_->result ().toHex ()) != expected_hash_ || !file_->commit ())
    {fail (tr ("Launcher update verification failed. Your installed launcher is unchanged.")); return;}
    file_.reset (); hash_.reset ();
    if (canInstall && !canInstall ()) {fail (tr ("Finish the game operation before installing the launcher update.")); return;}
    activate ();
  });
}
void GuiUpdate::cancel () {if (reply_) reply_->abort ();}
void GuiUpdate::activate ()
{
  QStringList restart;
  if (QCoreApplication::arguments ().contains ("--no-3d")) restart << "--no-3d";
#ifdef _WIN32
  const QString helper (temporary_->filePath ("update-helper.exe")), log (temporary_->filePath ("installer.log"));
  if (!QFile::copy (QCoreApplication::applicationDirPath () + "/iw4x-launcher-bridge.exe", helper))
  {fail (tr ("The launcher update helper is missing. Reinstall this launcher using its setup EXE.")); return;}
  QProcess process; process.setProgram (helper);
  process.setArguments (QStringList {"--install-gui-update", QString::number (QCoreApplication::applicationPid ()), download_path_, executable (), log} + restart);
  if (!process.startDetached ()) {fail (tr ("Could not start the launcher installer.")); return;}
  temporary_->setAutoRemove (false);
#else
  const QString target (executable ()), backup (target + ".backup-" + QUuid::createUuid ().toString (QUuid::WithoutBraces));
  if (!QFile::setPermissions (download_path_, QFileInfo (target).permissions () | QFileDevice::ExeOwner) || !QFile::rename (target, backup))
  {fail (tr ("Cannot back up the current AppImage. Your installed launcher is unchanged.")); return;}
  if (!QFile::rename (download_path_, target)) {QFile::rename (backup, target); fail (tr ("Could not replace the AppImage. The backup is at %1.").arg (backup)); return;}
  QProcess process; process.setProgram (target); process.setArguments (restart);
  auto environment (QProcessEnvironment::systemEnvironment ());
  for (const auto* key: {"APPIMAGE", "APPDIR", "ARGV0", "LD_LIBRARY_PATH", "QT_PLUGIN_PATH", "QML2_IMPORT_PATH", "QML_IMPORT_PATH"}) environment.remove (key);
  process.setProcessEnvironment (environment);
  if (!process.startDetached ()) {QFile::remove (target); QFile::rename (backup, target); fail (tr ("The new AppImage could not start. Restored the previous launcher; backup path: %1").arg (backup)); return;}
#endif
  QCoreApplication::exit (0);
}
