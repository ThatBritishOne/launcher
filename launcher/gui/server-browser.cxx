// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "server-browser.hxx"
#include <QClipboard>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

namespace
{
  constexpr qint64 max_response = 4 * 1024 * 1024;

  QString serverAddress (QString address)
  {
    address = address.trimmed ();
    if (address.startsWith ("iw4x://", Qt::CaseInsensitive)) address = address.mid (7);
    if (address.endsWith ('/')) address.chop (1);
    static const QRegularExpression safe ("^(?:[A-Za-z0-9_.-]+|\\[[A-Fa-f0-9:.]+\\]):[0-9]{1,5}$");
    const QUrl url ("iw4x://" + address, QUrl::StrictMode);
    if (!safe.match (address).hasMatch () || !url.isValid () || url.host ().isEmpty () || url.port () < 1 || url.port () > 65535) return {};
    const QString host (url.host ().toLower ());
    return (host.contains (':') ? "[" + host + "]" : host) + ":" + QString::number (url.port ());
  }

  QString clean (QString text)
  {
    static const QRegularExpression codes ("\\^.|:[A-Za-z0-9_]+:");
    return text.remove (codes).simplified ().left (512);
  }

  int count (const QJsonValue& value)
  {
    bool ok (false);
    const double n (value.isString () ? value.toString ().toDouble (&ok) : value.toDouble (-1));
    if ((!value.isDouble () && !ok) || !std::isfinite (n) || n < 0 || n > 100000)
      return 0;
    return static_cast<int> (n);
  }

  QString modeName (const QString& code, const QString& custom)
  {
    static const QHash<QString, QString> names {
      {"dm", "Free-for-all"}, {"war", "Team Deathmatch"},
      {"sd", "Search and Destroy"}, {"sab", "Sabotage"},
      {"dom", "Domination"}, {"koth", "Headquarters"},
      {"ctf", "Capture the Flag"}, {"dd", "Demolition"},
      {"arena", "Arena"}, {"oneflag", "One Flag CTF"},
      {"gtnw", "Global Thermonuclear War"}, {"vip", "VIP"}};
    return names.value (code, custom.isEmpty () ? clean (code) : clean (custom));
  }

  QVariantMap parse (const QJsonObject& object)
  {
    const QString host (object.value ("ip").toString ());
    static const QRegularExpression dns ("^[A-Za-z0-9_.-]{1,253}$");
    QHostAddress ip;
    if (!dns.match (host).hasMatch () && !(host.contains (':') && ip.setAddress (host)))
      return {};
    const QJsonValue port_value (object.value ("port"));
    const double port (port_value.isString () ? port_value.toString ().toDouble () : port_value.toDouble ());
    if (!std::isfinite (port) || port != std::floor (port) || port < 1 || port > 65535)
      return {};
    const QString raw_name (object.value ("hostname").toString ());
    if (raw_name.contains (QChar::ReplacementCharacter))
      return {};
    const QString address ((host.contains (':') ? '[' + host + ']' : host) + ':' + QString::number (static_cast<int> (port)));
    QString mod (object.value ("fs_game").toString ());
    if (mod.startsWith ("mods/"))
      mod.remove (0, 5);
    const QString name (clean (raw_name));
    const QString code (object.value ("gametype").toString ());
    const QString map (object.value ("mapname_display").toString ());
    return {{"name", name.isEmpty () ? address : name}, {"address", address},
      {"players", count (object.value ("clients"))}, {"bots", count (object.value ("bots"))},
      {"capacity", count (object.value ("sv_maxclients"))},
      {"map", clean (map.isEmpty () ? object.value ("mapname").toString () : map)},
      {"mode", modeName (code, object.value ("gametype_display").toString ())},
      {"mod", clean (mod)}};
  }
}

ServerBrowser::ServerBrowser (QObject* parent, QUrl endpoint)
    : QObject (parent), endpoint_ (std::move (endpoint))
{
  favourites_ = settings_.value ("servers/favourites").toList ();
  recent_ = settings_.value ("servers/recent").toList ();
  rebuild ();
}

