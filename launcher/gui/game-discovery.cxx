// SPDX-License-Identifier: GPL-3.0-or-later
#include "game-discovery.hxx"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QSettings>
#include <stdexcept>

namespace
{
  struct Node {QString text; QMap<QString, Node> children;};
  // Valve text KeyValues: quoted/unquoted tokens, comments, nested objects.
  class Reader
  {
    QString data; qsizetype pos = 0;
  public:
    explicit Reader (QString value): data (std::move (value)) {if (data.startsWith (QChar (0xfeff))) data.remove (0, 1);}
    QString token ()
    {
      for (;;)
      {
        while (pos < data.size () && data[pos].isSpace ()) ++pos;
        if (data.mid (pos, 2) != "//") break;
        while (pos < data.size () && data[pos] != '\n') ++pos;
      }
      if (pos == data.size ()) return {};
      const QChar first (data[pos++]);
      if (first == '{' || first == '}') return QString (first);
      QString result;
      if (first == '"')
      {
        while (pos < data.size ())
        {
          QChar ch (data[pos++]);
          if (ch == '"') return result;
          if (ch == '\\' && pos < data.size () && (data[pos] == '\\' || data[pos] == '"')) ch = data[pos++];
          result += ch;
        }
        throw std::runtime_error ("Incomplete Steam manifest");
      }
      result += first;
      while (pos < data.size () && !data[pos].isSpace () && data[pos] != '{' && data[pos] != '}') result += data[pos++];
      return result;
    }
    Node object (int depth = 0)
    {
      if (depth > 32) throw std::runtime_error ("Steam manifest nesting limit");
      Node result;
      for (;;)
      {
        const auto key (token ());
        if (key.isEmpty ()) {if (depth) throw std::runtime_error ("Incomplete Steam object"); return result;}
        if (key == "}") {if (!depth) throw std::runtime_error ("Unexpected Steam object terminator"); return result;}
        const auto value (token ());
        if (value == "}") throw std::runtime_error ("Malformed Steam manifest");
        Node child;
        if (value == "{") child = object (depth + 1); else child.text = value;
        result.children.insert (key.toLower (), child);
      }
    }
  };
  Node read (const QString& path)
  {
    QFile file (path);
    if (!file.open (QIODevice::ReadOnly) || file.size () > 4 * 1024 * 1024) return {};
    try {return Reader (QString::fromUtf8 (file.readAll ())).object ();} catch (...) {return {};}
  }
  QString clean (QString path) {return QDir::cleanPath (path.replace ('\\', '/'));}
  void append (QStringList& list, const QString& path)
  {
    const QString resolved (QFileInfo (clean (path)).canonicalFilePath ());
    if (!resolved.isEmpty () && !list.contains (resolved,
#ifdef _WIN32
        Qt::CaseInsensitive
#else
        Qt::CaseSensitive
#endif
      )) list.append (resolved);
  }
}
QStringList game_discovery::installations (const QStringList& roots)
{
  QStringList libraries, result;
  for (const auto& root: roots)
  {
    append (libraries, root);
    const auto folders (read (QDir (root).filePath ("steamapps/libraryfolders.vdf")).children.value ("libraryfolders"));
    for (auto i (folders.children.cbegin ()); i != folders.children.cend (); ++i)
    {
      bool numeric; i.key ().toUInt (&numeric); if (!numeric) continue;
      const auto& value (i.value ());
      const QString path (value.children.isEmpty () ? value.text : value.children.value ("path").text);
      if (QDir::isAbsolutePath (clean (path))) append (libraries, path);
    }
  }
  for (const auto& library: libraries)
    for (const auto* id: {"10190", "10180"})
    {
      const auto manifest (read (QDir (library).filePath (QString ("steamapps/appmanifest_%1.acf").arg (id))).children.value ("appstate"));
      const QString install (manifest.children.value ("installdir").text);
      if (manifest.children.value ("appid").text != id || install.isEmpty () || install.contains ('/') || install.contains ('\\') || install == ".." || install == ".") continue;
      const QString path (QDir (library).filePath ("steamapps/common/" + install));
      if (QFileInfo (QDir (path).filePath ("iw4mp.exe")).isFile ()) append (result, path);
    }
  return result;
}
QStringList game_discovery::steamRoots ()
{
  QStringList result;
#ifdef _WIN32
  QSettings steam ("HKEY_CURRENT_USER\\Software\\Valve\\Steam", QSettings::NativeFormat);
  result << steam.value ("SteamPath").toString () << steam.value ("InstallPath").toString ();
  for (const auto* key: {"ProgramFiles(x86)", "ProgramFiles"})
    if (!qEnvironmentVariable (key).isEmpty ()) result << QDir (qEnvironmentVariable (key)).filePath ("Steam");
#else
  for (const auto* path: {".steam/steam", ".steam/root", ".local/share/Steam", ".var/app/com.valvesoftware.Steam/.local/share/Steam"}) result << QDir::home ().filePath (path);
#endif
  result.removeAll ({}); result.removeDuplicates (); return result;
}
