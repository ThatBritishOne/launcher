// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "controller.hxx"
#include "mod-catalog.hxx"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonObject>
#include <QDesktopServices>
#include <QDir>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <filesystem>
#include <launcher/launcher-cache.hxx>
#include <launcher/launcher-installation.hxx>
#include <launcher/launcher-service.hxx>
#include <launcher/launcher-utility.hxx>
#include <launcher/version.hxx>

namespace
{
  std::filesystem::path nativePath (const QString& text)
  {
#ifdef _WIN32
    return std::filesystem::path (text.toStdWString ());
#else
    return std::filesystem::path (text.toUtf8 ().constData ());
#endif
  }
  QString catalogueCache (const QSettings& settings)
  {
    return (settings.format () == QSettings::IniFormat
      ? QFileInfo (settings.fileName ()).absolutePath ()
      : QStandardPaths::writableLocation (QStandardPaths::CacheLocation)) + "/mod-catalogue";
  }
  QString qt (const std::string& text) {return QString::fromUtf8 (text.data (), text.size ());}
}

LauncherController::LauncherController (QObject* parent)
    : QObject (parent), settings_ (QSettings::defaultFormat (), QSettings::UserScope, "IW4x", "LauncherGUI"),
      remote_catalog_ (catalogueCache (settings_))
{
  const QString map (settings_.value ("homeMap", home_map_).toString ());
  if (hero::ids ().contains (map)) home_map_ = map;
  directory_ = settings_.value ("gameDirectory", QCoreApplication::applicationDirPath ()).toString ();
  architecture_ = settings_.value ("architecture", 0).toInt () == 1 ? 1 : 0;
  arguments_ = settings_.value ("launchArguments").toString ();
  jobs_ = std::clamp (settings_.value ("jobs", 8).toInt (), 1, 99);
  prerelease_ = settings_.value ("prerelease", false).toBool ();
  update_before_play_ = settings_.value ("updateBeforePlay", true).toBool ();
  try {remote_catalog_.configure (settings_.value ("modCatalogueUrl", "https://raw.githubusercontent.com/ThatBritishOne/iw4x-mod-catalogue/main/catalog.json").toString ());}
  catch (const std::exception&) {remote_catalog_.configure ({});}
  remote_catalog_.changed = [this]
  {
    if (!busy_) refreshMods ();
    Q_EMIT modsChanged (); Q_EMIT stateChanged ();
  };
  contains_game_ = QFileInfo (QDir (directory_).filePath ("iw4mp.exe")).isFile ();
  recoverModUpdates ();
  const QString recoveryMessage (mods_message_);
  refreshState ();
  if (!recoveryMessage.isEmpty ()) mods_message_ = recoveryMessage;
}

LauncherController::~LauncherController ()
{
  if (worker_.joinable ()) worker_.join ();
}
QString LauncherController::version () const {return LAUNCHER_VERSION_ID;}

void LauncherController::refreshState ()
{
  contains_game_ = false; installed_ = false; client_version_.clear ();
  try
  {
    const auto root (nativePath (directory_));
    contains_game_ = launcher::installation (root).contains_game ();
    const auto arch (architecture_ == 1 ? launcher::architecture::x64 : launcher::architecture::x86);
    installed_ = contains_game_ && std::filesystem::is_regular_file (
      root / launcher::from_utf8 (launcher::architecture_executable (arch)));
    if (contains_game_ && std::filesystem::exists (root / "cache" / "iw4x.db"))
    {
      launcher::cache_coordinator cache (root);
      const auto version (cache.version (architecture_ == 1 ? launcher::component_type::client_x64 : launcher::component_type::client));
      if (version) client_version_ = qt (*version);
    }
  }
  catch (const std::exception& error)
  {
    error_ = tr ("Could not inspect the installation: %1").arg (qt (launcher::to_utf8_system_message (error.what ())));
  }
  refreshMods ();
  Q_EMIT stateChanged ();
}

