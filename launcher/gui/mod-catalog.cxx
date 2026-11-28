// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mod-catalog.hxx"
#include "camo-library.hxx"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>
#include <QMap>
#include <stdexcept>

namespace
{
  void require (bool ok, const char* message)
  {if (!ok) throw std::runtime_error (message);}
  QByteArray read (const QString& path)
  {
    QFile file (path);
    require (file.open (QIODevice::ReadOnly), "Cannot read a mod package file.");
    return file.readAll ();
  }
  QByteArray digest (const QByteArray& data)
  {return QCryptographicHash::hash (data, QCryptographicHash::Sha256).toHex ();}
  bool samePath (const QString& a, const QString& b)
  {
#ifdef _WIN32
    return a.compare (b, Qt::CaseInsensitive) == 0;
#else
    return a == b;
#endif
  }
  bool safePath (const QString& path)
  {
    static const QRegularExpression safe ("^[A-Za-z0-9_./-]+$");
    if (!safe.match (path).hasMatch () || QDir::isAbsolutePath (path)) return false;
    for (const auto& part: path.split ('/'))
      if (part.isEmpty () || part == "." || part == ".." || part.startsWith ('.')) return false;
    return true;
  }
  QJsonObject package (const QString& id, const QJsonArray& remote)
  {
    for (const auto& item: remote)
    {
      const auto entry (item.toObject ());
      if (entry["id"].toString () != id) continue;
      const auto folder (entry["folder"].toString ());
      require (safePath (folder) && !folder.contains ('/'), "Invalid mod folder.");
      return entry;
    }
    throw std::runtime_error ("This mod is not in the catalogue.");
  }
  // Use canonical direct-child paths and reject links, including Windows junctions.
  QString modsRoot (const QString& game, bool create, const QString& subdir = "mods")
  {
    const QString root (QFileInfo (game).canonicalFilePath ());
    require (!root.isEmpty () && QFileInfo (root + "/iw4mp.exe").isFile (), "Select a valid game installation first.");
    QFileInfo folder (root + "/" + subdir);
    require (!folder.isSymLink () && !folder.isJunction (), "The mods folder must not be a linked directory.");
    if (create) require (QDir ().mkpath (folder.absoluteFilePath ()), "Cannot create the mods folder.");
    if (folder.exists ())
      require (folder.isDir () && samePath (folder.canonicalFilePath (), root + "/" + subdir), "Invalid mods directory.");
    return root + "/" + subdir;
  }
  bool managed (const QString& path, const QJsonObject& entry)
  {
    const QFileInfo folder (path), marker (path + "/.launcher-mod.json");
    if (!folder.isDir () || folder.isSymLink () || folder.isJunction () || marker.isSymLink () || !marker.isFile ()) return false;
    const auto receipt (QJsonDocument::fromJson (read (marker.absoluteFilePath ())).object ());
    return receipt["id"] == entry["id"] && receipt["folder"] == entry["folder"] &&
      receipt["version"].isString () && !receipt["files"].toArray ().isEmpty ();
  }
  void write (const QString& path, const QByteArray& data)
  {
    require (QDir ().mkpath (QFileInfo (path).absolutePath ()), "Cannot create a mod package directory.");
    QSaveFile file (path);
    require (file.open (QIODevice::WriteOnly) && file.write (data) == data.size () && file.commit (), "Cannot write a mod package file.");
  }

