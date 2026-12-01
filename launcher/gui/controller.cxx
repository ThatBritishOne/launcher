// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "controller.hxx"
#include "mod-catalog.hxx"
#include "game-discovery.hxx"
#include "gui-update.hxx"
#include "launcher-shortcut.hxx"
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
#include <launcher/launcher-shortcut.hxx>
#include <launcher/shortcut/shortcut-artwork.hxx>
#include <QSaveFile>
#include <QUuid>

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
  proxy_ = settings_.value ("proxy").toString ();
  if (settings_.format () != QSettings::IniFormat)
  {
    detected_games_ = game_discovery::installations (game_discovery::steamRoots ());
    if (!settings_.contains ("gameDirectory") && !QFileInfo (QDir (directory_).filePath ("iw4mp.exe")).isFile () && detected_games_.size () == 1)
    {directory_ = detected_games_.first (); settings_.setValue ("gameDirectory", directory_); settings_.sync ();}
  }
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
  if (busy () || !url.isLocalFile ()) return;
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
  if (busy () || value < 0 || value > 1 || architecture_ == value) return;
  architecture_ = value; refreshState (); saveSettings ();
}
void LauncherController::setLaunchArguments (QString value)
{
  if (busy () || arguments_ == value) return;
  arguments_ = std::move (value); saveSettings ();
}
void LauncherController::setJobs (int value)
{
  if (busy () || value < 1 || value > 99 || jobs_ == value) return;
  jobs_ = value; saveSettings ();
}
void LauncherController::setPrerelease (bool value)
{
  if (busy () || prerelease_ == value) return;
  prerelease_ = value; saveSettings ();
}
void LauncherController::setUpdateBeforePlay (bool value)
{
  if (busy () || update_before_play_ == value) return;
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
void LauncherController::setProxy (QString value)
{
  if (busy ()) return;
  value = value.trimmed ();
  const QUrl url (value);
  if (!value.isEmpty () && (!url.isValid () || url.host ().isEmpty () || url.hasQuery () || url.hasFragment () ||
      (!url.path ().isEmpty () && url.path () != "/") || (url.scheme () != "http" && url.scheme () != "https" && url.scheme () != "socks5")))
  {Q_EMIT attentionNeeded (tr ("Use an HTTP, HTTPS or SOCKS5 proxy URL with a host and optional port.")); return;}
  proxy_ = value; settings_.setValue ("proxy", value); settings_.sync (); Q_EMIT stateChanged ();
}
void LauncherController::setSessionOptions (bool offline, bool forceSteamRuntime, QStringList arguments)
{session_offline_ = offline; force_steam_runtime_ = forceSteamRuntime; session_arguments_ = std::move (arguments);}
void LauncherController::detectGames ()
{
  if (busy ()) return;
  detected_games_ = game_discovery::installations (game_discovery::steamRoots ());
  Q_EMIT stateChanged ();
  if (detected_games_.isEmpty ()) Q_EMIT attentionNeeded (tr ("No Steam installation containing iw4mp.exe was found. You can still choose your game folder using Browse."));
}
void LauncherController::registerProtocol ()
{
  if (busy ()) return;
  try {registerLauncherProtocol (GuiUpdate::executable ()); settings_.setValue ("protocolEnabled", true); settings_.sync (); Q_EMIT attentionNeeded (tr ("iw4x links now open in this launcher."));}
  catch (const std::exception& e) {Q_EMIT attentionNeeded (qt (e.what ()));}
}
void LauncherController::installGameBridge ()
{
  if (busy () || !contains_game_) return;
#ifdef _WIN32
  try
  {
    launcher::installation_guard guard (nativePath (directory_));
    const QString source (QCoreApplication::applicationDirPath () + "/iw4x-launcher-bridge.exe");
    const QString target (QDir (directory_).filePath ("iw4x-launcher.exe"));
    const QString id (QUuid::createUuid ().toString (QUuid::WithoutBraces));
    const QString stage (target + ".new-" + id), backup (target + ".backup-" + id);
    const QFileInfo old (target); const bool existed (old.exists ());
    if (old.isSymLink () || old.isJunction () || old.isDir ()) throw std::runtime_error ("The existing game launcher is a linked file or directory. It was left unchanged.");
    if (!QFile::copy (source, stage)) throw std::runtime_error ("Cannot stage the game update helper. Check your game-folder permissions.");
    QSaveFile pointer (QDir (directory_).filePath (".iw4x-gui-launcher"));
    const auto path (GuiUpdate::executable ().toUtf8 () + '\n');
    if (!pointer.open (QIODevice::WriteOnly) || pointer.write (path) != path.size () || !pointer.commit ())
    {QFile::remove (stage); throw std::runtime_error ("Cannot save the game update helper configuration.");}
    if (existed && !QFile::rename (target, backup))
    {QFile::remove (stage); throw std::runtime_error ("Close the original launcher before installing its game update helper.");}
    if (!QFile::rename (stage, target))
    {if (existed) QFile::rename (backup, target); QFile::remove (stage); throw std::runtime_error ("Cannot install the game update helper. The previous launcher was kept as a backup.");}
    Q_EMIT attentionNeeded (existed ? tr ("Game updates now open this GUI. The previous launcher was backed up at %1.").arg (backup) : tr ("Game updates now open this GUI."));
  }
  catch (const std::exception& e) {Q_EMIT attentionNeeded (qt (e.what ()));}
#else
  Q_EMIT attentionNeeded (tr ("The game update bridge is available in the Windows package. On Linux, use the Steam client shortcuts."));
#endif
}
void LauncherController::addSteamShortcuts ()
{
  if (busy () || !contains_game_) return;
  if (worker_.joinable ()) worker_.join ();
  busy_ = true; recordStatus (tr ("Adding clients to Steam…")); Q_EMIT stateChanged ();
  const auto root (nativePath (directory_)), executable (nativePath (GuiUpdate::executable ()));
  worker_ = std::thread ([this, root, executable]
  {
    QString message;
    try
    {
      launcher::installation_guard guard (root);
      launcher::shortcut_coordinator shortcuts (executable, root);
      std::vector<launcher::shortcut_spec> specs;
      for (const auto arch: {launcher::architecture::x86, launcher::architecture::x64})
      {
        auto spec (shortcuts.spec (arch));
        spec.arguments.insert (spec.arguments.end (), {"--game-dir", launcher::to_utf8 (root), "--no-shortcuts"});
        const auto& art (launcher::artwork_for (arch));
        const auto writeImage ([] (const std::filesystem::path& path, launcher::artwork::image image)
        {
          const auto name (qt (launcher::to_utf8 (path)));
          if (!QDir ().mkpath (QFileInfo (name).absolutePath ())) throw std::runtime_error ("Cannot create shortcut artwork directory.");
          QSaveFile file (name);
          if (!file.open (QIODevice::WriteOnly) || file.write (reinterpret_cast<const char*> (image.data ()), image.size ()) != qint64 (image.size ()) || !file.commit ()) throw std::runtime_error ("Cannot save Steam artwork.");
        });
        writeImage (spec.image, art.icon); writeImage (spec.library.cover, art.cover);
        writeImage (spec.library.wide, art.wide); writeImage (spec.library.hero, art.hero); writeImage (spec.library.logo, art.logo);
        specs.push_back (std::move (spec));
      }
      const auto status (launcher::steam_shortcuts::write (specs, root / "linux" / "companion"));
      const auto label (launcher::to_string (status));
      message = tr ("Steam shortcuts: %1").arg (QString::fromUtf8 (label.data (), label.size ()));
    }
    catch (const std::exception& e) {message = qt (launcher::to_utf8_system_message (e.what ()));}
    QMetaObject::invokeMethod (this, [this, message]
    {if (worker_.joinable ()) worker_.join (); busy_ = false; recordStatus (message); Q_EMIT stateChanged (); Q_EMIT attentionNeeded (message);}, Qt::QueuedConnection);
  });
}
void LauncherController::play () {start (installed_);}
void LauncherController::playOffline ()
{
  if (busy ()) return;
  const bool saved (session_offline_); session_offline_ = true;
  start (true); session_offline_ = saved;
}
void LauncherController::cancelOperation ()
{
  if (!canCancel ()) return;
  cancellation_->store (true);
  recordStatus (tr ("Stopping safely… waiting for the current request to finish.")); Q_EMIT stateChanged ();
}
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
  if (busy ()) return;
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
  request.skip_remote = session_offline_ || (launch && !update_before_play_);
  request.force_steam_runtime = force_steam_runtime_;
  request.sync.jobs = static_cast<std::size_t> (jobs_);
  request.sync.prerelease = prerelease_;
  request.sync.proxy = proxy_.toUtf8 ().toStdString ();
  const auto args (QProcess::splitCommand (arguments_) + session_arguments_);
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
  cancellation_ = std::make_shared<std::atomic_bool> (false);
  request.sync.cancelled = cancellation_;
  retry_launch_ = launch; retry_server_ = server;
  busy_ = true; error_.clear (); messages_.clear (); transfers_.clear ();
  progress_ = 0; progress_text_.clear (); speed_.clear (); eta_.clear ();
  operation_client_ = request.client == launcher::architecture::x86 ? "IW4x (x86)" : "IW4x (mm, x64)";
  recordStatus (tr ("Preparing installation"));
  Q_EMIT stateChanged ();
  Q_EMIT operationStarted ();
  worker_ = std::thread ([this, server, request = std::move (request)] () mutable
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
    const bool cancelled (request.sync.cancelled && request.sync.cancelled->load ());
    QMetaObject::invokeMethod (this, [this, failure, warnings, cancelled, launch = request.launch, server]
    {
      if (worker_.joinable ()) worker_.join ();
      busy_ = false; transfers_.clear (); speed_.clear (); eta_.clear ();
      cancellation_.reset ();
      if (!cancelled && failure.isEmpty () && launch && !server.isEmpty ()) Q_EMIT serverLaunched (server);
      error_ = cancelled ? QString () : failure; progress_ = cancelled ? 0 : failure.isEmpty () ? 1 : progress_;
      progress_text_.clear ();
      recordStatus (cancelled ? tr ("Operation cancelled. You can retry or play your installed copy offline.") : !failure.isEmpty () ? tr ("Operation failed") : launch ? tr ("Game launched") : tr ("Installation up to date"));
      for (const auto& warning: warnings) messages_.append (warning);
      refreshState ();
      Q_EMIT stateChanged ();
      if (!cancelled && !failure.isEmpty ()) Q_EMIT attentionNeeded (failure);
      else if (!cancelled && !warnings.isEmpty ()) Q_EMIT attentionNeeded (warnings.join ('\n'));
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
  if (busy ()) return;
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
  if (busy ()) return;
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
  if (busy () || !contains_game_) return;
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
  if (busy ()) return;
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
  if (busy ()) return;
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
  if (busy () || url.trimmed () == remote_catalog_.url ()) return;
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
  if (busy () || !contains_game_) return;
  try {camo_configurator_.open (directory_, mod_catalog::configurationPath (directory_, id, remote_catalog_.items ()));}
  catch (const std::exception& e) {Q_EMIT attentionNeeded (qt (e.what ()));}
}

QStringList LauncherController::modProfiles () const
{
  const auto profiles (settings_.value (modSettingsKey () + "Profiles").toMap ());
  return profiles.keys ();
}
void LauncherController::saveModProfile (QString name)
{
  if (busy ()) return;
  name = name.trimmed ();
  if (name.isEmpty () || name.size () > 60 || std::any_of (name.begin (), name.end (), [] (QChar c) {return !c.isPrint ();}))
  {Q_EMIT attentionNeeded (tr ("Choose a profile name of 1–60 characters.")); return;}
  auto profiles (settings_.value (modSettingsKey () + "Profiles").toMap ());
  if (profiles.contains (name)) {Q_EMIT attentionNeeded (tr ("That profile name already exists. Delete it first or choose a different name.")); return;}
  if (profiles.size () >= 50) {Q_EMIT attentionNeeded (tr ("You can save up to 50 profiles.")); return;}
  profiles[name] = QVariantMap {{"mod", active_mod_}, {"arguments", arguments_}};
  settings_.setValue (modSettingsKey () + "Profiles", profiles); settings_.sync ();
  mods_message_ = tr ("Profile saved: %1").arg (name); Q_EMIT modsChanged ();
}
void LauncherController::loadModProfile (const QString& name)
{
  if (busy ()) return;
  const auto profiles (settings_.value (modSettingsKey () + "Profiles").toMap ());
  if (!profiles.contains (name)) return;
  const auto profile (profiles.value (name).toMap ());
  const QString mod (profile.value ("mod").toString ());
  refreshMods ();
  bool found (mod.isEmpty ());
  for (const auto& row: mods_) if (row.toMap ().value ("name").toString () == mod && row.toMap ().value ("kind") != "camo-library") found = true;
  if (!found) {Q_EMIT attentionNeeded (tr ("This profile's mod is missing. Install it before applying the profile.")); return;}
  setActiveMod (mod); setLaunchArguments (profile.value ("arguments").toString ());
  mods_message_ = tr ("Profile applied: %1").arg (name); Q_EMIT modsChanged ();
}
void LauncherController::deleteModProfile (const QString& name)
{
  if (busy ()) return;
  auto profiles (settings_.value (modSettingsKey () + "Profiles").toMap ());
  profiles.remove (name); settings_.setValue (modSettingsKey () + "Profiles", profiles); settings_.sync ();
  mods_message_ = tr ("Profile deleted: %1").arg (name); Q_EMIT modsChanged ();
}