void LauncherController::saveSettings ()
{
  settings_.setValue ("homeMap", home_map_);
  settings_.setValue ("gameDirectory", directory_);
  settings_.setValue ("architecture", architecture_);
  settings_.setValue ("launchArguments", arguments_);
  settings_.setValue ("jobs", jobs_);
  settings_.setValue ("prerelease", prerelease_);
  settings_.setValue ("updateBeforePlay", update_before_play_);
  settings_.sync ();
  if (settings_.status () != QSettings::NoError)
    Q_EMIT attentionNeeded (tr ("Settings could not be saved. Check your user profile permissions."));
  Q_EMIT stateChanged ();
}
void LauncherController::inspectDirectory (const QUrl& url)
{
  if (busy_ || !url.isLocalFile ()) return;
  camo_configurator_.close ();
  directory_ = QDir (url.toLocalFile ()).absolutePath ();
  contains_game_ = QFileInfo (QDir (directory_).filePath ("iw4mp.exe")).isFile ();
  recoverModUpdates ();
  const QString recoveryMessage (mods_message_);
  error_.clear (); refreshState ();
  if (!recoveryMessage.isEmpty ()) mods_message_ = recoveryMessage;
  saveSettings ();
}
void LauncherController::setArchitecture (int value)
{
  if (busy_ || value < 0 || value > 1 || architecture_ == value) return;
  architecture_ = value; refreshState (); saveSettings ();
}
void LauncherController::setLaunchArguments (QString value)
{
  if (busy_ || arguments_ == value) return;
  arguments_ = std::move (value); saveSettings ();
}
void LauncherController::setJobs (int value)
{
  if (busy_ || value < 1 || value > 99 || jobs_ == value) return;
  jobs_ = value; saveSettings ();
}
void LauncherController::setPrerelease (bool value)
{
  if (busy_ || prerelease_ == value) return;
  prerelease_ = value; saveSettings ();
}
void LauncherController::setUpdateBeforePlay (bool value)
{
  if (busy_ || update_before_play_ == value) return;
  update_before_play_ = value; saveSettings ();
}
void LauncherController::recordStatus (const QString& message)
{
  status_ = message;
  if (messages_.isEmpty () || messages_.last () != message)
  {
    messages_.append (message);
    if (messages_.size () > 80) messages_.removeFirst ();
  }
}
void LauncherController::play () {start (installed_);}
void LauncherController::update () {start (false);}
void LauncherController::retry () {start (retry_launch_, retry_server_);}
void LauncherController::joinServer (const QString& address)
{
  static const QRegularExpression safe ("^(?:[A-Za-z0-9_.-]+|\\[[A-Fa-f0-9:.]+\\]):[0-9]{1,5}$");
  const QUrl url ("iw4x://" + address, QUrl::StrictMode);
  if (!safe.match (address).hasMatch () || !url.isValid () || url.port () < 1 || url.port () > 65535)
  {
    Q_EMIT attentionNeeded (tr ("This server has an invalid address."));
    return;
  }
  start (true, address);
}

