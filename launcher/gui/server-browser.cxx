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
#include <algorithm>
#include <cmath>

namespace
{
  constexpr qint64 max_response = 4 * 1024 * 1024;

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
    : QObject (parent), endpoint_ (std::move (endpoint)) {}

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
  for (const auto& item: all_)
  {
    const auto row (item.toMap ());
    if ((occupied_ && row.value ("players").toInt () == 0) ||
        (!mode_.isEmpty () && row.value ("mode").toString () != mode_))
      continue;
    QStringList fields;
    for (const auto* key: {"name", "map", "mode", "mod", "address"})
      fields.append (row.value (key).toString ());
    if (!query_.isEmpty () && !fields.join (' ').contains (query_, Qt::CaseInsensitive))
      continue;
    visible_.append (item);
  }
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
  return std::any_of (all_.begin (), all_.end (), [&address] (const QVariant& row)
  {return row.toMap ().value ("address").toString () == address;});
}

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
