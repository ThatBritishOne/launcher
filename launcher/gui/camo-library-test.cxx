// SPDX-License-Identifier: GPL-3.0-or-later
#include "camo-library.hxx"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QProcess>
#include <QTimer>
#include <miniz.h>
#include <functional>
#include <iostream>
#include <stdexcept>

namespace
{
  void require (bool ok, const char* message) {if (!ok) throw std::runtime_error (message);}
  void write (const QString& path, const QByteArray& bytes)
  {QFile file (path); require (file.open (QIODevice::WriteOnly) && file.write (bytes) == bytes.size (), "cannot write fixture");}
  QByteArray read (const QString& path)
  {QFile file (path); require (file.open (QIODevice::ReadOnly), "cannot read fixture"); return file.readAll ();}
  QString hash (const QByteArray& bytes)
  {return QString::fromLatin1 (QCryptographicHash::hash (bytes, QCryptographicHash::Sha256).toHex ());}
  bool fails (const std::function<void ()>& fn)
  {try {fn (); return false;} catch (const std::exception&) {return true;}}
  QByteArray zip (const QMap<QString, QByteArray>& files)
  {
    mz_zip_archive zip {};
    require (mz_zip_writer_init_heap (&zip, 0, 0), "cannot create ZIP");
    for (auto i (files.begin ()); i != files.end (); ++i)
      require (mz_zip_writer_add_mem (&zip, i.key ().toUtf8 ().constData (), i.value ().data (), i.value ().size (), MZ_DEFAULT_COMPRESSION), "cannot add ZIP member");
    void* data (nullptr); size_t size (0);
    require (mz_zip_writer_finalize_heap_archive (&zip, &data, &size), "cannot finish ZIP");
    QByteArray result (static_cast<const char*> (data), size);
    mz_free (data); mz_zip_writer_end (&zip); return result;
  }
  QMap<QString, QByteArray> unzip (const QByteArray& data)
  {
    mz_zip_archive zip {};
    require (mz_zip_reader_init_mem (&zip, data.data (), data.size (), 0), "cannot read ZIP");
    QMap<QString, QByteArray> files;
    for (mz_uint i (0); i < mz_zip_reader_get_num_files (&zip); ++i)
    {
      mz_zip_archive_file_stat stat {}; require (mz_zip_reader_file_stat (&zip, i, &stat), "cannot stat ZIP member");
      QByteArray bytes (stat.m_uncomp_size, '\0');
      require (mz_zip_reader_extract_to_mem (&zip, i, bytes.data (), bytes.size (), 0), "cannot extract ZIP member");
      files.insert (QString::fromUtf8 (stat.m_filename), bytes);
    }
    mz_zip_reader_end (&zip); return files;
  }
  QMap<QString, QByteArray> fixture ()
  {
    QMap<QString, QByteArray> files;
    QJsonArray camos;
    for (const auto& id: {QString ("a"), QString ("b")})
    {
      const QString image ("iw4x_camos/fixture/" + id), preview (image + "_menu"), thumbnail ("previews/fixture/" + id + ".png");
      const QByteArray texture (QByteArray ("IWi\x08") + QByteArray (32, id[0].toLatin1 ()));
      files["images/" + image + ".iwi"] = texture;
      files["images/" + preview + ".iwi"] = texture + "preview";
      files[thumbnail] = QByteArray ("\x89PNG\r\n\x1a\n") + id.toUtf8 ();
      camos.append (QJsonObject {{"id", id}, {"name", id}, {"group", "Fixture"}, {"image", image}, {"preview", preview}, {"thumbnail", thumbnail},
        {"sha256", QJsonObject {{"image", hash (texture)}, {"preview", hash (texture + "preview")}, {"thumbnail", hash (files[thumbnail])}}}});
    }
    QJsonObject defaults;
    for (const auto& slot: camo_library::slots ()) defaults[slot] = "a";
    files["iw4x/camos/library.json"] = QJsonDocument (QJsonObject {{"schema", 1}, {"kind", "iw4x-camo-library"}, {"id", "fixture"},
      {"configurator", "camo-library-v1"}, {"defaults", defaults}, {"camos", camos}}).toJson ();
    return files;
  }
}