void LauncherController::start (bool launch, const QString& server)
{
  if (busy_) return;
  refreshState ();
  if (!contains_game_)
  {
    Q_EMIT attentionNeeded (tr ("Select your Steam copy of Modern Warfare 2 (2009) in Settings first. The directory must contain iw4mp.exe."));
    return;
  }
  if (worker_.joinable ()) worker_.join ();
  launcher::run_request request;
  request.root = nativePath (directory_);
  request.client = !server.isEmpty () || architecture_ == 0 ? launcher::architecture::x86 : launcher::architecture::x64;
  request.launch = launch;
  request.skip_remote = launch && !update_before_play_;
  request.sync.jobs = static_cast<std::size_t> (jobs_);
  request.sync.prerelease = prerelease_;
  const auto args (QProcess::splitCommand (arguments_));
  if (launch)
  {
    for (const auto& arg: args)
      if (arg.compare ("fs_game", Qt::CaseInsensitive) == 0 || arg.startsWith ("+fs_game", Qt::CaseInsensitive))
      {
        Q_EMIT attentionNeeded (tr ("Choose your mod on the Mods page. Remove fs_game from the launch arguments in Settings first."));
        return;
      }
  }
  for (const QString& arg: args)
    request.arguments.push_back (arg.toUtf8 ().toStdString ());
  if (launch)
  {
    request.arguments.push_back ("+set"); request.arguments.push_back ("fs_game");
    request.arguments.push_back (server.isEmpty () && !active_mod_.isEmpty ()
      ? ("mods/" + active_mod_).toUtf8 ().toStdString () : std::string ());
  }
  if (!server.isEmpty ()) request.arguments.push_back (("iw4x://" + server).toUtf8 ().toStdString ());
  retry_launch_ = launch; retry_server_ = server;
  busy_ = true; error_.clear (); messages_.clear (); transfers_.clear ();
  progress_ = 0; progress_text_.clear (); speed_.clear (); eta_.clear ();
  operation_client_ = request.client == launcher::architecture::x86 ? "IW4x (x86)" : "IW4x (mm, x64)";
  recordStatus (tr ("Preparing installation"));
  Q_EMIT stateChanged ();
  Q_EMIT operationStarted ();
  worker_ = std::thread ([this, request = std::move (request)] () mutable
  {
    QString failure;
    QStringList warnings;
    try
    {
      boost::asio::io_context io;
      launcher::progress_coordinator progress (io, [this] (launcher::progress_render_context context)
      {
        QMetaObject::invokeMethod (this, [this, context = std::move (context)]
        {
          if (!busy_) return;
          transfers_.clear ();
          for (const auto& item: context.items)
            transfers_.append (QVariantMap {{"name", qt (item.label)},
              {"progress", item.snapshot.progress_ratio ()},
              {"bytes", qt (launcher::format_bytes (item.snapshot.current_bytes) + " / " + launcher::format_bytes (item.snapshot.total_bytes))}});
          progress_ = std::clamp (static_cast<double> (context.overall.progress_ratio ()), 0.0, 1.0);
          progress_text_ = qt (launcher::format_bytes (context.overall.current_bytes) + " / " + launcher::format_bytes (context.overall.total_bytes));
          speed_ = context.overall.speed > 0 ? qt (launcher::format_speed (context.overall.speed)) : QString ();
          eta_ = context.overall.eta_seconds () > 0 ? qt (launcher::format_duration (context.overall.eta_seconds ())) : QString ();
          if (context.dialog_visible) recordStatus (qt (context.dialog_title + ": " + context.dialog_message));
          Q_EMIT stateChanged ();
        }, Qt::QueuedConnection);
      });
      progress.set_status_callback ([this] (const std::string& message, std::size_t current, std::size_t total)
      {
        QMetaObject::invokeMethod (this, [this, message = qt (message), current, total]
        {
          if (!busy_) return;
          recordStatus (message);
          progress_ = total > 0 ? static_cast<double> (current) / total : 0;
          progress_text_ = total > 0 ? tr ("%1 of %2 files").arg (current).arg (total) : QString ();
          speed_.clear (); eta_.clear ();
          Q_EMIT stateChanged ();
        }, Qt::QueuedConnection);
      });
      std::exception_ptr error;
      launcher::run_result result;
      boost::asio::co_spawn (io, launcher::run_installation (io, request, progress),
        [&] (std::exception_ptr ep, launcher::run_result value) {error = ep; result = std::move (value);});
      io.run ();
      if (error) std::rethrow_exception (error);
      for (const auto& message: result.warnings) warnings.append (qt (message));
    }
    catch (const std::exception& error) {failure = qt (launcher::to_utf8_system_message (error.what ()));}
    catch (...) {failure = tr ("An unexpected launcher error occurred. Check the launcher logs.");}
    QMetaObject::invokeMethod (this, [this, failure, warnings, launch = request.launch]
    {
      if (worker_.joinable ()) worker_.join ();
      busy_ = false; transfers_.clear (); speed_.clear (); eta_.clear ();
      error_ = failure; progress_ = failure.isEmpty () ? 1 : progress_;
      progress_text_.clear ();
      recordStatus (!failure.isEmpty () ? tr ("Operation failed") : launch ? tr ("Game launched") : tr ("Installation up to date"));
      for (const auto& warning: warnings) messages_.append (warning);
      refreshState ();
      Q_EMIT stateChanged ();
      if (!failure.isEmpty ()) Q_EMIT attentionNeeded (failure);
      else if (!warnings.isEmpty ()) Q_EMIT attentionNeeded (warnings.join ('\n'));
    }, Qt::QueuedConnection);
  });
}

void LauncherController::openDirectory ()
{
  if (!QDesktopServices::openUrl (QUrl::fromLocalFile (directory_)))
    Q_EMIT attentionNeeded (tr ("Could not open the game directory."));
}
void LauncherController::openLogs ()
{
  const QString directory (QStandardPaths::writableLocation (QStandardPaths::AppLocalDataLocation) + "/logs");
  if (!QDesktopServices::openUrl (QUrl::fromLocalFile (directory)))
    Q_EMIT attentionNeeded (tr ("Could not open the launcher log directory."));
}

