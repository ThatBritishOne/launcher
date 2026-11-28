// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "controller.hxx"
#include "server-browser.hxx"
#include "hero-map.hxx"
#include <QGuiApplication>
#include <QIcon>
#include <QFile>
#include <QResource>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QTimer>
#include <QDebug>
#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <launcher/launcher-log.hxx>
#include <launcher/launcher-utility.hxx>
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#  include <windows.h>
#  include <shobjidl.h>
#endif

int main (int argc, char* argv[])
{
  qInstallMessageHandler ([] (QtMsgType type, const QMessageLogContext&, const QString& message)
  {
    const QByteArray text (message.toUtf8 ());
    std::fprintf (stderr, "%s\n", text.constData ());
    std::fflush (stderr);
    if (type == QtFatalMsg)
      std::abort ();
  });
#ifdef _WIN32
  // Give the taskbar a stable identity independent of the development shell.
  SetCurrentProcessExplicitAppUserModelID (L"IW4x.Launcher");
#endif
  QGuiApplication app (argc, argv);
  app.setApplicationName ("IW4x Launcher");
  app.setOrganizationName ("IW4x");
  app.setWindowIcon (QIcon ("qrc:/artwork/launcher.ico"));
  QQuickStyle::setStyle ("Basic");
  // Render checks must never read or overwrite normal user preferences.
  std::unique_ptr<QTemporaryDir> smokeSettings;
  const bool smoke (app.arguments ().contains ("--smoke-test") ||
                    app.arguments ().contains ("--server-smoke-test") ||
                    app.arguments ().contains ("--hero-smoke-test"));
  if (smoke)
  {
    smokeSettings = std::make_unique<QTemporaryDir> ();
    if (!smokeSettings->isValid ()) return 1;
    QSettings::setDefaultFormat (QSettings::IniFormat);
    QSettings::setPath (QSettings::IniFormat, QSettings::UserScope, smokeSettings->path ());
  }
  std::unique_ptr<launcher::logger> backendLogger;
  const QString logDirectory (QStandardPaths::writableLocation (QStandardPaths::AppLocalDataLocation) + "/logs");
  if (!smoke && QDir ().mkpath (logDirectory))
  {
    try
    {
      backendLogger = std::make_unique<launcher::logger> (
        launcher::from_utf8 ((logDirectory + "/launcher.log").toUtf8 ().toStdString ()), false);
    }
    catch (const std::exception& error) {qWarning () << "Cannot open backend log:" << error.what ();}
  }
  LauncherController controller;
  if (smoke && app.arguments ().contains ("--mods-fixture"))
  {
    const QString root (smokeSettings->path () + "/game");
    QDir ().mkpath (root + "/mods/Example mod");
    QDir ().mkpath (root + "/mods/Another mod");
    QFile game (root + "/iw4mp.exe");
    if (!game.open (QIODevice::WriteOnly)) return 1;
    game.close ();
    controller.inspectDirectory (QUrl::fromLocalFile (root));
    controller.setActiveMod ("Example mod");
  }
  ServerBrowser servers;
  QResource::registerResource (QCoreApplication::applicationDirPath () + "/launcher-maps.rcc");
  if (smoke) for (const auto& argument: app.arguments ())
    if (argument.startsWith ("--hero-map=")) controller.setHomeMap (argument.mid (11));
  HeroMap heroMap;
  heroMap.setMapId (controller.homeMap ());
  QObject::connect (&controller, &LauncherController::homeMapChanged, &heroMap, [&] {heroMap.setMapId (controller.homeMap ());});
  QObject::connect (&servers, &ServerBrowser::joinRequested, &controller, &LauncherController::joinServer);
  QQmlApplicationEngine engine;
  engine.rootContext ()->setContextProperty ("launcher", &controller);
  engine.rootContext ()->setContextProperty ("serverBrowser", &servers);
  engine.rootContext ()->setContextProperty ("heroMap", &heroMap);
  engine.rootContext ()->setContextProperty ("hero3dAvailable", qEnvironmentVariable ("QT_QUICK_BACKEND") != "software" && !app.arguments ().contains ("--no-3d"));
  bool motionAllowed (true);
#ifdef _WIN32
  BOOL clientAnimation (TRUE);
  if (SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &clientAnimation, 0))
    motionAllowed = clientAnimation != FALSE;
