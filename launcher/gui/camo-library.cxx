// SPDX-License-Identifier: GPL-3.0-or-later
#include "camo-library.hxx"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <miniz.h>
#include <stdexcept>
#ifdef _WIN32
#  include <windows.h>
#  include <tlhelp32.h>
#endif

namespace
{
  const QString selectionFile ("zz_launcher_camo_selection.iwd");
  const QString receiptPath ("iw4x/camos/selection.json");
  const QString libraryPath ("iw4x/camos/library.json");
  void require (bool ok, const char* message) {if (!ok) throw std::runtime_error (message);}
  bool linked (const QFileInfo& f) {return f.isSymLink () || f.isJunction ();}
  QString hash (const QByteArray& data)
  {return QString::fromLatin1 (QCryptographicHash::hash (data, QCryptographicHash::Sha256).toHex ());}
  bool identifier (const QString& id)
  {return QRegularExpression ("^[a-z0-9][a-z0-9_-]{0,79}$").match (id).hasMatch ();}
  bool digest (const QString& value)
  {return QRegularExpression ("^[a-f0-9]{64}$").match (value).hasMatch ();}
  QByteArray read (const QString& path)
  {
    QFile file (path);
    require (!linked (QFileInfo (path)) && file.open (QIODevice::ReadOnly) && file.size () <= 64 * 1024 * 1024, "Cannot read the camo archive, or it exceeds 64 MiB.");
    return file.readAll ();
  }
  QString userraw (const QString& game)
  {
    const QString root (QFileInfo (game).canonicalFilePath ());
    require (!root.isEmpty () && QFileInfo (root + "/iw4mp.exe").isFile (), "Choose your game directory in Settings first.");
    const QString folder (root + "/userraw");
    const QFileInfo info (folder), target (folder + '/' + selectionFile);
    require (!linked (info) && (!info.exists () || info.isDir ()) && !linked (target), "The camo destination must not contain linked paths.");
    return folder;
  }
  bool gameRunning ()
  {
    const QStringList names {"iw4x.exe", "iw4x64.exe", "iw4mp.exe", "iw4x (mm).exe", "iw4x (x86).exe", "iw4x (x64).exe"};
#ifdef _WIN32
    const HANDLE snapshot (CreateToolhelp32Snapshot (TH32CS_SNAPPROCESS, 0));
    require (snapshot != INVALID_HANDLE_VALUE, "Cannot check running games. Try again after closing IW4x.");
    PROCESSENTRY32W entry {};
    entry.dwSize = sizeof (entry);
    bool running (false);
    if (!Process32FirstW (snapshot, &entry))
    {CloseHandle (snapshot); throw std::runtime_error ("Cannot check running games. Try again after closing IW4x.");}
    do
    {
      if (names.contains (QString::fromWCharArray (entry.szExeFile).toLower ())) {running = true; break;}
    } while (Process32NextW (snapshot, &entry));
    CloseHandle (snapshot);
    return running;
#else
    // Linux/Wine clients appear in /proc with their executable command name.
    for (const auto& process: QDir ("/proc").entryList (QDir::Dirs | QDir::NoDotAndDotDot))
    {
      bool numeric (false); process.toLongLong (&numeric);
      if (!numeric) continue;
      QFile comm ("/proc/" + process + "/comm");
      if (comm.open (QIODevice::ReadOnly) && names.contains (QString::fromUtf8 (comm.readAll ()).trimmed ().toLower ())) return true;
    }
    return false;
#endif
  }

  void requireGameClosed ()
  {require (!gameRunning (), "Close IW4x before applying or restoring camos. Start it again afterwards.");}