int main (int argc, char** argv)
try
{
  QCoreApplication app (argc, argv);
  if (app.arguments ().contains ("--hold"))
  {QTimer::singleShot (30000, &app, &QCoreApplication::quit); return app.exec ();}
  QTemporaryDir temporary (QDir::currentPath () + "/camo-library-XXXXXX");
  require (temporary.isValid (), "cannot create fixture directory");
  const QString root (temporary.path ()), source (root + "/library.iwd"), target (root + "/userraw/zz_launcher_camo_selection.iwd");
  write (root + "/iw4mp.exe", "original game");
  auto files (fixture ()); const auto original (zip (files)); write (source, original);
  const auto library (camo_library::load (source));
  auto choices (library.manifest["defaults"].toObject ());
  require (camo_library::selection (root).isEmpty () && !QFileInfo::exists (root + "/userraw"), "opening a library applied textures");
  choices["desert"] = "b"; choices["red_tiger"] = "b";
  camo_library::apply (root, library, choices);
  require (camo_library::selection (root)["choices"].toObject () == choices, "choices did not persist");
  auto output (unzip (read (target)));
  require (output.size () == 17 && output["images/weapon_camo_desert.iwi"] == files["images/iw4x_camos/fixture/b.iwi"] &&
    output["images/weapon_camo_menu_desert.iwi"] == files["images/iw4x_camos/fixture/b_menu.iwi"] &&
    output["images/weapon_camo_arctic.iwi"] == files["images/iw4x_camos/fixture/a.iwi"], "wrong weapon or preview texture was assigned");
  const auto before (read (target));
  auto bad (choices); bad["desert"] = "missing";
  require (fails ([&] {camo_library::apply (root, library, bad);}) && read (target) == before, "invalid choice changed the installed archive");
  choices["desert"] = "a"; camo_library::apply (root, library, choices);
  require (camo_library::selection (root)["choices"].toObject () == choices, "second application was not persisted");
  camo_library::restore (root, "other-library"); require (QFileInfo::exists (target), "uninstalling another library removed active textures");
  write (root + "/userraw/unrelated.txt", "keep me");
  camo_library::restore (root, "fixture");
  require (!QFileInfo::exists (target) && read (root + "/userraw/unrelated.txt") == "keep me", "restore damaged unrelated files");
  QDir ().mkpath (root + "/userraw/images");
  const QString loose (root + "/userraw/images/weapon_camo_desert.iwi"); write (loose, "user texture");
  require (fails ([&] {camo_library::apply (root, library, choices);}) && read (loose) == "user texture", "loose camo was overwritten"); QFile::remove (loose);
  const QString fixed (root + "/userraw/zz_launcher_camos_existing_" + hash ("fixed") + ".iwd"); write (fixed, "fixed");
  require (fails ([&] {camo_library::apply (root, library, choices);}), "configured and fixed camo sets were allowed together"); QFile::remove (fixed);
  camo_library::apply (root, library, choices);
#ifdef _WIN32
  const QString probe (root + "/iw4x.exe"), assembly ("camo-library-test.exe.dlls");
  require (QFile::copy (QCoreApplication::applicationFilePath (), probe), "cannot copy running-game probe");
  QDir ().mkpath (root + '/' + assembly);
  const QDir runtime (QCoreApplication::applicationDirPath () + '/' + assembly);
  for (const auto& file: runtime.entryInfoList (QDir::Files))
    require (QFile::copy (file.absoluteFilePath (), root + '/' + assembly + '/' + file.fileName ()), "cannot copy probe runtime");
  QProcess process; process.start (probe, {"--hold"});
  require (process.waitForStarted (), "cannot start running-game probe");
  const auto runningOriginal (read (target));
  const bool applyBlocked (fails ([&] {camo_library::apply (root, library, choices);}));
  const bool restoreBlocked (fails ([&] {camo_library::restore (root);}));
  process.kill (); process.waitForFinished ();
  require (applyBlocked && restoreBlocked && read (target) == runningOriginal, "a running client did not block texture changes");
#endif
  output = unzip (read (target)); output["images/weapon_camo_desert.iwi"] += "edited"; write (target, zip (output));
  const auto edited (read (target));
  require (fails ([&] {camo_library::restore (root);}) && fails ([&] {camo_library::apply (root, library, choices);}) && read (target) == edited, "modified selected archive was changed");
  QFile::remove (target); write (source, "corrupt");
  require (fails ([&] {camo_library::apply (root, library, choices);}) && !QFileInfo::exists (target), "changed source archive was used");
  write (source, original); files["scripts/mp/unwanted.gsc"] = "bad"; write (source, zip (files));
  require (fails ([&] {camo_library::load (source);}), "unexpected script accepted in library");
  for (const auto& argument: app.arguments ()) if (argument.startsWith ("--library="))
  {
    const auto real (camo_library::load (argument.mid (10)));
    require (real.manifest["camos"].toArray ().size () == 72, "expected 72 real camos");
    QJsonObject selected;
    int i (0);
    for (const auto& slot: camo_library::slots ()) selected[slot] = real.manifest["camos"].toArray ()[i++ * 9].toObject ()["id"];
    camo_library::apply (root, real, selected);
    require (camo_library::selection (root)["choices"].toObject () == selected, "real choices not persisted");
    camo_library::restore (root);
    std::cout << "Real 72-camo library validated and mixed-bank assignments applied and restored\n";
  }
  require (read (root + "/iw4mp.exe") == "original game", "base game file was changed");
  std::cout << "Configuration, remapping, previews, persistence, replacement, restore and file protection passed\n";
  return 0;
}
catch (const std::exception& e) {std::cerr << e.what () << '\n'; return 1;}