void ServerBrowser::refresh ()
{
  if (loading_)
    return;
  loading_ = true;
  error_.clear ();
  Q_EMIT changed ();
  QNetworkRequest request (endpoint_);
  request.setRawHeader ("Accept", "application/json");
  request.setRawHeader ("User-Agent", "IW4x-Launcher");
  request.setTransferTimeout (15000);
  request.setAttribute (QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  auto* reply (network_.get (request));
  reply->setReadBufferSize (max_response + 1);
  connect (reply, &QNetworkReply::readyRead, reply, [reply]
  {
    if (reply->bytesAvailable () > max_response)
      reply->abort ();
  });
  connect (reply, &QNetworkReply::finished, this, [this, reply]
  {
    loading_ = false;
    const QByteArray bytes (reply->readAll ());
    QJsonParseError parse_error;
    const auto document (QJsonDocument::fromJson (bytes, &parse_error));
    if (reply->error () != QNetworkReply::NoError)
      error_ = tr ("Could not refresh the server list. Check your connection and try again.");
    else if (bytes.size () > max_response || parse_error.error != QJsonParseError::NoError ||
             !document.isObject () || !document.object ().value ("servers").isArray ())
      error_ = tr ("The master server returned an invalid server list. Try refreshing again.");
    else
    {
      QVariantList next;
      for (const auto& item: document.object ().value ("servers").toArray ())
      {
        if (!item.isObject ())
          continue;
        const auto row (parse (item.toObject ()));
        if (!row.isEmpty ())
          next.append (row);
      }
      all_ = std::move (next);
      players_ = 0;
      modes_.clear ();
      for (const auto& item: all_)
      {
        const auto row (item.toMap ());
        players_ += row.value ("players").toInt ();
        const auto mode (row.value ("mode").toString ());
        if (!mode.isEmpty () && !modes_.contains (mode))
          modes_.append (mode);
      }
      modes_.sort (Qt::CaseInsensitive);
      updated_ = QDateTime::currentDateTime ().toString ("HH:mm:ss");
      rebuild ();
    }
    reply->deleteLater ();
    Q_EMIT changed ();
  });
}

void ServerBrowser::filter (QString query, QString mode, bool occupied)
{
  query_ = query.trimmed ();
  mode_ = mode;
  occupied_ = occupied;
  rebuild ();
  Q_EMIT changed ();
}

void ServerBrowser::sort (int column)
{
  if (column < 0 || column > 3)
    return;
  descending_ = column == order_ ? !descending_ : column == 0;
  order_ = column;
  rebuild ();
  Q_EMIT changed ();
}

void ServerBrowser::rebuild ()
{
  visible_.clear ();
  const auto source (collection_ == 1 ? favourites_ : collection_ == 2 ? recent_ : all_);
  for (const auto& item: source)
  {
    auto row (savedRow (item.toMap ().value ("address").toString ()));
    row["favourite"] = std::any_of (favourites_.begin (), favourites_.end (), [&] (const QVariant& entry)
      {return entry.toMap ().value ("address") == row.value ("address");});
    if ((occupied_ && row.value ("players").toInt () == 0) ||
        (!mode_.isEmpty () && row.value ("mode").toString () != mode_))
      continue;
    QStringList fields;
    for (const auto* key: {"name", "map", "mode", "mod", "address"})
      fields.append (row.value (key).toString ());
    if (!query_.isEmpty () && !fields.join (' ').contains (query_, Qt::CaseInsensitive))
      continue;
    visible_.append (row);
  }
  if (collection_ == 2) return; // Most recently launched first.
  std::sort (visible_.begin (), visible_.end (), [this] (const QVariant& a, const QVariant& b)
  {
    const auto x (a.toMap ()), y (b.toMap ());
    if (order_ == 0)
    {
      for (const auto* key: {"players", "bots"})
        if (x.value (key).toInt () != y.value (key).toInt ())
          return descending_ ? x.value (key).toInt () > y.value (key).toInt ()
                             : x.value (key).toInt () < y.value (key).toInt ();
    }
    const QString key (order_ == 2 ? "map" : order_ == 3 ? "mode" : "name");
    const int compared (QString::compare (x.value (key).toString (), y.value (key).toString (), Qt::CaseInsensitive));
    if (compared != 0)
      return order_ != 0 && descending_ ? compared > 0 : compared < 0;
    return QString::compare (x.value ("address").toString (), y.value ("address").toString ()) < 0;
  });
}

bool ServerBrowser::known (const QString& address) const
{
  for (const auto& list: {all_, favourites_, recent_})
    for (const auto& row: list) if (row.toMap ().value ("address").toString () == address) return true;
  return false;
}

QVariantMap ServerBrowser::savedRow (const QString& address) const
{
  for (const auto& row: all_) if (row.toMap ().value ("address").toString () == address) return row.toMap ();
  for (const auto& list: {favourites_, recent_})
    for (const auto& row: list) if (row.toMap ().value ("address").toString () == address)
    {auto value (row.toMap ()); value["mode"] = tr ("Not listed"); value["players"] = 0; value["bots"] = 0; return value;}
  return {{"address", address}, {"name", address}, {"map", "—"}, {"mode", tr ("Not listed")}, {"players", 0}, {"capacity", 0}, {"bots", 0}};
}
void ServerBrowser::saveCollections ()
{
  settings_.setValue ("servers/favourites", favourites_); settings_.setValue ("servers/recent", recent_); settings_.sync ();
  rebuild (); Q_EMIT changed ();
}

void ServerBrowser::setCollection (int value)
{if (value < 0 || value > 2) return; collection_ = value; rebuild (); Q_EMIT changed ();}
void ServerBrowser::toggleFavourite (const QString& address)
{
  if (!known (address)) return;
  for (qsizetype i (0); i < favourites_.size (); ++i)
    if (favourites_[i].toMap ().value ("address").toString () == address) {favourites_.removeAt (i); saveCollections (); return;}
  if (favourites_.size () >= 200) return;
  favourites_.append (savedRow (address)); saveCollections ();
}
bool ServerBrowser::joinFriend (QString address)
{
  address = serverAddress (address);
  if (address.isEmpty ()) return false;
  Q_EMIT joinRequested (address); return true;
}
void ServerBrowser::recordRecent (const QString& address)
{
  const auto row (savedRow (address));
  for (qsizetype i (recent_.size ()); i > 0; --i)
    if (recent_[i - 1].toMap ().value ("address").toString () == address) recent_.removeAt (i - 1);
  recent_.prepend (row); while (recent_.size () > 30) recent_.removeLast (); saveCollections ();
}
void ServerBrowser::clearRecent () {recent_.clear (); saveCollections ();}

void ServerBrowser::join (const QString& address)
{
  if (known (address))
    Q_EMIT joinRequested (address);
}

void ServerBrowser::copyAddress (const QString& address)
{
  if (known (address))
    QGuiApplication::clipboard ()->setText (address);
}

void ServerBrowser::importGameFavourites (const QString& gameDirectory)
{
  const QFileInfo root (gameDirectory);
  const QFileInfo players (QDir (gameDirectory).filePath ("players"));
  const QFileInfo source (QDir (players.absoluteFilePath ()).filePath ("favourites.json"));
  QFile file (source.absoluteFilePath ());
  if (gameDirectory.isEmpty () || !root.isDir () || players.isSymLink () || source.isSymLink () ||
      !source.isFile () || !file.open (QIODevice::ReadOnly))
  {import_status_ = tr ("No readable players/favourites.json found in the selected game folder."); Q_EMIT changed (); return;}
  if (file.size () > 1024 * 1024)
  {import_status_ = tr ("The game's favourites file is too large to import."); Q_EMIT changed (); return;}
  QJsonParseError error;
  const auto document (QJsonDocument::fromJson (file.readAll (), &error));
  if (error.error != QJsonParseError::NoError || !document.isArray ())
  {import_status_ = tr ("The game's favourites file is not valid. Close the game and try again."); Q_EMIT changed (); return;}
  int added (0), ignored (0);
  for (const auto& entry: document.array ())
  {
    const QString address (entry.isString () ? serverAddress (entry.toString ()) : QString ());
    if (address.isEmpty ()) {++ignored; continue;}
    const bool exists (std::any_of (favourites_.begin (), favourites_.end (), [&] (const QVariant& value)
      {return serverAddress (value.toMap ().value ("address").toString ()) == address;}));
    if (exists) continue;
    if (favourites_.size () >= 200) {++ignored; continue;}
    favourites_.append (savedRow (address)); ++added;
  }
  import_status_ = tr ("Imported %1 favourites. %2 invalid or excess entries skipped. The game's file was kept unchanged.").arg (added).arg (ignored);
  saveCollections ();
}
