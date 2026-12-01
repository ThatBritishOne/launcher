// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "controller.hxx"
#include "mod-catalog.hxx"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <launcher/launcher-service.hxx>
#include <launcher/launcher-cache.hxx>
#include <launcher/launcher-download.hxx>
#include <launcher/launcher-utility.hxx>
#include <miniz.h>
#include <atomic>
#include <fstream>
#include <iostream>

namespace
{
  void require (bool condition, const char* message)
  {if (!condition) throw std::runtime_error (message);}
  std::filesystem::path native (const QString& path)
  {
#ifdef _WIN32
    return std::filesystem::path (path.toStdWString ());
#else
    return std::filesystem::path (path.toUtf8 ().constData ());
#endif
  }
  void write (const QString& path, const QByteArray& bytes)
  {
    QFile file (path);
    require (file.open (QIODevice::WriteOnly), "cannot create fixture file");
    require (file.write (bytes) == bytes.size (), "cannot write fixture file");
  }
  QByteArray read (const QString& path)
  {
    QFile file (path);
    if (!file.open (QIODevice::ReadOnly))
      throw std::runtime_error ("cannot read fixture file: " + path.toStdString ());
    return file.readAll ();
  }
  bool waitFor (const std::function<bool ()>& predicate)
  {
    if (predicate ()) return true;
    QEventLoop loop;
    QTimer poll, timeout;
    QObject::connect (&poll, &QTimer::timeout, &loop, [&] {if (predicate ()) loop.quit ();});
    QObject::connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    poll.start (10); timeout.setSingleShot (true); timeout.start (10000);
    loop.exec ();
    return predicate ();
  }
}