  QMap<QString, QByteArray> unpack (const QByteArray& data, int maxFiles)
  {
    mz_zip_archive zip {};
    require (mz_zip_reader_init_mem (&zip, data.data (), data.size (), 0), "Invalid camo ZIP archive.");
    struct Close {mz_zip_archive* zip; ~Close () {mz_zip_reader_end (zip);}} close {&zip};
    const auto count (mz_zip_reader_get_num_files (&zip));
    require (count > 0 && count <= static_cast<mz_uint> (maxFiles), "Unsupported number of camo files.");
    QMap<QString, QByteArray> files;
    quint64 total (0);
    for (mz_uint i (0); i < count; ++i)
    {
      mz_zip_archive_file_stat stat {};
      require (mz_zip_reader_file_stat (&zip, i, &stat) && !stat.m_is_directory && stat.m_uncomp_size <= 8 * 1024 * 1024, "Invalid camo archive member.");
      total += stat.m_uncomp_size;
      require (total <= 192 * 1024 * 1024, "Camo library is too large when unpacked.");
      const QString name (QString::fromUtf8 (stat.m_filename));
      require (QRegularExpression ("^[A-Za-z0-9_/-]+\\.(iwi|png|json)$").match (name).hasMatch () &&
        !name.startsWith ('/') && !name.contains ("//") && !files.contains (name), "Unsafe or duplicate camo archive member.");
      QByteArray bytes (static_cast<qsizetype> (stat.m_uncomp_size), '\0');
      require (mz_zip_reader_extract_to_mem (&zip, i, bytes.data (), bytes.size (), 0), "Camo archive integrity verification failed.");
      files.insert (name, bytes);
    }
    return files;
  }
  QByteArray pack (const QMap<QString, QByteArray>& files)
  {
    mz_zip_archive zip {};
    require (mz_zip_writer_init_heap (&zip, 0, 0), "Cannot prepare the selected camos.");
    struct Close {mz_zip_archive* zip; ~Close () {mz_zip_writer_end (zip);}} close {&zip};
    for (auto i (files.begin ()); i != files.end (); ++i)
    {
      const auto name (i.key ().toUtf8 ());
      require (mz_zip_writer_add_mem (&zip, name.constData (), i.value ().data (), i.value ().size (), MZ_DEFAULT_COMPRESSION), "Cannot pack the selected textures.");
    }
    void* memory (nullptr); size_t size (0);
    require (mz_zip_writer_finalize_heap_archive (&zip, &memory, &size), "Cannot finish the selected camo archive.");
    QByteArray data (static_cast<const char*> (memory), size);
    mz_free (memory);
    return data;
  }
  QJsonObject decodeSelection (const QByteArray& bytes)
  {
    const auto files (unpack (bytes, 17));
    const auto receipt (QJsonDocument::fromJson (files.value (receiptPath)).object ());
    require (files.size () == 17 && receipt["schema"].toInt () == 1 && receipt["owner"] == "iw4x-launcher-camo-configurator-v1" &&
      identifier (receipt["libraryId"].toString ()) && digest (receipt["librarySha256"].toString ()), "Unrecognised selected-camo archive. Your files were left unchanged.");
    const auto choices (receipt["choices"].toObject ()), hashes (receipt["images"].toObject ());
    require (choices.size () == 8 && hashes.size () == 16, "Invalid selected-camo receipt.");
    for (const auto& slot: camo_library::slots ())
    {
      require (choices[slot].isString () && !choices[slot].toString ().isEmpty (), "Invalid saved camo choice.");
      for (const auto& menu: {QString (), QString ("menu_")})
      {
        const QString name ("images/weapon_camo_" + menu + slot + ".iwi");
        require (files.contains (name) && files[name].startsWith ("IWi") && digest (hashes[name].toString ()) &&
          hash (files[name]) == hashes[name].toString (), "The selected-camo archive has been modified. Your files were left unchanged.");
      }
    }
    return receipt;
  }
}

QStringList camo_library::slots ()
{return {"desert", "woodland", "digital", "red_urban", "blue_tiger", "red_tiger", "arctic", "orange_fall"};}

