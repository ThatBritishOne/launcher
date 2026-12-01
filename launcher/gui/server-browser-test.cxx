// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "server-browser.hxx"
#include <QCoreApplication>
#include <QEventLoop>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QTemporaryDir>
#include <QSettings>
#include <QFile>
#include <QDir>
#include <iostream>
#include <stdexcept>

void require (bool condition, const char* message)
{
  if (!condition)
    throw std::runtime_error (message);
}

void refresh (ServerBrowser& browser)
{
  QEventLoop loop;
  QTimer timeout;
  timeout.setSingleShot (true);
  QObject::connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
  const auto connection (QObject::connect (&browser, &ServerBrowser::changed, &loop, [&]
  {if (!browser.loading ()) loop.quit ();}));
  timeout.start (3000);
  browser.refresh ();
  loop.exec ();
  QObject::disconnect (connection);
  require (!browser.loading (), "local HTTP request timed out");
}

int main (int argc, char* argv[])
try
{
  QCoreApplication app (argc, argv);
  QTemporaryDir settings; require (settings.isValid (), "cannot isolate saved servers");
  QSettings::setDefaultFormat (QSettings::IniFormat);
  QSettings::setPath (QSettings::IniFormat, QSettings::UserScope, settings.path ());
  QTcpServer http;
  require (http.listen (QHostAddress::LocalHost), "could not start fixture server");
  QByteArray body (R"({"servers":[
    {"ip":"127.0.0.1","port":28960,"hostname":"^1Alpha :icon:","clients":2,"bots":0,"sv_maxclients":18,"mapname":"mp_rust","gametype":"war"},
    {"ip":"::1","port":"28961","hostname":"Bots","clients":0,"bots":12,"sv_maxclients":18,"gametype":"sd"},
    {"ip":"example.org","port":28962,"hostname":"Bravo","clients":3,"bots":0,"sv_maxclients":18,"mapname_display":"Terminal","gametype":"dom","fs_game":"mods/test"},
    {"ip":"127.0.0.1;quit","port":28960,"hostname":"Unsafe"},
    {"ip":"127.0.0.1","port":65536,"hostname":"Bad port"},
    {"ip":"127.0.0.1","port":2.5,"hostname":"Fractional port"},
    {"ip":"127.0.0.1","port":1,"hostname":"\ufffd"},null
  ]})");
  QByteArray status ("200 OK");
  QObject::connect (&http, &QTcpServer::newConnection, &app, [&]
  {
    while (auto* socket = http.nextPendingConnection ())
    {
      QObject::connect (socket, &QTcpSocket::readyRead, socket, [&, socket]
      {
        socket->readAll ();
        socket->write ("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number (body.size ()) + "\r\n\r\n" + body);
        socket->disconnectFromHost ();
      });
      QObject::connect (socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
  });
  ServerBrowser browser (nullptr, QUrl ("http://127.0.0.1:" + QString::number (http.serverPort ())));
  refresh (browser);
  require (browser.error ().isEmpty (), "valid feed failed");
  require (browser.total () == 3 && browser.players () == 5, "invalid records or bot counts were included");
  require (browser.servers ().first ().toMap ().value ("name") == "Bravo", "player ordering failed");
  browser.sort (0);
  require (!browser.sortDescending () && browser.servers ().first ().toMap ().value ("name") == "Bots", "ascending player sort failed");
  browser.sort (0);
  require (browser.sortDescending () && browser.servers ().first ().toMap ().value ("name") == "Bravo", "descending player sort failed");
  browser.sort (1);
  require (!browser.sortDescending () && browser.servers ().first ().toMap ().value ("name") == "Alpha", "ascending name sort failed");
  browser.sort (1);
  require (browser.sortDescending () && browser.servers ().first ().toMap ().value ("name") == "Bravo", "descending name sort failed");
  browser.sort (2);
  require (!browser.sortDescending () && browser.servers ().last ().toMap ().value ("map") == "Terminal", "map sort failed");
  browser.sort (3);
  require (!browser.sortDescending () && browser.servers ().first ().toMap ().value ("mode") == "Domination", "mode sort failed");
  browser.filter ("alpha", "", false);
  require (browser.servers ().size () == 1 && browser.servers ().first ().toMap ().value ("name") == "Alpha", "name cleaning/search failed");
  browser.filter ("", "Search and Destroy", false);
  require (browser.servers ().size () == 1 && browser.servers ().first ().toMap ().value ("address") == "[::1]:28961", "mode filter or IPv6 formatting failed");
  browser.filter ("", "", true);
  require (browser.servers ().size () == 2, "bots counted as human players");
  browser.filter ("test", "", false);
  require (browser.servers ().size () == 1, "mod search failed");
  const auto previous (browser.servers ());
  body = "{\"servers\":{}}";
  refresh (browser);
  require (!browser.error ().isEmpty () && browser.servers () == previous && browser.total () == 3, "malformed refresh lost previous list");
  status = "503 Service Unavailable";
  refresh (browser);
  require (!browser.error ().isEmpty () && browser.total () == 3, "HTTP error lost previous list");
  browser.filter ("", "", false);
  browser.toggleFavourite ("127.0.0.1:28960");
  browser.recordRecent ("127.0.0.1:28960");
  browser.recordRecent ("example.org:28962");
  browser.recordRecent ("127.0.0.1:28960");
  browser.setCollection (2);
  require (browser.servers ().size () == 2 && browser.servers ().first ().toMap ().value ("address") == "127.0.0.1:28960", "recent deduplication or ordering failed");
  int friendJoins (0);
  QObject::connect (&browser, &ServerBrowser::joinRequested, [&] (QString) {++friendJoins;});
  require (browser.joinFriend ("iw4x://friend.example:28960/") && browser.joinFriend ("[::1]:28960") && friendJoins == 2, "friend address parsing failed");
  for (const auto& unsafe: {"host:0", "host:65536", "host:28960;quit", "iw4x://host:28960?args=quit", "user@host:28960"})
    require (!browser.joinFriend (unsafe), "unsafe friend address accepted");
  browser.setCollection (0);
  status = "200 OK";
  body = "{\"servers\":[]}";
  refresh (browser);
  require (browser.error ().isEmpty () && browser.total () == 0 && browser.servers ().isEmpty (), "empty list did not replace stale data");
  browser.setCollection (1);
  require (browser.servers ().size () == 1 && browser.servers ().first ().toMap ().value ("mode") == "Not listed", "offline favourite was lost");
  ServerBrowser restored;
  restored.setCollection (1); require (restored.servers ().size () == 1, "favourites were not persisted");
  restored.setCollection (2); require (restored.servers ().size () == 2, "recents were not persisted");
  restored.clearRecent (); require (restored.servers ().isEmpty (), "recent list did not clear");
  const QString game (settings.filePath ("game"));
  require (QDir ().mkpath (game + "/players"), "cannot create client favourites fixture");
  const QString favouriteFile (game + "/players/favourites.json");
  QFile source (favouriteFile);
  const QByteArray clientData (R"(["127.0.0.1:28960","FRIEND.example:28960","friend.example:28960","[::1]:28960","bad:0","host:28960;quit",42])");
  require (source.open (QIODevice::WriteOnly) && source.write (clientData) == clientData.size (), "cannot write client favourites fixture"); source.close ();
  browser.importGameFavourites (game);
  require (browser.servers ().size () == 3 && friendJoins == 2, "favourites import lost entries, failed deduplication or launched a join");
  require (source.open (QIODevice::ReadOnly) && source.readAll () == clientData, "import modified the client's favourites"); source.close ();
  browser.importGameFavourites (game);
  require (browser.servers ().size () == 3, "repeated import duplicated favourites");
  require (source.open (QIODevice::WriteOnly) && source.write ("{") == 1, "cannot write malformed fixture"); source.close ();
  browser.importGameFavourites (game);
  require (browser.servers ().size () == 3 && browser.importStatus ().contains ("not valid"), "malformed client data damaged launcher favourites");
  browser.importGameFavourites (settings.filePath ("missing"));
  require (browser.servers ().size () == 3, "missing client favourites damaged the saved list");
  std::cout << "Server browser checks passed\n";
}
catch (const std::exception& error)
{
  std::cerr << error.what () << '\n';
  return 1;
}