  QMap<QString, QByteArray> snapshot (const QString& directory)
  {
    QMap<QString, QByteArray> result;
    QDirIterator scan (directory, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (scan.hasNext ())
    {
      scan.next (); const auto info (scan.fileInfo ());
      require (!info.isSymLink () && !info.isJunction (), "The mod contains linked files. Nothing was changed.");
      if (info.isDir ()) continue;
      require (info.isFile (), "The mod contains unsupported files. Nothing was changed.");
      result.insert (QDir (directory).relativeFilePath (info.absoluteFilePath ()), digest (read (info.absoluteFilePath ())));
    }
    return result;
  }
  QMap<QString, QByteArray> ownedFiles (const QJsonObject& receipt)
  {
    QMap<QString, QByteArray> result;
    QStringList names;
    for (const auto& value: receipt["files"].toArray ())
    {
      const auto file (value.toObject ()); const QString name (file["path"].toString ());
      require (safePath (name) && !names.contains (name.toCaseFolded ()) &&
        QRegularExpression ("^[a-f0-9]{64}$").match (file["sha256"].toString ()).hasMatch (), "Invalid installed mod receipt.");
      names.append (name.toCaseFolded ()); result.insert (name, file["sha256"].toString ().toLatin1 ());
    }
    require (!result.isEmpty (), "The installed mod has no file receipt.");
    return result;
  }
  void stagePackage (const QJsonObject& entry, const QString& downloaded, const QString& stage)
  {
    require (!downloaded.isEmpty (), "Download the mod package before installing it.");
    for (const auto& value: entry["files"].toArray ())
    {
      const auto file (value.toObject ()); const QString path (file["path"].toString ());
      require (safePath (path), "Invalid mod package file path.");
      const auto data (read (downloaded + "/" + path));
      require (digest (data) == file["sha256"].toString ().toLatin1 (), "Mod package checksum verification failed.");
      write (stage + "/" + path, data);
    }
    write (stage + "/.launcher-mod.json", QJsonDocument (entry).toJson ());
  }
}

QVariantList mod_catalog::entries (const QString& game, const QJsonArray& remote)
{
  QVariantList result;
  for (const auto& item: remote)
  {
    const auto entry (item.toObject ());
    auto row (entry.toVariantMap ());
    const QString path (QDir (game).filePath ((entry["kind"] == "camo-library" ? "camo-packs/" : "mods/") + entry["folder"].toString ()));
    const QFileInfo folder (path);
    row["installed"] = folder.exists () || folder.isSymLink ();
    row["managed"] = managed (path, entry);
    const bool owned (row["managed"].toBool ());
    row["installedVersion"] = owned ? QJsonDocument::fromJson (read (path + "/.launcher-mod.json")).object ()["version"].toString () : QString ();
    row["updateAvailable"] = owned && row["installedVersion"].toString () != entry["version"].toString ();
    if (entry["kind"] == "camo-library") row["updateAvailable"] = false;
    row["source"] = entry["kind"] == "camo-library" ? "Optional camo library. Configure your eight favourites, apply, then restart IW4x." : "From your mod catalogue";
    result.append (row);
  }
  return result;
}

void mod_catalog::install (const QString& game, const QString& id, const QJsonArray& remote, const QString& downloaded)
{
  const auto entry (package (id, remote));
  require (!downloaded.isEmpty (), "Download the mod package before installing it.");
  if (entry["kind"] == "camo-library")
  {
    const auto library (camo_library::load (downloaded + "/library.iwd"));
    require (library.manifest["id"] == entry["id"], "The camo library identifier does not match its catalogue entry.");
  }
  const QString root (modsRoot (game, true, entry["kind"] == "camo-library" ? "camo-packs" : "mods")), folder (entry["folder"].toString ());
  const QString target (root + "/" + folder);
  require (!QFileInfo::exists (target) && !QFileInfo (target).isSymLink (), "A folder with this mod's name already exists. Your files have been left unchanged.");
  QTemporaryDir stage (root + "/.launcher-install-XXXXXX");
  require (stage.isValid (), "Cannot stage the mod installation.");
  stagePackage (entry, downloaded, stage.path ());
  require (QDir ().rename (stage.path (), target), "Cannot finish the mod installation.");
  stage.setAutoRemove (false);
}

void mod_catalog::uninstall (const QString& game, const QString& id, const QJsonArray& remote)
{
  const auto entry (package (id, remote));
  const QString root (modsRoot (game, false, entry["kind"] == "camo-library" ? "camo-packs" : "mods"));
  const QString target (root + "/" + entry["folder"].toString ());
  require (managed (target, entry), "This folder is not managed by this catalogue. Your files have been left unchanged.");
  const auto receipt (QJsonDocument::fromJson (read (target + "/.launcher-mod.json")).object ());
  QStringList expected {".launcher-mod.json"};
  for (const auto& value: receipt["files"].toArray ())
  {
    const auto file (value.toObject ());
    const QString path (file["path"].toString ());
    require (safePath (path), "Invalid mod package file path.");
    require (QRegularExpression ("^[a-f0-9]{64}$").match (file["sha256"].toString ()).hasMatch (), "Invalid installed mod receipt.");
    expected.append (path);
  }
  // Check every entry before removing anything. Preserve edits, extras and links.
  QDirIterator scan (target, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
  while (scan.hasNext ())
  {
    scan.next ();
    const QFileInfo info (scan.fileInfo ());
    const QString relative (QDir (target).relativeFilePath (info.absoluteFilePath ()));
    require (!info.isSymLink () && !info.isJunction (), "The mod contains linked files. Nothing was removed.");
    if (info.isDir ())
    {
      bool known (false);
      for (const auto& path: expected) if (path.startsWith (relative + '/')) known = true;
      require (known, "The mod contains additional folders. Nothing was removed.");
    }
    else require (info.isFile () && expected.contains (relative), "The mod contains additional files. Nothing was removed.");
  }
  for (const auto& value: receipt["files"].toArray ())
  {
    const auto file (value.toObject ());
    require (digest (read (target + "/" + file["path"].toString ())) == file["sha256"].toString ().toLatin1 (),
             "The mod has been modified. Nothing was removed; move your edits out of the folder first.");
  }
  require (samePath (QFileInfo (target).canonicalFilePath (), root + "/" + entry["folder"].toString ()), "Invalid removal path.");
  if (entry["kind"] == "camo-library") camo_library::restore (game, entry["id"].toString ());
  require (QDir (target).removeRecursively (), "Could not completely remove the mod. Refresh to check the folder.");
}

QJsonArray mod_catalog::parseRemote (const QByteArray& data, const QUrl& source)
{
  require (data.size () <= 1024 * 1024, "The catalogue is too large.");
  const auto doc (QJsonDocument::fromJson (data));
  const auto root (doc.object ());
  require ((root["schema"].toInt () == 1 || root["schema"].toInt () == 2) && root["mods"].isArray (), "Unsupported or invalid catalogue format.");
  require (root["mods"].toArray ().size () <= 500, "Too many catalogue entries.");
  QJsonArray result;
  QStringList ids, folders;
  const QRegularExpression identifier ("^[a-z0-9][a-z0-9_-]{0,79}$"), hash ("^[a-f0-9]{64}$");
  const QStringList reserved {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
  for (const auto& value: root["mods"].toArray ())
  {
    auto entry (value.toObject ());
    const QString kind (entry["kind"].toString ("mod"));
    require (kind == "mod" || (kind == "camo-library" && root["schema"].toInt () == 2), "Unsupported package kind. Camo libraries require catalogue schema 2.");
    entry["kind"] = kind;
    const QString id (entry["id"].toString ()), folder (entry["folder"].toString ());
    require (identifier.match (id).hasMatch () && identifier.match (folder).hasMatch () && !reserved.contains (folder) && !ids.contains (id) && !folders.contains (folder), "Invalid or duplicate mod identifier.");
    ids.append (id); folders.append (folder);
    for (const auto* key: {"name", "version", "author", "description", "instructions", "category", "license"})
      require (entry[key].isString () && !entry[key].toString ().isEmpty () && entry[key].toString ().size () <= 4096, "Missing or invalid mod metadata.");
    const auto files (entry["files"].toArray ());
    require (!files.isEmpty () && files.size () <= 1024, "Invalid mod file list.");
    QStringList paths;
    QJsonArray checked;
    for (const auto& item: files)
    {
      auto file (item.toObject ());
      const QString path (file["path"].toString ()), lower (path.toLower ());
      require (safePath (path) && path.size () <= 180 && !paths.contains (lower) && hash.match (file["sha256"].toString ()).hasMatch (), "Invalid mod path or checksum.");
      for (const auto& part: lower.split ('/'))
        require (!part.endsWith ('.') && !reserved.contains (part.section ('.', 0, 0)), "Invalid mod file name.");
      for (const auto& other: paths)
        require (!lower.startsWith (other + '/') && !other.startsWith (lower + '/'), "Conflicting mod file paths.");
      paths.append (lower);
      const auto url (source.resolved (QUrl (file["url"].toString ())));
      require (!file["url"].toString ().isEmpty () && url.isValid () && url.userInfo ().isEmpty () &&
        (url.scheme () == "https" || (url.scheme () == "http" && (url.host () == "127.0.0.1" || url.host () == "::1"))), "Mod downloads require HTTPS URLs.");
      file["url"] = url.toString (); checked.append (file);
    }
    if (kind == "camo-library") require (checked.size () == 1 && checked[0].toObject ()["path"] == "library.iwd", "A camo library must provide one library.iwd file.");
    entry["files"] = checked; entry["remote"] = true;
    result.append (entry);
  }
  return result;
}

QStringList mod_catalog::recover (const QString& game)
{
  QStringList messages;
  const QString root (modsRoot (game, false));
  const auto journals (QDir (root).entryInfoList ({".launcher-update-*.json"}, QDir::Files | QDir::Hidden | QDir::NoSymLinks));
  for (const auto& file: journals)
  {
    const auto journal (QJsonDocument::fromJson (read (file.absoluteFilePath ())).object ());
    const QString folder (journal["folder"].toString ()), backupName (journal["backup"].toString ()), stageName (journal["stage"].toString ());
    require (journal["schema"].toInt () == 1 && QRegularExpression ("^[a-z0-9][a-z0-9_-]{0,79}$").match (folder).hasMatch () &&
      file.fileName () == ".launcher-update-" + folder + ".json" &&
      backupName.startsWith (".launcher-backup-" + folder + "-") && stageName.startsWith (".launcher-stage-") &&
      !backupName.contains ("..") && !stageName.contains ("..") &&
      !backupName.contains ('/') && !backupName.contains ('\\') && !stageName.contains ('/') && !stageName.contains ('\\'), "An interrupted mod update has an invalid recovery record. Nothing was changed.");
    const QString target (root + '/' + folder), backup (root + '/' + backupName), stage (root + '/' + stageName);
    for (const auto& path: {target, backup, stage})
    {
      const QFileInfo info (path);
      require (!info.isSymLink () && !info.isJunction () && (!info.exists () || info.isDir ()), "An interrupted mod update contains linked or invalid paths. Nothing was changed.");
    }
    if (!QDir (target).exists ())
    {
      require (QDir (backup).exists () && QDir ().rename (backup, target), "Could not restore the previous mod. Its backup has been preserved.");
      messages.append ("Restored the previous version of " + folder + " after an interrupted update.");
    }
    else if (QDir (backup).exists ())
      messages.append ("The previous mod update finished. A recovery copy was kept at " + backup + '.');
    if (QDir (stage).exists ()) messages.append ("Interrupted update files were preserved at " + stage + '.');
    require (QFile::remove (file.absoluteFilePath ()), "Recovered the mod, but could not remove its update record.");
  }
  return messages;
}

void mod_catalog::update (const QString& game, const QString& id, const QJsonArray& remote, const QString& downloaded)
{
  recover (game);
  const auto entry (package (id, remote));
  require (entry["kind"] != "camo-library", "Uninstall the existing camo set before installing its replacement.");
  const QString root (modsRoot (game, false)), folder (entry["folder"].toString ()), target (root + '/' + folder);
  require (managed (target, entry), "This mod is not managed by the launcher and cannot be updated automatically.");
  const auto original (snapshot (target));
  const auto receipt (QJsonDocument::fromJson (read (target + "/.launcher-mod.json")).object ());
  const auto owned (ownedFiles (receipt));
  QStringList ownedNames;
  for (auto i (owned.begin ()); i != owned.end (); ++i)
  {
    require (original.contains (i.key ()) && original.value (i.key ()) == i.value (), "This mod has edited or missing files. Your installed version was left unchanged. Move the entire mod folder out of mods as a backup, then install the new version.");
    ownedNames.append (i.key ().toCaseFolded ());
  }
  QTemporaryDir stage (root + "/.launcher-stage-XXXXXX");
  require (stage.isValid (), "Cannot stage the mod update.");
  stagePackage (entry, downloaded, stage.path ());
  QStringList newNames;
  for (const auto& value: entry["files"].toArray ()) newNames.append (value.toObject ()["path"].toString ().toCaseFolded ());
  for (auto i (original.begin ()); i != original.end (); ++i)
  {
    if (i.key ().compare (".launcher-mod.json", Qt::CaseInsensitive) == 0 || ownedNames.contains (i.key ().toCaseFolded ())) continue;
    require (!newNames.contains (i.key ().toCaseFolded ()), "A new mod file conflicts with one of your own files. Your installed version was left unchanged.");
    write (stage.path () + '/' + i.key (), read (target + '/' + i.key ()));
  }
  require (snapshot (target) == original, "The mod changed during the update. Close the game and try again; the installed version was left unchanged.");
  const QString backupName (".launcher-backup-" + folder + '-' + QUuid::createUuid ().toString (QUuid::WithoutBraces));
  const QString backup (root + '/' + backupName), record (root + "/.launcher-update-" + folder + ".json");
  write (record, QJsonDocument (QJsonObject {{"schema", 1}, {"folder", folder}, {"backup", backupName}, {"stage", QFileInfo (stage.path ()).fileName ()}}).toJson ());
  if (!QDir ().rename (target, backup))
  {QFile::remove (record); throw std::runtime_error ("Cannot replace the installed mod. Close the game and try again; your files were left unchanged.");}
  if (!QDir ().rename (stage.path (), target))
  {
    if (QDir ().rename (backup, target)) QFile::remove (record);
    throw std::runtime_error ("The update could not be completed. The previous version was restored or preserved for recovery on the next launch.");
  }
  stage.setAutoRemove (false);
  require (samePath (QFileInfo (backup).canonicalFilePath (), backup) && snapshot (backup) == original,
    "The mod was updated, but the previous copy changed and was kept for recovery.");
  require (QDir (backup).removeRecursively (), "The mod was updated, but its previous copy could not be removed. It was kept for recovery.");
  require (QFile::remove (record), "The mod was updated, but its recovery record could not be removed.");
}

QString mod_catalog::configurationPath (const QString& game, const QString& id, const QJsonArray& remote)
{
  const auto entry (package (id, remote));
  require (entry["kind"] == "camo-library", "This package does not have a camo configuration window.");
  const QString root (modsRoot (game, false, "camo-packs")), target (root + '/' + entry["folder"].toString ());
  require (managed (target, entry), "Install this camo library before configuring it.");
  const auto receipt (QJsonDocument::fromJson (read (target + "/.launcher-mod.json")).object ());
  const auto owned (ownedFiles (receipt));
  require (owned.size () == 1 && owned.contains ("library.iwd"), "Invalid camo library receipt.");
  const QFileInfo archive (target + "/library.iwd");
  require (!archive.isSymLink () && !archive.isJunction () && digest (read (archive.filePath ())) == owned.value ("library.iwd"), "The installed camo library has been modified. Your files were kept.");
  return archive.filePath ();
}