int main (int argc, char* argv[])
try
{
  QCoreApplication app (argc, argv);
  QTemporaryDir temporary (QDir::currentPath () + "/session fixture-XXXXXX");
  require (temporary.isValid (), "cannot create fixture directory");
  QSettings::setDefaultFormat (QSettings::IniFormat);
  QSettings::setPath (QSettings::IniFormat, QSettings::UserScope, temporary.path () + "/settings");
  const QSettings isolated (QSettings::defaultFormat (), QSettings::UserScope, "IW4x", "LauncherGUI");
  require (QDir::fromNativeSeparators (isolated.fileName ()).startsWith (temporary.path () + "/settings/"), "test settings were not isolated");
  {
    LauncherController defaults;
    require (defaults.modCatalogueUrl () == "https://raw.githubusercontent.com/ThatBritishOne/iw4x-mod-catalogue/main/catalog.json", "default catalogue URL was not preset");
  }
  const QString root (temporary.path () + "/game");
  require (QDir ().mkpath (root), "cannot create game fixture");
  write (root + "/iw4mp.exe", "steam-game-fixture");
  const auto originalCwd (std::filesystem::current_path ());

  // Both consumers must be excluded by the same installation lock.
  {
    launcher::installation_guard first (native (root));
    bool blocked (false);
    try {launcher::installation_guard second (native (root));}
    catch (const std::exception&) {blocked = true;}
    require (blocked, "overlapping installation was not blocked");
  }
  {launcher::installation_guard released (native (root));}

  // Invalid roots fail before cache creation or any network access.
  {
    boost::asio::io_context io;
    launcher::progress_coordinator progress (io, [] (auto) {});
    launcher::run_request request;
    request.root = native (temporary.path ());
    std::exception_ptr error;
    boost::asio::co_spawn (io, launcher::run_installation (io, request, progress),
      [&] (std::exception_ptr ep, auto) {error = ep;});
    io.run ();
    require (error != nullptr && !QDir (temporary.path () + "/cache").exists (), "invalid directory was mutated");
  }

  // Apply real staged downloads and an archive over a local HTTP fixture.
  {
    boost::asio::io_context io;
    launcher::progress_coordinator progress (io, [] (auto) {});
    launcher::run_request request; request.root = native (root);
    request.sync.cancelled = std::make_shared<std::atomic_bool> (true);
    std::exception_ptr error;
    boost::asio::co_spawn (io, launcher::run_installation (io, request, progress),
      [&] (std::exception_ptr ep, auto) {error = ep;});
    io.run ();
    require (error != nullptr && !QDir (root + "/cache").exists (), "cancelled operation created a cache or continued updating");
  }
  const QByteArray payload ("local installation payload");
  mz_zip_archive zip {};
  require (mz_zip_writer_init_heap (&zip, 0, 0), "cannot create zip fixture");
  require (mz_zip_writer_add_mem (&zip, "zone/fixture.txt", payload.data (), payload.size (), MZ_DEFAULT_COMPRESSION), "cannot populate zip fixture");
  void* zipped (nullptr);
  size_t zippedSize (0);
  require (mz_zip_writer_finalize_heap_archive (&zip, &zipped, &zippedSize), "cannot finish zip fixture");
  const QByteArray archive (static_cast<const char*> (zipped), zippedSize);
  mz_zip_writer_end (&zip);
  mz_free (zipped);
  QByteArray catalogueFixture, modPayload (payload);
  QTcpServer http;
  require (http.listen (QHostAddress::LocalHost), "cannot listen for local downloads");
  QObject::connect (&http, &QTcpServer::newConnection, &app, [&]
  {
    while (auto* socket = http.nextPendingConnection ())
    {
      QObject::connect (socket, &QTcpSocket::readyRead, socket, [&, socket]
      {
        const auto request (socket->readAll ());
        const QByteArray bytes (request.contains ("/mod-catalog.json") ? catalogueFixture : request.contains ("/archive") ? archive : request.contains ("/remote-file") ? modPayload : payload);
        QTimer::singleShot (150, socket, [socket, bytes]
        {
          socket->write ("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number (bytes.size ()) + "\r\nConnection: close\r\n\r\n" + bytes);
          socket->disconnectFromHost ();
        });
      });
      QObject::connect (socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
  });
  std::atomic<bool> finished {false}, observed {false}, extracted {false};
  std::exception_ptr workerError;
  std::thread worker ([&]
  {
    try
    {
      boost::asio::io_context io;
      launcher::progress_coordinator progress (io, [&] (auto context)
      {if (!context.items.empty ()) observed = true;});
      progress.set_status_callback ([&] (const std::string& status, auto, auto)
      {if (status.starts_with ("Extracting")) extracted = true;});
      launcher::download_coordinator downloads (io, 2);
      launcher::cache_coordinator cache (native (root));
      const std::string url ("http://127.0.0.1:" + std::to_string (http.serverPort ()));
      launcher::manifest manifest;
      launcher::manifest_archive item;
      item.name = "fixture.zip"; item.url = url + "/archive"; item.size = archive.size ();
      manifest.archives.push_back (item);
      std::vector<launcher::reconcile_item> plan;
      plan.emplace_back (launcher::reconcile_action::download, launcher::to_utf8 (native (root) / "iw4x.exe"), url + "/file", "", payload.size (), launcher::component_type::client, "fixture-v1");
      plan.emplace_back (launcher::reconcile_action::download, launcher::to_utf8 (native (root) / "fixture.zip"), url + "/archive", "", archive.size (), launcher::component_type::rawfiles, "fixture-v1");
      boost::asio::co_spawn (io, launcher::execute_plan (io, downloads, progress, cache, plan, manifest, native (root)),
        [&] (std::exception_ptr ep) {workerError = ep;});
      io.run ();
      if (!workerError) cache.stamp (launcher::component_type::client, "fixture-v1");
    }
    catch (...) {workerError = std::current_exception ();}
    finished = true;
  });
  const bool completed (waitFor ([&] {return finished.load ();}));
  worker.join ();
  require (completed, "local installation timed out");
  if (workerError) std::rethrow_exception (workerError);
  require (observed && extracted, "headless transfer/extraction events were not emitted");
  require (read (root + "/iw4x.exe") == payload && read (root + "/zone/iw4x/x86/fixture.txt") == payload, "download or extraction content differed");
  require (!QFile::exists (root + "/fixture.zip"), "staged archive was left installed");
  require (std::filesystem::current_path () == originalCwd, "shared service changed the process cwd");

  // Exercise the installer against temporary package files, without bundled mods.
  {
    const auto rejects ([] (auto operation)
    {try {operation ();} catch (const std::exception&) {return true;} return false;});
    require (mod_catalog::entries (root).isEmpty (), "A mod was bundled with the launcher");
    const QString packageSource (temporary.path () + "/package-source");
    require (QDir ().mkpath (packageSource + "/scripts/mp"), "cannot stage package fixture");
    const QByteArray fixturePayload ("// Catalogue fixture\n");
    write (packageSource + "/scripts/mp/fixture.gsc", fixturePayload);
    const QJsonArray fixtureCatalog {QJsonObject {{"id", "package-fixture"}, {"folder", "package_fixture"}, {"name", "Package Fixture"}, {"version", "1.0"},
      {"files", QJsonArray {QJsonObject {{"path", "scripts/mp/fixture.gsc"}, {"sha256", QString::fromLatin1 (QCryptographicHash::hash (fixturePayload, QCryptographicHash::Sha256).toHex ())}}}}}};

    require (rejects ([&] {mod_catalog::install (root, "../outside");}), "unknown package was accepted");
    mod_catalog::install (root, "package-fixture", fixtureCatalog, packageSource);
    const QString script (root + "/mods/package_fixture/scripts/mp/fixture.gsc");
    const auto original (read (script));
    require (original == fixturePayload && mod_catalog::entries (root, fixtureCatalog)[0].toMap ().value ("managed").toBool (), "catalogue package was not installed and receipted");
    require (rejects ([&] {mod_catalog::install (root, "package-fixture", fixtureCatalog, packageSource);}) && read (script) == original, "duplicate installation overwrote a mod");
    write (script, original + "// user edit\n");
    require (rejects ([&] {mod_catalog::uninstall (root, "package-fixture", fixtureCatalog);}) && QFile::exists (script), "uninstall removed a modified mod");
    write (script, original);
    const QString extra (root + "/mods/package_fixture/my-settings.cfg");
    write (extra, "keep this");
    require (rejects ([&] {mod_catalog::uninstall (root, "package-fixture", fixtureCatalog);}) && read (extra) == "keep this", "uninstall removed additional user files");
    require (QFile::remove (extra), "cannot clean extra fixture file");
    mod_catalog::uninstall (root, "package-fixture", fixtureCatalog);
    require (!QFileInfo::exists (root + "/mods/package_fixture"), "uninstall left the managed folder behind");
    require (QDir ().mkpath (root + "/mods/package_fixture"), "cannot create unmanaged mod fixture");
    write (root + "/mods/package_fixture/keep.txt", "unmanaged");
    require (rejects ([&] {mod_catalog::uninstall (root, "package-fixture", fixtureCatalog);}) && rejects ([&] {mod_catalog::install (root, "package-fixture", fixtureCatalog, packageSource);}), "catalogue changed an unmanaged folder");
    require (QFile::remove (root + "/mods/package_fixture/keep.txt") && QDir ().rmdir (root + "/mods/package_fixture"), "cannot clean unmanaged fixture");
#ifdef _WIN32
    const QString caseRoot (temporary.path () + "/mixed-case game");
    require (QDir ().mkpath (caseRoot + "/MODS"), "cannot create mixed-case mods fixture");
    write (caseRoot + "/iw4mp.exe", "fixture");
    mod_catalog::install (caseRoot, "package-fixture", fixtureCatalog, packageSource);
    mod_catalog::uninstall (caseRoot, "package-fixture", fixtureCatalog);
    require (!QFileInfo::exists (caseRoot + "/MODS/package_fixture"), "case-insensitive mods directory was not handled");
#endif
  }

  require (QDir ().mkpath (root + "/mods/Another mod") && QDir ().mkpath (root + "/mods/test_mod") &&
           QDir ().mkpath (root + "/mods/unsafe+exec"), "cannot stage mods");
  write (root + "/mods/not_a_directory", "fixture");
  // Preferences persist without creating files in an unrecognised game root.
  {
    LauncherController controller;
    controller.inspectDirectory (QUrl::fromLocalFile (root));
    controller.setArchitecture (0);
    require (controller.containsGame () && controller.clientInstalled () && controller.clientVersion () == "fixture-v1", "backend installation state was not exposed");
    require (controller.mods ().size () == 2, "mod discovery included unsafe names or regular files");
    controller.setActiveMod ("Another mod");
    controller.setActiveMod ("../outside");
    require (controller.activeMod () == "Another mod", "invalid mod replaced selection");
    controller.setArchitecture (1); controller.setJobs (4);
    controller.setHomeMap ("mp_terminal");
    controller.setHomeMap ("../invalid");
    require (controller.homeMap () == "mp_terminal", "invalid map selection was accepted");
    controller.setPrerelease (true); controller.setUpdateBeforePlay (false);
    controller.setLaunchArguments ("--probe \"" + temporary.path () + "/marker.json\" \"argument with spaces\"");
  }
  LauncherController controller;
  require (controller.architecture () == 1 && controller.jobs () == 4 && controller.prerelease () && !controller.updateBeforePlay (), "settings did not survive controller recreation");
  require (controller.homeMap () == "mp_terminal", "home map did not persist");
  require (controller.gameDirectory () == root && controller.launchArguments ().contains ("argument with spaces"), "directory or launch arguments did not persist");
  require (controller.activeMod () == "Another mod", "mod selection did not persist");
  const QString otherRoot (temporary.path () + "/other game");
  require (QDir ().mkpath (otherRoot), "cannot create second game directory");
  write (otherRoot + "/iw4mp.exe", "fixture");
  controller.inspectDirectory (QUrl::fromLocalFile (otherRoot));
  require (controller.activeMod ().isEmpty () && controller.mods ().isEmpty (), "mod selection leaked between installations");
  controller.inspectDirectory (QUrl::fromLocalFile (root));
  require (controller.activeMod () == "Another mod", "changing directories lost original mod selection");
  controller.setActiveMod ("");
  require (controller.activeMod ().isEmpty () && QDir (root + "/mods/Another mod").exists (), "disabling a mod changed files");
  controller.setActiveMod ("test_mod");
  require (QDir ().rmdir (root + "/mods/test_mod"), "cannot remove fixture mod");
  controller.refreshMods ();
  require (controller.activeMod ().isEmpty () && !controller.modsMessage ().isEmpty (), "removed mod stayed enabled");
  controller.setActiveMod ("Another mod");
  int attention (0);
  QObject::connect (&controller, &LauncherController::attentionNeeded, &app, [&] (const QString&) {++attention;});
  controller.joinServer ("127.0.0.1:28960;quit");
  require (attention == 1 && !controller.busy (), "unsafe server address reached the operation");

#ifdef _WIN32
  // The copied probe verifies real native process spawning, argv and cwd.
  const QString marker (temporary.path () + "/marker.json");
  write (root + "/iw4x (mm).exe", "not an executable");
  controller.setArchitecture (0); controller.setArchitecture (1);
  controller.play ();
  require (controller.busy (), "operation did not start asynchronously");
  controller.setJobs (20);
  require (controller.jobs () == 4, "settings changed during an operation");
  controller.setActiveMod ("");
  require (controller.activeMod () == "Another mod", "mod selection changed during a launch");
  require (waitFor ([&] {return !controller.busy ();}), "failed launch never completed");
  require (!controller.error ().isEmpty (), "invalid executable did not report an error");
  const QString probeExecutable (app.applicationDirPath () + "/launch-probe.exe");
  require (QFile::remove (root + "/iw4x (mm).exe") && QFile::copy (probeExecutable, root + "/iw4x (mm).exe"), "cannot stage x64 probe");
  controller.retry ();
  require (waitFor ([&] {return !controller.busy ();}), "retry never completed");
  if (!controller.error ().isEmpty ()) throw std::runtime_error ("retry did not recover: " + controller.error ().toStdString ());
  if (!waitFor ([&] {return QFile::exists (marker);}))
    throw std::runtime_error ("launched probe did not write marker " + marker.toStdString () + "; arguments: " + controller.launchArguments ().toStdString () + "; trace: " + read (root + "/probe-launches.log").toStdString ());
  auto probe (QJsonDocument::fromJson (read (marker)).object ());
  require (QDir::fromNativeSeparators (probe.value ("cwd").toString ()) == root && probe.value ("arguments").toArray ()[3].toString () == "argument with spaces", "native launch lost cwd or argument boundaries");
  auto launchArgs (probe.value ("arguments").toArray ());
  require (launchArgs[launchArgs.size () - 2].toString () == "fs_game" && launchArgs.last ().toString () == "mods/Another mod", "selected mod was not passed as a single argument");
  controller.setActiveMod (""); QFile::remove (marker); controller.play ();
  require (waitFor ([&] {return !controller.busy ();}) && controller.error ().isEmpty () && waitFor ([&] {return QFile::exists (marker);}), "unmodded launch failed");
  launchArgs = QJsonDocument::fromJson (read (marker)).object ().value ("arguments").toArray ();
  require (launchArgs[launchArgs.size () - 2].toString () == "fs_game" && launchArgs.last ().toString ().isEmpty (), "disabling a mod did not clear fs_game");
  controller.setActiveMod ("Another mod");
  require (QFile::remove (root + "/iw4x.exe") && QFile::copy (probeExecutable, root + "/iw4x.exe"), "cannot stage x86 probe");
  QFile::remove (marker);
  controller.joinServer ("127.0.0.1:28960");
  require (controller.busy (), "server Join did not start an operation");
  require (waitFor ([&] {return !controller.busy ();}) && controller.error ().isEmpty (), "direct server join failed");
  if (!waitFor ([&] {return QFile::exists (marker);}))
    throw std::runtime_error ("join probe never started; trace: " + read (root + "/probe-launches.log").toStdString ());
  probe = QJsonDocument::fromJson (read (marker)).object ();
  require (probe.value ("arguments").toArray ().last ().toString () == "iw4x://127.0.0.1:28960" && controller.architecture () == 1, "join did not use x86 or changed the saved preference");
  launchArgs = probe.value ("arguments").toArray ();
  require (launchArgs[launchArgs.size () - 3].toString () == "fs_game" && launchArgs[launchArgs.size () - 2].toString ().isEmpty () && controller.activeMod () == "Another mod", "server join inherited or erased the local mod selection");
  const QString catalogueUrl ("http://127.0.0.1:" + QString::number (http.serverPort ()) + "/mod-catalog.json");
  const QJsonObject remoteEntry {{"id", "remote-fixture"}, {"folder", "remote_fixture"}, {"name", "Remote Fixture"},
    {"version", "1.0"}, {"author", "Test"}, {"description", "Test package"}, {"instructions", "Test"}, {"category", "Test"}, {"license", "GPL-3.0-or-later"},
    {"files", QJsonArray {QJsonObject {{"path", "fixture.txt"}, {"url", "remote-file"}, {"sha256", QString::fromLatin1 (QCryptographicHash::hash (payload, QCryptographicHash::Sha256).toHex ())}}}}};
  catalogueFixture = QJsonDocument (QJsonObject {{"schema", 1}, {"mods", QJsonArray {remoteEntry}}}).toJson ();
  controller.setModCatalogueUrl (catalogueUrl);
  require (waitFor ([&] {return !controller.modCatalogueLoading ();}) && controller.modCatalog ().size () == 1, "controller did not refresh remote catalogue");
  {
    LauncherController recreated;
    require (recreated.modCatalogueUrl () == catalogueUrl && recreated.modCatalog ().size () == 1, "remote URL or cached catalogue did not survive recreation");
  }
  controller.installCatalogMod ("remote-fixture");
  require (controller.busy (), "remote package download did not mark the controller busy");
  require (waitFor ([&] {return !controller.busy ();}) && read (root + "/mods/remote_fixture/fixture.txt") == payload, "controller remote install failed");
  bool installedCatalogueMod (false);
  for (const auto& value: controller.mods ())
  {
    const auto row (value.toMap ());
    if (row.value ("catalogId") == "remote-fixture")
      installedCatalogueMod = row.value ("displayName") == "Remote Fixture" && row.value ("managed").toBool ();
  }
  require (installedCatalogueMod, "catalogue installation was missing from Installed");
  auto camoEntry (remoteEntry);
  camoEntry["kind"] = "camo-library"; camoEntry["id"] = "camo-fixture";
  camoEntry["folder"] = "camo_fixture"; camoEntry["name"] = "Camo Fixture";
  auto camoFile (remoteEntry["files"].toArray ()[0].toObject ()); camoFile["path"] = "library.iwd";
  camoEntry["files"] = QJsonArray {camoFile};
  require (QDir ().mkpath (root + "/camo-packs/camo_fixture"), "cannot stage installed camo fixture");
  write (root + "/camo-packs/camo_fixture/.launcher-mod.json", QJsonDocument (camoEntry).toJson ());
  catalogueFixture = QJsonDocument (QJsonObject {{"schema", 2}, {"mods", QJsonArray {remoteEntry, camoEntry}}}).toJson ();
  controller.refreshCatalogue (true);
  require (waitFor ([&] {return !controller.modCatalogueLoading ();}), "camo catalogue refresh timed out");
  bool installedCamo (false);
  for (const auto& value: controller.mods ())
  {
    const auto row (value.toMap ());
    if (row.value ("catalogId") == "camo-fixture")
      installedCamo = row.value ("kind") == "camo-library" && row.value ("path") == "camo-packs/camo_fixture";
  }
  require (installedCamo, "installed camo library was missing from Installed");
  controller.setActiveMod ("camo_fixture");
  require (controller.activeMod () != "camo_fixture", "camo library was selected as a full mod");
  require (QFile::remove (root + "/camo-packs/camo_fixture/.launcher-mod.json") && QDir ().rmdir (root + "/camo-packs/camo_fixture"), "cannot remove camo fixture");
  controller.refreshMods ();
  for (const auto& value: controller.mods ())
    require (value.toMap ().value ("catalogId") != "camo-fixture", "removed camo library remained in Installed");
  controller.setActiveMod ("remote_fixture"); QFile::remove (marker); controller.play ();
  require (waitFor ([&] {return !controller.busy ();}) && controller.error ().isEmpty () && waitFor ([&] {return QFile::exists (marker);}), "remote mod probe launch failed");
  launchArgs = QJsonDocument::fromJson (read (marker)).object ().value ("arguments").toArray ();
  require (launchArgs.last ().toString () == "mods/remote_fixture", "remote package was not selected for launch");
  modPayload = "Updated remote package";
  auto updatedRemote (remoteEntry); updatedRemote["version"] = "2.0";
  auto updatedFile (remoteEntry["files"].toArray ()[0].toObject ());
  updatedFile["sha256"] = QString::fromLatin1 (QCryptographicHash::hash (modPayload, QCryptographicHash::Sha256).toHex ());
  updatedRemote["files"] = QJsonArray {updatedFile};
  catalogueFixture = QJsonDocument (QJsonObject {{"schema", 1}, {"mods", QJsonArray {updatedRemote}}}).toJson ();
  controller.refreshCatalogue (true);
  require (waitFor ([&] {return !controller.modCatalogueLoading ();}), "Update catalogue refresh timed out");
  controller.updateCatalogMod ("remote-fixture");
  require (controller.busy () && waitFor ([&] {return !controller.busy ();}) && read (root + "/mods/remote_fixture/fixture.txt") == modPayload && controller.activeMod () == "remote_fixture", "Controller update failed or lost the enabled selection");
  controller.setLaunchArguments ("+set com_maxfps 144");
  controller.saveModProfile ("Fixture setup");
  controller.setActiveMod (""); controller.setLaunchArguments ("");
  controller.loadModProfile ("Fixture setup");
  require (controller.activeMod () == "remote_fixture" && controller.launchArguments () == "+set com_maxfps 144", "mod profile did not restore the selection and arguments");
  {LauncherController restored; require (restored.modProfiles ().contains ("Fixture setup"), "mod profiles did not persist");}
  controller.deleteModProfile ("Fixture setup");
  require (!controller.modProfiles ().contains ("Fixture setup"), "mod profile deletion failed");
  controller.setLaunchArguments ("");
  const QString recoveryBackup (root + "/mods/.launcher-backup-remote_fixture-restart");
  require (QDir ().rename (root + "/mods/remote_fixture", recoveryBackup), "cannot stage controller recovery fixture");
  write (root + "/mods/.launcher-update-remote_fixture.json", QJsonDocument (QJsonObject {{"schema", 1}, {"folder", "remote_fixture"}, {"backup", ".launcher-backup-remote_fixture-restart"}, {"stage", ".launcher-stage-restart"}}).toJson ());
  {
    LauncherController recovered;
    require (recovered.activeMod () == "remote_fixture" && read (root + "/mods/remote_fixture/fixture.txt") == modPayload && !recovered.modsMessage ().isEmpty (), "startup recovery lost the mod or its enabled selection");
  }
  controller.uninstallCatalogMod ("remote-fixture");
  require (controller.activeMod ().isEmpty () && !QFile::exists (root + "/mods/remote_fixture/fixture.txt"), "controller remote uninstall failed");
  controller.installCatalogMod ("remote-fixture"); controller.cancelModDownload ();
  require (waitFor ([&] {return !controller.busy ();}) && !QFile::exists (root + "/mods/remote_fixture/fixture.txt"), "cancelled controller download left an installation behind");
  controller.setModCatalogueUrl ("");
  controller.setLaunchArguments ("+set fs_game mods/other");
  const int beforeConflict (attention);
  controller.play ();
  require (!controller.busy () && attention == beforeConflict + 1, "conflicting manual mod arguments were launched");
  controller.setLaunchArguments ("--fail");
  controller.play ();
  require (waitFor ([&] {return !controller.busy ();}) && controller.error ().contains ("code 7"), "immediate client exit was reported as a successful launch");
#endif
  std::cout << "Session, progress, settings and launch checks passed\n";
}
catch (const std::exception& error)
{
  std::cerr << error.what () << '\n';
  return 1;
}