camo_library::Library camo_library::load (const QString& archive)
{
  const auto bytes (read (archive));
  Library library;
  library.path = archive; library.sha256 = hash (bytes); library.files = unpack (bytes, 769);
  library.manifest = QJsonDocument::fromJson (library.files.value (libraryPath)).object ();
  const auto manifest (library.manifest);
  const auto camos (manifest["camos"].toArray ());
  require (manifest["schema"].toInt () == 1 && manifest["kind"] == "iw4x-camo-library" && manifest["configurator"] == "camo-library-v1" &&
    identifier (manifest["id"].toString ()) && !camos.isEmpty () && camos.size () <= 256, "Unsupported camo library manifest.");
  QStringList expected {libraryPath}, ids;
  for (const auto& item: camos)
  {
    const auto camo (item.toObject ()); const QString id (camo["id"].toString ());
    require (QRegularExpression ("^[a-z0-9][a-z0-9_/-]{0,95}$").match (id).hasMatch () && !id.contains ("//") && !ids.contains (id) &&
      !camo["name"].toString ().isEmpty () && camo["name"].toString ().size () <= 200, "Invalid camo identity or name.");
    ids.append (id);
    for (const auto& key: {QString ("image"), QString ("preview"), QString ("thumbnail")})
    {
      const QString source (camo[key].toString ());
      const bool thumbnail (key == "thumbnail");
      require (QRegularExpression (thumbnail ? "^previews/[a-z0-9_/-]+\\.png$" : "^iw4x_camos/[a-z0-9_/-]+$").match (source).hasMatch (), "Invalid camo image path.");
      const QString name (thumbnail ? source : "images/" + source + ".iwi");
      const QString checksum (camo["sha256"].toObject ()[key].toString ());
      require (!expected.contains (name) && library.files.contains (name) && digest (checksum) && hash (library.files[name]) == checksum &&
        library.files[name].startsWith (thumbnail ? QByteArray ("\x89PNG\r\n\x1a\n") : QByteArray ("IWi")), "Missing, duplicate or modified camo image.");
      expected.append (name);
    }
  }
  require (expected.size () == library.files.size (), "The camo library contains unexpected files.");
  const auto defaults (manifest["defaults"].toObject ());
  require (defaults.size () == 8, "Camo library must define eight default choices.");
  for (const auto& slot: slots ()) require (ids.contains (defaults[slot].toString ()), "Unknown default camo.");
  return library;
}

QJsonObject camo_library::selection (const QString& game)
{
  const QString file (userraw (game) + '/' + selectionFile);
  return QFileInfo::exists (file) ? decodeSelection (read (file)) : QJsonObject ();
}

void camo_library::apply (const QString& game, const Library& library, const QJsonObject& choices)
{
  const QString folder (userraw (game)), target (folder + '/' + selectionFile);
  requireGameClosed ();
  selection (game); // Preserve an unknown or modified file at our destination.
  // Preserve experimental fixed-set archives rather than silently loading two
  // sets of replacements. This is a migration guard, not an installer for them.
  require (QDir (folder).entryList ({"zz_launcher_camos_*"}, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty (),
    "An older camo archive is present in userraw. Move it aside before applying configured camos; your files were kept.");
  require (hash (read (library.path)) == library.sha256, "The installed camo library changed. Close Configure and open it again.");
  require (choices.size () == 8, "Choose a camo for each of the eight slots.");
  const QFileInfo images (folder + "/images");
  require (!linked (images) && (!images.exists () || images.isDir ()), "The userraw/images directory must not be linked.");
  QMap<QString, QByteArray> output; QJsonObject checksums;
  for (const auto& slot: slots ())
  {
    QJsonObject selected;
    for (const auto& value: library.manifest["camos"].toArray ())
      if (value.toObject ()["id"] == choices[slot]) selected = value.toObject ();
    require (!selected.isEmpty (), "Unknown camo choice.");
    for (const auto& key: {QString ("image"), QString ("preview")})
    {
      const QString name (QString ("images/weapon_camo_") + (key == "preview" ? "menu_" : "") + slot + ".iwi");
      const QFileInfo conflict (folder + '/' + name);
      require (!conflict.exists () && !linked (conflict), "Existing loose camo textures were found. Move them aside first; your files were kept.");
      const auto bytes (library.files.value ("images/" + selected[key].toString () + ".iwi"));
      output.insert (name, bytes); checksums[name] = hash (bytes);
    }
  }
  QJsonObject receipt {{"schema", 1}, {"owner", "iw4x-launcher-camo-configurator-v1"}, {"libraryId", library.manifest["id"]},
    {"librarySha256", library.sha256}, {"choices", choices}, {"images", checksums}};
  output.insert (receiptPath, QJsonDocument (receipt).toJson ());
  const auto bytes (pack (output));
  decodeSelection (bytes);
  require (QDir ().mkpath (folder), "Cannot create the userraw directory.");
  QSaveFile file (target); file.setDirectWriteFallback (false);
  require (file.open (QIODevice::WriteOnly) && file.write (bytes) == bytes.size () && file.commit (), "Cannot apply the camos. The previous selection was kept.");
}

void camo_library::restore (const QString& game, const QString& library_id)
{
  requireGameClosed ();
  const auto current (selection (game));
  if (current.isEmpty () || (!library_id.isEmpty () && current["libraryId"] != library_id)) return;
  require (QFile::remove (userraw (game) + '/' + selectionFile), "Cannot restore the original camos. Close IW4x and check file permissions.");
}