void LauncherController::setHomeMap (const QString& value)
{
  if (value == home_map_ || !hero::ids ().contains (value)) return;
  home_map_ = value; saveSettings (); Q_EMIT homeMapChanged ();
}

QString LauncherController::modSettingsKey () const
{
  QFileInfo root (directory_);
  QString path (root.canonicalFilePath ());
  if (path.isEmpty ()) path = root.absoluteFilePath ();
#ifdef _WIN32
  path = path.toCaseFolded ();
#endif
  return "mods/" + QString::fromLatin1 (QCryptographicHash::hash (path.toUtf8 (), QCryptographicHash::Sha256).toHex ()) + "/active";
}
void LauncherController::refreshMods ()
{
  if (busy_) return;
  mods_.clear (); mods_message_.clear ();
  const QString saved (settings_.value (modSettingsKey ()).toString ());
  const QFileInfo root (directory_), folder (QDir (directory_).filePath ("mods"));
  // Match the game's single-folder model; do not traverse links or loose userraw files.
  if (contains_game_ && folder.isDir () && !folder.isSymLink () &&
      QFileInfo (folder.canonicalFilePath ()).dir ().canonicalPath () == root.canonicalFilePath ())
  {
    static const QRegularExpression safe ("^[A-Za-z0-9_][A-Za-z0-9_. ()-]*$");
    const auto entries (QDir (folder.absoluteFilePath ()).entryInfoList (
      QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase));
    for (const auto& entry: entries)
    {
      const QString name (entry.fileName ());
      if (name.size () > 120 || name.contains ("..") || !safe.match (name).hasMatch ()) continue;
      mods_.append (QVariantMap {{"name", name}, {"path", "mods/" + name}});
    }
  }
  active_mod_.clear ();
  for (const auto& mod: mods_)
    if (mod.toMap ().value ("name").toString () == saved) active_mod_ = saved;
  if (!saved.isEmpty () && active_mod_.isEmpty ())
  {
    settings_.remove (modSettingsKey ());
    mods_message_ = tr ("The previously selected mod is no longer available. Mods are disabled.");
  }
  try {mod_catalog_ = mod_catalog::entries (directory_, remote_catalog_.items ());}
  catch (const std::exception& error) {mod_catalog_.clear (); mods_message_ = qt (error.what ());}
  for (const auto& value: mod_catalog_)
  {
    const auto package (value.toMap ());
    if (!package.value ("installed").toBool ()) continue;
    const QString folder (package.value ("folder").toString ());
    if (package.value ("kind") == "camo-library")
      mods_.append (QVariantMap {{"name", folder}, {"displayName", package.value ("name")},
        {"path", "camo-packs/" + folder}, {"kind", "camo-library"},
        {"catalogId", package.value ("id")}, {"managed", package.value ("managed")}});
    else
      for (auto& mod: mods_)
      {
        auto row (mod.toMap ());
        if (row.value ("name") != folder) continue;
        row["displayName"] = package.value ("name");
        row["catalogId"] = package.value ("id");
        row["managed"] = package.value ("managed");
        mod = row;
        break;
      }
  }
  Q_EMIT modsChanged ();
}
void LauncherController::setActiveMod (const QString& value)
{
  if (busy_) return;
  refreshMods ();
  if (!value.isEmpty ())
  {
    bool found (false);
    for (const auto& mod: mods_)
      if (mod.toMap ().value ("kind") != "camo-library" && mod.toMap ().value ("name").toString () == value) found = true;
    if (!found) return;
  }
  active_mod_ = value; mods_message_.clear ();
  settings_.setValue (modSettingsKey (), value);
  settings_.sync ();
  if (settings_.status () != QSettings::NoError)
    Q_EMIT attentionNeeded (tr ("The mod selection could not be saved."));
  Q_EMIT modsChanged ();
}
void LauncherController::openModsDirectory ()
{
  if (busy_ || !contains_game_) return;
  const QString path (QDir (directory_).filePath ("mods"));
  const QFileInfo folder (path);
  if (folder.isSymLink () || !QDir ().mkpath (path) ||
      !QDesktopServices::openUrl (QUrl::fromLocalFile (path)))
    Q_EMIT attentionNeeded (tr ("Could not open the mods folder. Check the game directory permissions."));
}

