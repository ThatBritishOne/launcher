// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "remote-catalog.hxx"
#include "mod-catalog.hxx"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QEventLoop>
#include <QTimer>
#include <iostream>
#include <stdexcept>

namespace
{
  void require (bool value, const char* message)
  {if (!value) throw std::runtime_error (message);}
  void wait (const std::function<bool()>& ready)
  {
    if (ready ()) return;
    QEventLoop loop; QTimer poll, timeout;
    QObject::connect (&poll, &QTimer::timeout, &loop, [&] {if (ready ()) loop.quit ();});
    QObject::connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.setSingleShot (true); timeout.start (5000); poll.start (5); loop.exec ();
    require (ready (), "Remote catalogue operation timed out");
  }
}
int main (int argc, char** argv)
try
{
  QCoreApplication app (argc, argv);
  QTemporaryDir temporary (QDir::currentPath () + "/remote-catalogue-XXXXXX");
  require (temporary.isValid (), "Cannot create catalogue fixture");
  const QString root (temporary.path () + "/game");
  require (QDir ().mkpath (root), "Cannot create game fixture");
  QFile game (root + "/iw4mp.exe"); require (game.open (QIODevice::WriteOnly), "Cannot create game marker"); game.close ();
  const QByteArray original ("// A remote package fixture\n");
  QByteArray payload (original), response;
  QTcpServer http;
  require (http.listen (QHostAddress::LocalHost), "Cannot listen for catalogue requests");
  const QUrl source ("http://127.0.0.1:" + QString::number (http.serverPort ()) + "/catalog.json");
  QJsonObject entry {{"id", "remote-test"}, {"folder", "remote_test"}, {"name", "Remote Test"}, {"version", "1.0"},
    {"author", "Fixture"}, {"description", "Remote package"}, {"instructions", "Test fixture"}, {"category", "Test"}, {"license", "GPL-3.0-or-later"},
    {"files", QJsonArray {QJsonObject {{"path", "scripts/mp/test.gsc"}, {"url", "files/test.gsc"},
      {"sha256", QString::fromLatin1 (QCryptographicHash::hash (original, QCryptographicHash::Sha256).toHex ())}}}}};
  const auto document ([&] (QJsonObject mod) {return QJsonDocument (QJsonObject {{"schema", 1}, {"mods", QJsonArray {mod}}}).toJson ();});
  response = document (entry);
  bool missing (false);
  QObject::connect (&http, &QTcpServer::newConnection, &app, [&]
  {
    while (auto* socket = http.nextPendingConnection ())
    {
      QObject::connect (socket, &QTcpSocket::readyRead, socket, [&, socket]
      {
        QByteArray request (socket->property ("request").toByteArray () + socket->readAll ());
        socket->setProperty ("request", request);
        if (!request.contains ("\r\n\r\n")) return;
        const bool catalog (request.startsWith ("GET /catalog.json "));
        const auto body (catalog ? response : payload);
        socket->write (QByteArray ("HTTP/1.1 ") + (!catalog && missing ? "404 Not Found" : "200 OK") +
          "\r\nConnection: close\r\nContent-Length: " + QByteArray::number (body.size ()) + "\r\n\r\n" + body);
        socket->disconnectFromHost ();
      });
      QObject::connect (socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
  });
  RemoteCatalog catalog (temporary.path () + "/cache");
  catalog.configure (source.toString ()); catalog.refresh (true); wait ([&] {return !catalog.loading ();});
  require (catalog.items ().size () == 1, "Valid remote catalogue failed");
  require (catalog.items ()[0].toObject ()["files"].toArray ()[0].toObject ()["url"].toString () == source.resolved (QUrl ("files/test.gsc")).toString (), "Relative package URL was not resolved");
  require (mod_catalog::entries (root, catalog.items ()).size () == 1, "Remote catalogue entries were not loaded");
  bool done (false); QString failure;
  catalog.download ("remote-test", [&] (QString directory, QString error)
  {
    failure = error;
    if (error.isEmpty ()) mod_catalog::install (root, "remote-test", catalog.items (), directory);
    done = true;
  });
  wait ([&] {return done;}); require (failure.isEmpty (), "Remote download or installation failed");
  QFile installed (root + "/mods/remote_test/scripts/mp/test.gsc");
  require (installed.open (QIODevice::ReadOnly) && installed.readAll () == original, "Downloaded package changed in transit"); installed.close ();

  // A new catalogue version must not prevent removal of the previously installed version.
  auto newer (entry); newer["version"] = "2.0";
  auto changedFile (entry["files"].toArray ()[0].toObject ()); changedFile["sha256"] = QString (64, '0'); newer["files"] = QJsonArray {changedFile};
  const auto newItems (mod_catalog::parseRemote (document (newer), source));
  require (mod_catalog::entries (root, newItems).last ().toMap ()["managed"].toBool (), "Old installed version was orphaned by catalogue update");
  require (mod_catalog::entries (root, newItems).last ().toMap ()["updateAvailable"].toBool (), "A newer catalogue version was not distinguished from the installed version");
  mod_catalog::uninstall (root, "remote-test", newItems);
  require (!QFile::exists (installed.fileName ()), "Old-version receipt was not used for removal");

  // Transactional updates keep the old package until a complete replacement is ready.
  const QString staged (temporary.path () + "/update-source");
  require (QDir ().mkpath (staged + "/scripts/mp"), "Cannot stage update source");
  const auto put ([] (const QString& path, const QByteArray& bytes)
  {QFile file (path); require (file.open (QIODevice::WriteOnly) && file.write (bytes) == bytes.size (), "Cannot write update fixture");});
  const auto get ([] (const QString& path)
  {QFile file (path); require (file.open (QIODevice::ReadOnly), "Cannot read update fixture"); return file.readAll ();});
  const auto fails ([] (auto action) {try {action ();} catch (const std::exception&) {return true;} return false;});
  put (staged + "/scripts/mp/test.gsc", original);
  mod_catalog::install (root, "remote-test", catalog.items (), staged);
  const QString mod (root + "/mods/remote_test");
  const QByteArray replacement ("// Version 2 replacement\n");
  put (staged + "/next.gsc", replacement);
  auto v2 (entry); v2["version"] = "2.0";
  v2["files"] = QJsonArray {QJsonObject {{"path", "next.gsc"}, {"url", "files/next.gsc"}, {"sha256", QString::fromLatin1 (QCryptographicHash::hash (replacement, QCryptographicHash::Sha256).toHex ())}}};
  const auto updateItems (mod_catalog::parseRemote (document (v2), source));
  put (installed.fileName (), "// User modification");
  require (fails ([&] {mod_catalog::update (root, "remote-test", updateItems, staged);}) && get (installed.fileName ()) == "// User modification", "Update overwrote edited mod files");
  put (installed.fileName (), original);
  put (staged + "/next.gsc", "corrupt");
  require (fails ([&] {mod_catalog::update (root, "remote-test", updateItems, staged);}) && get (installed.fileName ()) == original, "Bad update changed the installed version");
  put (staged + "/next.gsc", replacement);
  put (mod + "/next.gsc", "User-owned conflicting file");
  require (fails ([&] {mod_catalog::update (root, "remote-test", updateItems, staged);}) && get (mod + "/next.gsc") == "User-owned conflicting file", "Update replaced a user-owned conflicting file");
  require (QFile::remove (mod + "/next.gsc"), "Cannot clean conflict fixture");
  put (mod + "/my-settings.cfg", "user preferences");
  mod_catalog::update (root, "remote-test", updateItems, staged);
  require (!QFile::exists (installed.fileName ()) && get (mod + "/next.gsc") == replacement && get (mod + "/my-settings.cfg") == "user preferences", "Update did not replace owned files and preserve user additions");
  require (mod_catalog::entries (root, updateItems).last ().toMap ()["installedVersion"] == "2.0" && !mod_catalog::entries (root, updateItems).last ().toMap ()["updateAvailable"].toBool (), "Updated receipt still reports an old version");
  require (QDir (root + "/mods").entryList ({".launcher-update-*.json", ".launcher-backup-*"}, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty (), "Successful update left a transaction behind");

  // Emulate a process exit between renaming the old folder and promoting the new one.
  const QString backup (".launcher-backup-remote_test-fixture"), pending (".launcher-stage-fixture");
  require (QDir ().rename (mod, root + "/mods/" + backup) && QDir ().mkpath (root + "/mods/" + pending), "Cannot stage interrupted update");
  const QString journal (root + "/mods/.launcher-update-remote_test.json");
  const auto journalData (QJsonDocument (QJsonObject {{"schema", 1}, {"folder", "remote_test"}, {"backup", backup}, {"stage", pending}}).toJson ());
  put (journal, journalData);
  require (!mod_catalog::recover (root).isEmpty () && get (mod + "/next.gsc") == replacement && get (mod + "/my-settings.cfg") == "user preferences" && !QFile::exists (journal), "Interrupted update was not restored");
  require (QDir ().rmdir (root + "/mods/" + pending), "Cannot clean preserved staging directory");
  require (QFile::remove (mod + "/my-settings.cfg"), "Cannot clean preserved user settings");
  mod_catalog::uninstall (root, "remote-test", updateItems);

  payload = "tampered"; done = false;
  catalog.download ("remote-test", [&] (QString directory, QString error) {require (directory.isEmpty (), "Corrupt download was exposed for installation"); failure = error; done = true;});
  wait ([&] {return done;}); require (!failure.isEmpty () && !QDir (root + "/mods/remote_test").exists (), "Corrupt package was accepted");
  payload = original; missing = true; done = false;
  catalog.download ("remote-test", [&] (QString, QString error) {failure = error; done = true;});
  wait ([&] {return done;}); require (!failure.isEmpty (), "HTTP error was treated as package content"); missing = false;
  done = false;
  catalog.download ("remote-test", [&] (QString, QString error) {failure = error; done = true;}); catalog.cancel ();
  wait ([&] {return done;}); require (!failure.isEmpty () && !catalog.downloading (), "Download cancellation did not finish");

  const auto rejects ([&] (QJsonObject bad)
  {try {mod_catalog::parseRemote (document (bad), source);} catch (const std::exception&) {return true;} return false;});
  auto bad (entry); auto badFile (entry["files"].toArray ()[0].toObject ()); badFile["path"] = "../escape.gsc"; bad["files"] = QJsonArray {badFile};
  require (rejects (bad), "Remote path traversal was accepted");
  badFile["path"] = "con.gsc"; bad["files"] = QJsonArray {badFile}; require (rejects (bad), "Windows device filename was accepted");
  badFile["path"] = "valid.gsc"; badFile["url"] = "http://example.org/file"; bad["files"] = QJsonArray {badFile}; require (rejects (bad), "Insecure remote URL was accepted");
  badFile["url"] = "file:///private/file"; bad["files"] = QJsonArray {badFile}; require (rejects (bad), "Local file URL was accepted");
  response = "{\"schema\":999,\"mods\":[]}";
  catalog.refresh (true); wait ([&] {return !catalog.loading ();});
  require (catalog.items ().size () == 1 && catalog.status ().contains ("saved"), "Bad refresh replaced the last valid catalogue");
  RemoteCatalog offline (temporary.path () + "/cache"); offline.configure (source.toString ());
  require (offline.items ().size () == 1, "Catalogue cache did not survive a restart");
  http.close (); offline.refresh (true); wait ([&] {return !offline.loading ();});
  require (offline.items ().size () == 1 && offline.status ().contains ("saved"), "Network failure discarded cached catalogue");
  offline.configure (source.resolved (QUrl ("different.json")).toString ());
  require (offline.items ().isEmpty (), "Different catalogue URL inherited another source's cache");
  std::cout << "Remote catalogue, cache, package and integrity checks passed\n";
}
catch (const std::exception& error) {std::cerr << error.what () << '\n'; return 1;}
