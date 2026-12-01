// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "controller.hxx"
#include "server-browser.hxx"
#include "hero-map.hxx"
#include "launcher-shortcut.hxx"
#include "startup-options.hxx"
#include "gui-update.hxx"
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
#include <QElapsedTimer>
#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <launcher/launcher-log.hxx>
#include <launcher/launcher-utility.hxx>
#include <cstdio>
#include <cstdlib>
#include <string_view>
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
  bool softwareScene (false);
  for (int i (1); i < argc; ++i) if (std::string_view (argv[i]) == "--no-3d") softwareScene = true;
#ifdef _WIN32
  // Wine/CrossOver can launch the game without a working D3D11 Qt renderer.
  const auto ntdll (GetModuleHandleW (L"ntdll.dll"));
  const bool wine (ntdll && GetProcAddress (ntdll, "wine_get_version"));
  if (wine && !qEnvironmentVariableIsSet ("QT_QUICK_BACKEND")) softwareScene = true;
#endif
  if (softwareScene) qputenv ("QT_QUICK_BACKEND", "software");
  QGuiApplication app (argc, argv);
  app.setApplicationName ("IW4x Launcher");
  app.setOrganizationName ("IW4x");
  app.setDesktopFileName ("iw4x-launcher");
  app.setWindowIcon (QIcon (":/artwork/launcher.ico"));
  QQuickStyle::setStyle ("Basic");
  if (app.arguments ().contains ("--create-desktop-shortcut"))
  {
    QString path (QStandardPaths::writableLocation (QStandardPaths::DesktopLocation) + "/IW4x Launcher.lnk");
    for (const auto& argument: app.arguments ())
      if (argument.startsWith ("--shortcut-output=")) path = argument.mid (18);
    try {createLauncherShortcut (path, app.applicationFilePath ()); return 0;}
    catch (const std::exception& e) {qWarning () << e.what (); return 1;}
  }
  // Render checks must never read or overwrite normal user preferences.
  std::unique_ptr<QTemporaryDir> smokeSettings;
  const bool smoke (app.arguments ().contains ("--smoke-test") ||
                    app.arguments ().contains ("--camo-configure-smoke-test") ||
                    app.arguments ().contains ("--weapon-preview-smoke-test") ||
                    app.arguments ().contains ("--server-smoke-test") ||
                    app.arguments ().contains ("--hero-smoke-test"));
  if (smoke && (app.windowIcon ().isNull () || app.windowIcon ().pixmap (32, 32).isNull ())) return 13;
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
  GuiUpdate launcherUpdates;
  launcherUpdates.canInstall = [&] {return !controller.operationRunning ();};
  QObject::connect (&launcherUpdates, &GuiUpdate::changed, &controller, [&] {controller.setLauncherUpdating (launcherUpdates.installing ());});
  // Render checks use only local fixtures unless a catalogue URL is supplied.
  if (smoke) controller.setModCatalogueUrl ({});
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
  if (smoke) for (const auto& argument: app.arguments ())
    if (argument.startsWith ("--catalogue-url=")) controller.setModCatalogueUrl (argument.mid (16));
  ServerBrowser servers;
  // CI can exercise optional 3D assets without embedding them in the installer.
  if (smoke && qEnvironmentVariableIsSet ("IW4X_GUI_BACKGROUND_PACK"))
    QResource::registerResource (qEnvironmentVariable ("IW4X_GUI_BACKGROUND_PACK"));
  if (smoke) for (const auto& argument: app.arguments ())
    if (argument.startsWith ("--hero-map=")) controller.setHomeMap (argument.mid (11));
  HeroMap heroMap;
  QObject::connect (&controller, &LauncherController::serverLaunched, &servers, &ServerBrowser::recordRecent);
  heroMap.setMapId (controller.homeMap ());
  QObject::connect (&controller, &LauncherController::homeMapChanged, &heroMap, [&] {heroMap.setMapId (controller.homeMap ());});
  QObject::connect (&servers, &ServerBrowser::joinRequested, &controller, &LauncherController::joinServer);
  QQmlApplicationEngine engine;
  engine.rootContext ()->setContextProperty ("launcher", &controller);
  engine.rootContext ()->setContextProperty ("launcherUpdates", &launcherUpdates);
  engine.rootContext ()->setContextProperty ("camoConfigurator", controller.camoConfigurator ());
  engine.rootContext ()->setContextProperty ("serverBrowser", &servers);
  engine.rootContext ()->setContextProperty ("heroMap", &heroMap);
  engine.rootContext ()->setContextProperty ("hero3dAvailable", qEnvironmentVariable ("QT_QUICK_BACKEND") != "software" && !app.arguments ().contains ("--no-3d"));
  bool motionAllowed (true);