void LauncherController::installCatalogMod (const QString& id) {beginCatalogInstall (id, false);}
void LauncherController::updateCatalogMod (const QString& id) {beginCatalogInstall (id, true);}
void LauncherController::beginCatalogInstall (const QString& id, bool updating)
{
  if (busy_) return;
  if (remote_catalog_.loading ()) {Q_EMIT attentionNeeded (tr ("Wait for the catalogue to finish refreshing.")); return;}
  if (!contains_game_) {Q_EMIT attentionNeeded (tr ("Choose your game directory in Settings first.")); return;}
  const QString root (directory_);
  const auto remote (remote_catalog_.items ());
  const auto finish ([this, id, root, remote, updating] (QString downloaded, QString error)
  {
    try
    {
      if (!error.isEmpty ()) throw std::runtime_error (error.toUtf8 ().toStdString ());
      launcher::installation_guard lock (nativePath (root));
      mod_catalog::recover (root);
      if (updating) mod_catalog::update (root, id, remote, downloaded);
      else mod_catalog::install (root, id, remote, downloaded);
      busy_ = false; refreshState ();
      bool configurable (false);
      for (const auto& value: remote) if (value.toObject ()["id"] == id) configurable = value.toObject ()["kind"] == "camo-library";
      mods_message_ = configurable ? tr ("Camo library installed. Choose Configure to assign your favourites; Apply changes them on the next game start.") : updating ? tr ("Mod updated. Your selection and added files were preserved.") : tr ("Mod installed. Enable it when you are ready to play.");
    }
    catch (const std::exception& e)
    {busy_ = false; refreshState (); Q_EMIT attentionNeeded (qt (e.what ()));}
    Q_EMIT modsChanged (); Q_EMIT stateChanged ();
  });
  busy_ = true; Q_EMIT stateChanged ();
  remote_catalog_.download (id, finish);
}
void LauncherController::uninstallCatalogMod (const QString& id)
{
  camo_configurator_.close ();
  if (busy_) return;
  try
  {
    if (!contains_game_) throw std::runtime_error ("Choose your game directory in Settings first.");
    launcher::installation_guard lock (nativePath (directory_));
    mod_catalog::recover (directory_);
    mod_catalog::uninstall (directory_, id, remote_catalog_.items ());
    refreshMods ();
    mods_message_ = tr ("Mod uninstalled. Your other mods have been kept.");
    Q_EMIT modsChanged ();
  }
  catch (const std::exception& error) {Q_EMIT attentionNeeded (qt (error.what ()));}
}

QString LauncherController::activeModName () const
{
  for (const auto& value: mod_catalog_)
  {
    const auto entry (value.toMap ());
    if (entry.value ("folder").toString () == active_mod_) return entry.value ("name").toString ();
  }
  return active_mod_;
}

void LauncherController::setModCatalogueUrl (const QString& url)
{
  if (busy_ || url.trimmed () == remote_catalog_.url ()) return;
  try
  {
    remote_catalog_.configure (url);
    settings_.setValue ("modCatalogueUrl", remote_catalog_.url ()); settings_.sync ();
    if (settings_.status () != QSettings::NoError) Q_EMIT attentionNeeded (tr ("The catalogue URL could not be saved."));
    remote_catalog_.refresh (true);
  }
  catch (const std::exception& e) {Q_EMIT attentionNeeded (qt (e.what ()));}
}
void LauncherController::refreshCatalogue (bool force) {remote_catalog_.refresh (force);}

void LauncherController::recoverModUpdates ()
{
  if (!contains_game_ || busy_) return;
  try
  {
    launcher::installation_guard lock (nativePath (directory_));
    const auto messages (mod_catalog::recover (directory_));
    if (!messages.isEmpty ()) {refreshMods (); mods_message_ = messages.join ('\n'); Q_EMIT modsChanged ();}
  }
  catch (const std::exception& e) {mods_message_ = qt (e.what ()); Q_EMIT modsChanged ();}
}

void LauncherController::configureCatalogMod (const QString& id)
{
  if (busy_ || !contains_game_) return;
  try {camo_configurator_.open (directory_, mod_catalog::configurationPath (directory_, id, remote_catalog_.items ()));}
  catch (const std::exception& e) {Q_EMIT attentionNeeded (qt (e.what ()));}
}