#endif
  engine.rootContext ()->setContextProperty ("heroMotionAllowed", motionAllowed);
  engine.rootContext ()->setContextProperty ("serverNetworkEnabled", !app.arguments ().contains ("--smoke-test"));
  QObject::connect (&engine, &QQmlApplicationEngine::objectCreationFailed,
                    &app, [] {QCoreApplication::exit (1);}, Qt::QueuedConnection);
  engine.load (QUrl ("qrc:/qml/Main.qml"));
  if (engine.rootObjects ().isEmpty ())
    return 1;
  if (auto* graphicsWindow = qobject_cast<QQuickWindow*> (engine.rootObjects ().first ()))
  {
    QObject::connect (graphicsWindow, &QQuickWindow::sceneGraphInitialized, &app, [&, graphicsWindow]
    {
      if (!QSGRendererInterface::isApiRhiBased (graphicsWindow->rendererInterface ()->graphicsApi ()))
        engine.rootContext ()->setContextProperty ("hero3dAvailable", false);
    }, Qt::QueuedConnection);
  }

  if (app.arguments ().contains ("--hero-smoke-test"))
  {
    auto* window = qobject_cast<QQuickWindow*> (engine.rootObjects ().first ());
    if (!window) return 1;
    if (app.arguments ().contains ("--compact")) window->resize (940, 680);
    if (app.arguments ().contains ("--large")) window->resize (1600, 1000);
    if (app.arguments ().contains ("--cycle-maps"))
    {
      const auto maps (controller.homeMapIds ());
      for (qsizetype i (0); i < maps.size (); ++i)
        QTimer::singleShot (500 + i * 1000, &app, [&, id = maps[i]]
        {
          controller.setHomeMap (id);
          if (heroMap.mapId () != id || !heroMap.ready ()) app.exit (10);
        });
    }
    QTimer::singleShot (app.arguments ().contains ("--cycle-maps") ? 22000 : 5000, &app, [&, window]
    {
      const QString path (qEnvironmentVariable ("IW4X_GUI_SCREENSHOT"));
      if (!QSGRendererInterface::isApiRhiBased (window->rendererInterface ()->graphicsApi ())) {app.exit (8); return;}
      auto* hero (window->findChild<QQuickItem*> ("homeHero"));
      if (!hero || hero->height () > 420.5 || hero->width () > 1320.5) {app.exit (9); return;}
      if (!heroMap.ready ()) {app.exit (7); return;}
      if (!path.isEmpty () && !window->grabWindow ().save (path)) {app.exit (3); return;}
      auto* backdrop (window->findChild<QQuickItem*> ("mapBackdrop"));
      const QString capture (qEnvironmentVariable ("IW4X_MAP_CAPTURE"));
      if (!backdrop || capture.isEmpty ()) {app.exit (backdrop ? 0 : 7); return;}
      auto result (backdrop->grabToImage (QSize (1600, qRound (1600 * backdrop->height () / backdrop->width ()))));
      if (result.isNull ()) {app.exit (3); return;}
      QObject::connect (result.get (), &QQuickItemGrabResult::ready, &app, [&, result, capture]
      {app.exit (result->saveToFile (capture) ? 0 : 3);});
    });
    QTimer::singleShot (30000, &app, [&app] {app.exit (5);});
  }

  // Exercise the embedded pages and render a frame without installing or
  // updating anything. Useful on CI with QT_QPA_PLATFORM=offscreen.
  if (app.arguments ().contains ("--smoke-test"))
  {
    auto* window = qobject_cast<QQuickWindow*> (engine.rootObjects ().first ());
    if (!window)
      return 1;
    if (app.arguments ().contains ("--compact"))
      window->resize (940, 680);
    QTimer::singleShot (150, &app, [window] {window->setProperty ("page", 1);});
    const auto capture ([window] (const QString& suffix)
    {
      const QString path (qEnvironmentVariable ("IW4X_GUI_SCREENSHOT"));
      if (!path.isEmpty ())
        window->grabWindow ().save (path + suffix + ".png");
    });
    QTimer::singleShot (300, &app, [capture] {capture (".servers");});
    QTimer::singleShot (400, &app, [window] {window->setProperty ("page", 2);});
    QTimer::singleShot (600, &app, [capture] {capture (".downloads");});
    QTimer::singleShot (700, &app, [window] {window->setProperty ("page", 4);});
    QTimer::singleShot (900, &app, [capture] {capture (".settings");});
    QTimer::singleShot (1000, &app, [window] {window->setProperty ("page", 3);});
    QTimer::singleShot (1150, &app, [capture] {capture (".mods");});
    QTimer::singleShot (1250, &app, [window] {window->setProperty ("page", 0);});
    QTimer::singleShot (1400, &app, [window, &app]
    {
      const QImage frame (window->grabWindow ());
      if (frame.isNull ())
        app.exit (2);
      else
      {
        const QString path (qEnvironmentVariable ("IW4X_GUI_SCREENSHOT"));
        app.exit (!path.isEmpty () && !frame.save (path) ? 3 : 0);
      }
    });
  }
  if (app.arguments ().contains ("--server-smoke-test"))
  {
    auto* window = qobject_cast<QQuickWindow*> (engine.rootObjects ().first ());
    if (!window)
      return 1;
    if (app.arguments ().contains ("--compact"))
      window->resize (940, 680);
    QObject::connect (&servers, &ServerBrowser::changed, &app, [&]
    {
      if (servers.loading ())
        return;
      QObject::disconnect (&servers, &ServerBrowser::changed, &app, nullptr);
      QTimer::singleShot (500, &app, [&, window]
      {
        // Exercise the actual QML header handlers, including direction toggles.
        for (const int column: {1, 2, 3, 0})
        {
          auto* heading (window->findChild<QObject*> ("serverSort" + QString::number (column)));
          if (!heading || !QMetaObject::invokeMethod (heading, "clicked") ||
              servers.sortColumn () != column || servers.sortDescending () != (column == 0) ||
              !QMetaObject::invokeMethod (heading, "clicked") ||
              servers.sortDescending () == (column == 0))
          {
            app.exit (6);
            return;
          }
        }
        servers.sort (0); // Restore the default busiest-first presentation.
        qInfo () << "Master servers:" << servers.total () << "players:" << servers.players () << servers.error ();
        const QString path (qEnvironmentVariable ("IW4X_GUI_SCREENSHOT"));
        const bool captured (path.isEmpty () || window->grabWindow ().save (path));
        app.exit (!servers.error ().isEmpty () ? 4 : !captured ? 3 : 0);
      });
    });
    window->setProperty ("page", 1);
    QTimer::singleShot (20000, &app, [&app] {app.exit (5);});
  }
  return app.exec ();
}
