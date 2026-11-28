// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "server-browser.hxx"
#include <QCoreApplication>
#include <QEventLoop>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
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
  status = "200 OK";
  body = "{\"servers\":[]}";
  refresh (browser);
  require (browser.error ().isEmpty () && browser.total () == 0 && browser.servers ().isEmpty (), "empty list did not replace stale data");
  std::cout << "Server browser checks passed\n";
}
catch (const std::exception& error)
{
  std::cerr << error.what () << '\n';
  return 1;
}