#ifdef _WIN32
  BOOL clientAnimation (TRUE);
  if (SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &clientAnimation, 0))
    motionAllowed = clientAnimation != FALSE;
#endif
  // Exercise reduced-motion layouts without changing the host's preferences.
  if (smoke && app.arguments ().contains ("--reduced-motion")) motionAllowed = false;
  engine.rootContext ()->setContextProperty ("heroMotionAllowed", motionAllowed);
  engine.rootContext ()->setContextProperty ("serverNetworkEnabled", !app.arguments ().contains ("--smoke-test"));
  QObject::connect (&engine, &QQmlApplicationEngine::objectCreationFailed,
                    &app, [] {QCoreApplication::exit (1);}, Qt::QueuedConnection);
  engine.load (QUrl ("qrc:/qml/Main.qml"));
  if (engine.rootObjects ().isEmpty ())
    return 1;
  if (!smoke) QTimer::singleShot (0, &app, [&]
  {
    try
    {
      const auto options (parseStartupOptions (app.arguments ()));
      if (!options.root.isEmpty ())
      {
        if (!QDir::isAbsolutePath (options.root) || !QFileInfo (QDir (options.root).filePath ("iw4mp.exe")).isFile ())
          throw std::runtime_error ("The requested game directory must be an absolute path containing iw4mp.exe. Your saved directory was not changed.");
        controller.inspectDirectory (QUrl::fromLocalFile (options.root));
      }
      if (options.architecture) controller.setArchitecture (*options.architecture);
      if (options.jobs) controller.setJobs (*options.jobs);
      if (options.prerelease) controller.setPrerelease (true);
      if (!options.proxy.isEmpty ()) controller.setProxy (options.proxy);
      controller.setSessionOptions (options.offline, options.forceSteamRuntime, options.gameArguments);
      for (const auto& arg: app.arguments ())
        if (arg.startsWith ("--launcher-update-error=")) controller.attentionNeeded (QObject::tr ("The launcher installer failed. Your previous launcher remains available. Installer log: %1").arg (arg.mid (24)));
      QSettings settings (QSettings::defaultFormat (), QSettings::UserScope, "IW4x", "LauncherGUI");
      if (!options.noProtocol && settings.value ("protocolEnabled", false).toBool ()) registerLauncherProtocol (GuiUpdate::executable ());
      const auto begin ([&, options]
      {
        controller.setStartupWaiting (false);
        if (options.selfUpdateOnly)
        {
          if (launcherUpdates.version ().isEmpty ()) {controller.attentionNeeded (QObject::tr ("Launcher self-updates require a packaged release.")); return;}
          auto connection (std::make_shared<QMetaObject::Connection> ());
          *connection = QObject::connect (&launcherUpdates, &GuiUpdate::changed, &app, [&, connection]
          {if (!launcherUpdates.busy ()) {QObject::disconnect (*connection); if (launcherUpdates.available ()) launcherUpdates.install ();}});
          launcherUpdates.check (); return;
        }
        if (!options.server.isEmpty ()) controller.joinServer (options.server);
        else if (options.skipLaunch) controller.update ();
        else if (options.launch) controller.launchSelected ();
        else if (!options.noSelfUpdate && !options.offline) launcherUpdates.check ();
        if ((!options.server.isEmpty () || options.skipLaunch || options.launch) && !options.noSelfUpdate && !options.offline)
        {
          auto* idle (new QTimer (&app)); idle->setInterval (1000);
          QObject::connect (idle, &QTimer::timeout, &app, [&, idle]
          {if (!controller.busy ()) {idle->stop (); idle->deleteLater (); launcherUpdates.check ();}});
          idle->start ();
        }
      });
#ifdef _WIN32
      if (options.waitPid)
      {
        if (options.waitPid == GetCurrentProcessId ()) throw std::runtime_error ("Cannot wait for the launcher's own process.");
        HANDLE process (OpenProcess (SYNCHRONIZE, FALSE, options.waitPid));
        if (!process && GetLastError () != ERROR_INVALID_PARAMETER) throw std::runtime_error ("Could not inspect the game process. Close the game and try again.");
        if (process)
        {
          auto handle (std::shared_ptr<void> (process, [] (void* value) {CloseHandle (value);}));
          auto* timer (new QTimer (&app)); timer->setInterval (100);
          auto elapsed (std::make_shared<QElapsedTimer> ()); elapsed->start ();
          controller.setStartupWaiting (true);
          QObject::connect (timer, &QTimer::timeout, &app, [&, timer, handle, elapsed, begin]
          {
            const DWORD result (WaitForSingleObject (handle.get (), 0));
            if (result == WAIT_TIMEOUT && elapsed->elapsed () < 30000) return;
            timer->stop (); timer->deleteLater (); controller.setStartupWaiting (false);
            if (result == WAIT_OBJECT_0) begin ();
            else controller.attentionNeeded (QObject::tr ("The game has not exited. Close it before updating; no game files were changed."));
          });
          timer->start (); return;
        }
      }
#endif
      begin ();
    }
    catch (const std::exception& error) {controller.attentionNeeded (QString::fromUtf8 (error.what ()));}
  });
  if (auto* graphicsWindow = qobject_cast<QQuickWindow*> (engine.rootObjects ().first ()))
  {
    graphicsWindow->setIcon (app.windowIcon ());
    QObject::connect (graphicsWindow, &QQuickWindow::sceneGraphInitialized, &app, [&, graphicsWindow]
    {
      if (!QSGRendererInterface::isApiRhiBased (graphicsWindow->rendererInterface ()->graphicsApi ()))
        engine.rootContext ()->setContextProperty ("hero3dAvailable", false);
    }, Qt::QueuedConnection);
  }

  if (app.arguments ().contains ("--weapon-preview-smoke-test"))
  {
    QString game, library;
    for (const auto& argument: app.arguments ())
    {
      if (argument.startsWith ("--weapon-game=")) game = argument.mid (14);
      if (argument.startsWith ("--weapon-library=")) library = argument.mid (17);
    }
    if (library.isEmpty ()) return 40;
    if (game.isEmpty ()) game = smokeSettings->path () + "/game";
    auto* model (controller.camoConfigurator ());
    try {model->open (game, library); model->previewWeapon (0);}
    catch (const std::exception& e) {qWarning () << e.what (); return 41;}
    auto* weapon (qobject_cast<WeaponPreview*> (model->weaponPreview ()));
    auto* poll (new QTimer (&app)); poll->start (100);
    QObject::connect (poll, &QTimer::timeout, &app, [&, poll, weapon]
    {
      if (!weapon->ready ()) {qWarning () << weapon->message (); app.exit (42); return;}
      poll->stop ();
      QTimer::singleShot (2000, &app, [&, weapon]
      {
        QQuickWindow* preview (nullptr);
        for (auto* w: QGuiApplication::allWindows ())
          if (w->objectName () == "camoWeaponWindow") preview = qobject_cast<QQuickWindow*> (w);
        if (!preview || !QSGRendererInterface::isApiRhiBased (preview->rendererInterface ()->graphicsApi ())) {app.exit (43); return;}
        const auto frame (preview->grabWindow ());
        const auto texture (QImage::fromData (QByteArray::fromBase64 (weapon->texture ().section (',', 1).toLatin1 ())));
        const QString texturePath (qEnvironmentVariable ("IW4X_GUI_SCREENSHOT"));
        if (!texturePath.isEmpty ()) texture.save (texturePath + ".texture.png");
        const QString path (qEnvironmentVariable ("IW4X_GUI_SCREENSHOT"));
        if (frame.isNull () || (!path.isEmpty () && !frame.save (path))) {app.exit (44); return;}
        int visiblePixels (0);
        for (int y (frame.height () / 4); y < frame.height () * 3 / 4; ++y)
          for (int x (frame.width () / 4); x < frame.width () * 3 / 4; ++x)
          {
            const auto pixel (frame.pixelColor (x, y));
            if (pixel.lightness () > 55) ++visiblePixels;
          }
        if (visiblePixels < 1000) {app.exit (46); return;}
        if (app.arguments ().contains ("--weapon-cycle-test"))
        {
          QQuickWindow* configuration (nullptr);
          for (auto* w: QGuiApplication::allWindows ())
            if (w->objectName () == "camoConfigurationWindow") configuration = qobject_cast<QQuickWindow*> (w);
          if (!configuration) {app.exit (47); return;}
          auto previousFrame (std::make_shared<QImage> (frame));
          auto previousTexture (std::make_shared<QString> (weapon->texture ()));
          auto slot (std::make_shared<int> (1));
          auto* cycle (new QTimer (&app));
          configuration->setProperty ("selectedSlot", 1);
          QObject::connect (cycle, &QTimer::timeout, &app,
            [&, weapon, preview, configuration, previousFrame, previousTexture, slot, path, cycle]
          {
            const auto after (preview->grabWindow ());
            int changed (0);
            for (int y (after.height () / 4); y < after.height () * 3 / 4; ++y)
              for (int x (after.width () / 4); x < after.width () * 3 / 4; ++x)
                if (previousFrame->pixel (x, y) != after.pixel (x, y)) ++changed;
            if (*slot == 1 && !path.isEmpty ()) after.save (path + ".woodland.png");
            qInfo () << "Live preview step" << *slot << "CPU texture changed:" << (*previousTexture != weapon->texture ()) << "rendered weapon pixels changed:" << changed;
            if (*previousTexture == weapon->texture () || changed < 5000) {app.exit (48); return;}
            *previousFrame = after; *previousTexture = weapon->texture ();
            if (*slot == 8)
            {cycle->stop (); qInfo () << "Verified all eight slot previews and an individual camo override without applying files"; app.exit (0); return;}
            ++*slot;
            if (*slot < 8) configuration->setProperty ("selectedSlot", *slot);
            else
            {
              auto* configurator (controller.camoConfigurator ());
              configurator->choose (7, configurator->selections ()[0]);
            }
          });
          cycle->start (700);
          return;
        }
        qInfo () << "Verified bundled UMP45 mesh, selected camo texture and native 3D window:" << weapon->geometry ()->vertexData ().size () / 32 << "vertices";
        app.exit (0);
      });
    });
    QTimer::singleShot (60000, &app, [&] {app.exit (45);});
  }

  if (app.arguments ().contains ("--camo-configure-smoke-test"))
  {
    auto* window = qobject_cast<QQuickWindow*> (engine.rootObjects ().first ());
    if (!window) return 1;
    window->setProperty ("page", 3);
    if (auto* mods = window->findChild<QObject*> ("modsPage")) mods->setProperty ("catalogue", true);
    auto* poll = new QTimer (&app);
    auto requested = std::make_shared<bool> (false);
    QObject::connect (poll, &QTimer::timeout, &app, [&, poll, requested, window]
    {
      if (controller.busy () || controller.modCatalogueLoading ()) return;
      QVariantMap library;
      for (const auto& row: controller.modCatalog ()) if (row.toMap ().value ("kind") == "camo-library") library = row.toMap ();
      if (library.isEmpty ()) return;
      const QString id (library.value ("id").toString ()), folder (library.value ("folder").toString ());
      if (!library.value ("installed").toBool ())
      {
        if (*requested) {app.exit (20); poll->stop (); return;}
        *requested = true; controller.installCatalogMod (id); return;
      }
      poll->stop ();
      controller.configureCatalogMod (id);
      auto* model (controller.camoConfigurator ());
      if (!model->opened () || model->camos ().isEmpty ()) {app.exit (21); return;}
      if (model->presets ().size () != 9 || model->originals ().size () != 8) {app.exit (28); return;}
      const QString preset (model->presets ()[1].toMap ()["id"].toString ());
      const auto beforeDraft (camo_library::selection (controller.gameDirectory ()));
      model->choosePreset (preset);
      if (model->selectedPreset () != preset || !model->dirty () || camo_library::selection (controller.gameDirectory ()) != beforeDraft) {app.exit (29); return;}
      for (const auto& selected: model->selections ())
      {
        bool correct (false);
        for (const auto& camo: model->camos ()) if (camo.toMap ()["id"] == selected) correct = camo.toMap ()["group"] == preset;
        if (!correct) {app.exit (30); return;}
      }
      const QString chosen (model->camos ().last ().toMap ()["id"].toString ());
      model->choose (0, chosen);
      if (!model->selectedPreset ().isEmpty ()) {app.exit (31); return;}
      model->apply ();
      if (model->failed ()) {qWarning () << model->message (); app.exit (22); return;}
      model->close (); controller.configureCatalogMod (id);
      if (!model->opened () || model->selections ().first () != chosen || model->dirty () || controller.activeMod () != "Example mod") {app.exit (23); return;}
      const auto applied (model->appliedSelections ());
      model->choosePreset (model->presets ()[2].toMap ()["id"].toString ());
      model->choose (1, model->camos ().first ().toMap ()["id"].toString ());
      if (!model->dirty () || model->appliedSelections () != applied || !model->selectedPreset ().isEmpty ()) {app.exit (32); return;}
      QQuickWindow* configuration (nullptr);
      for (auto* candidate: QGuiApplication::allWindows ())
        if (candidate->objectName () == "camoConfigurationWindow") configuration = qobject_cast<QQuickWindow*> (candidate);
      if (!configuration) {app.exit (24); return;}
      if (app.arguments ().contains ("--compact")) configuration->resize (900, 650);
      QTimer::singleShot (600, &app, [&, configuration, window, id, folder]
      {
        auto* choices = configuration->findChild<QQuickItem*> ("camoChoiceGrid");
        auto* comparison = configuration->findChild<QQuickItem*> ("camoComparison");
        if (!choices || choices->height () < 100 || !comparison || comparison->height () > 180) {app.exit (33); return;}
        const QString path (qEnvironmentVariable ("IW4X_GUI_SCREENSHOT"));
        if (!path.isEmpty () && (!configuration->grabWindow ().save (path + ".configure.png") || !window->grabWindow ().save (path + ".catalogue.png"))) {app.exit (25); return;}
        controller.uninstallCatalogMod (id);
        if (QFileInfo::exists (controller.gameDirectory () + "/userraw/zz_launcher_camo_selection.iwd") ||
            QFileInfo::exists (controller.gameDirectory () + "/camo-packs/" + folder)) {app.exit (27); return;}
        qInfo () << "Verified nine presets, custom overrides, original previews/fallback, draft isolation, Apply, persistence and uninstall/restore; full mod selection retained.";
        app.exit (0);
      });
    });
    poll->start (25);
    QTimer::singleShot (30000, &app, [&] {app.exit (26);});
  }

  if (app.arguments ().contains ("--hero-smoke-test"))
  {
    auto* window = qobject_cast<QQuickWindow*> (engine.rootObjects ().first ());
    if (!window) return 1;
    if (app.arguments ().contains ("--compact")) window->resize (940, 680);
    if (app.arguments ().contains ("--large")) window->resize (1600, 1000);
    if (app.arguments ().contains ("--qhd")) window->resize (2560, 1440);
    if (app.arguments ().contains ("--ultrawide")) window->resize (3440, 1440);
    if (app.arguments ().contains ("--portrait")) window->resize (940, 1200);
    const QSize renderSize (window->size ());
    // Windows can apply initial placement after the first resize request.
    QTimer::singleShot (200, &app, [window, renderSize] {window->showNormal (); window->resize (renderSize);});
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
    QTimer::singleShot (app.arguments ().contains ("--cycle-maps") ? 22000 : 5000, &app, [&, window, renderSize]
    {
      const QString path (qEnvironmentVariable ("IW4X_GUI_SCREENSHOT"));
      if (window->size () != renderSize) {app.exit (12); return;}
      if (!QSGRendererInterface::isApiRhiBased (window->rendererInterface ()->graphicsApi ())) {app.exit (8); return;}
      auto* hero (window->findChild<QQuickItem*> ("homeHero"));
      if (!hero || hero->height () < 240 || hero->width () < 1 ||
          hero->width () > window->width () || hero->height () > window->height ()) {app.exit (9); return;}
      // The hero should use the content width and spare height at every size.
      if (qAbs (hero->width () - (window->width () - 246)) > 1 ||
          hero->height () < window->height () - 450) {app.exit (9); return;}
      auto* selector (window->findChild<QQuickItem*> ("heroMapSelector"));
      auto* pause (window->findChild<QQuickItem*> ("heroPauseButton"));
      // Hidden layout children are deliberately not positioned by RowLayout
      // (for example when Windows has disabled client-area animations).
      if (!selector || !pause || (pause->isVisible () &&
          (qAbs (selector->y () - pause->y ()) > 0.5 ||
           qAbs (selector->height () - pause->height ()) > 0.5)))
      {
        qWarning () << "Hero controls are missing or misaligned:" << selector << pause;
        if (selector) qWarning () << "Map selector:" << selector->position () << selector->size ();
        if (pause) qWarning () << "Pause button:" << pause->position () << pause->size () << "visible:" << pause->isVisible ();
        app.exit (11); return;
      }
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
    QTimer::singleShot (1175, &app, [window]
    {if (auto* mods = window->findChild<QObject*> ("modsPage")) mods->setProperty ("catalogue", true);});
    QTimer::singleShot (1300, &app, [capture] {capture (".catalogue");});
    if (app.arguments ().contains ("--mods-fixture"))
    {
      QTimer::singleShot (1340, &app, [window]
      {if (auto* dialog = window->findChild<QObject*> ("modRemovalDialog")) QMetaObject::invokeMethod (dialog, "open");});
      QTimer::singleShot (1450, &app, [capture] {capture (".uninstall");});
      QTimer::singleShot (1500, &app, [window]
      {if (auto* dialog = window->findChild<QObject*> ("modRemovalDialog")) QMetaObject::invokeMethod (dialog, "close");});
    }
    QTimer::singleShot (1550, &app, [window] {window->setProperty ("page", 0);});
    if (app.arguments ().contains ("--integration-fixture"))
    {
      QTimer::singleShot (1700, &app, [window]
      {window->setProperty ("page", 4); if (auto* dialog = window->findChild<QObject*> ("steamIntegrationDialog")) QMetaObject::invokeMethod (dialog, "open");});
      QTimer::singleShot (1850, &app, [capture] {capture (".steam-integration");});
      QTimer::singleShot (2000, &app, [window]
      {
        if (auto* dialog = window->findChild<QObject*> ("steamIntegrationDialog")) QMetaObject::invokeMethod (dialog, "close");
        if (auto* dialog = window->findChild<QObject*> ("bridgeIntegrationDialog")) QMetaObject::invokeMethod (dialog, "open");
      });
      QTimer::singleShot (2200, &app, [capture] {capture (".bridge-integration");});
      QTimer::singleShot (2400, &app, [window]
      {if (auto* dialog = window->findChild<QObject*> ("bridgeIntegrationDialog")) QMetaObject::invokeMethod (dialog, "close");});
    }
    QTimer::singleShot (app.arguments ().contains ("--integration-fixture") ? 2600 : 1650, &app, [window, &app]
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
