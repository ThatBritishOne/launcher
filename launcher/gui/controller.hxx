// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include "hero-catalog.hxx"
#include "remote-catalog.hxx"
#include "camo-configurator.hxx"
#include <QSettings>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <thread>

class LauncherController: public QObject
{
  Q_OBJECT
  Q_PROPERTY(QString modCatalogueUrl READ modCatalogueUrl WRITE setModCatalogueUrl NOTIFY modsChanged)
  Q_PROPERTY(QString modCatalogueStatus READ modCatalogueStatus NOTIFY modsChanged)
  Q_PROPERTY(bool modCatalogueLoading READ modCatalogueLoading NOTIFY modsChanged)
  Q_PROPERTY(bool modCatalogueDownloading READ modCatalogueDownloading NOTIFY modsChanged)
  Q_PROPERTY(QVariantList modCatalog READ modCatalog NOTIFY modsChanged)
  Q_PROPERTY(QVariantList mods READ mods NOTIFY modsChanged)
  Q_PROPERTY(QString activeModName READ activeModName NOTIFY modsChanged)
  Q_PROPERTY(QString activeMod READ activeMod WRITE setActiveMod NOTIFY modsChanged)
  Q_PROPERTY(QString modsMessage READ modsMessage NOTIFY modsChanged)
  Q_PROPERTY(QString homeMap READ homeMap WRITE setHomeMap NOTIFY homeMapChanged)
  Q_PROPERTY(QStringList homeMapIds READ homeMapIds CONSTANT)
  Q_PROPERTY(QStringList homeMapNames READ homeMapNames CONSTANT)
  Q_PROPERTY(QString version READ version CONSTANT)
  Q_PROPERTY(QString gameDirectory READ gameDirectory NOTIFY stateChanged)
  Q_PROPERTY(bool containsGame READ containsGame NOTIFY stateChanged)
  Q_PROPERTY(bool clientInstalled READ clientInstalled NOTIFY stateChanged)
  Q_PROPERTY(QString clientVersion READ clientVersion NOTIFY stateChanged)
  Q_PROPERTY(int architecture READ architecture WRITE setArchitecture NOTIFY stateChanged)
  Q_PROPERTY(QString launchArguments READ launchArguments WRITE setLaunchArguments NOTIFY stateChanged)
  Q_PROPERTY(int jobs READ jobs WRITE setJobs NOTIFY stateChanged)
  Q_PROPERTY(bool prerelease READ prerelease WRITE setPrerelease NOTIFY stateChanged)
  Q_PROPERTY(bool updateBeforePlay READ updateBeforePlay WRITE setUpdateBeforePlay NOTIFY stateChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
  Q_PROPERTY(QString status READ status NOTIFY stateChanged)
  Q_PROPERTY(QString error READ error NOTIFY stateChanged)
  Q_PROPERTY(QStringList messages READ messages NOTIFY stateChanged)
  Q_PROPERTY(QVariantList transfers READ transfers NOTIFY stateChanged)
  Q_PROPERTY(double progress READ progress NOTIFY stateChanged)
  Q_PROPERTY(QString progressText READ progressText NOTIFY stateChanged)
  Q_PROPERTY(QString speed READ speed NOTIFY stateChanged)
  Q_PROPERTY(QString eta READ eta NOTIFY stateChanged)
  Q_PROPERTY(QString operationClient READ operationClient NOTIFY stateChanged)
public:
  explicit LauncherController (QObject* parent = nullptr);
  ~LauncherController ();
  QString modCatalogueUrl () const {return remote_catalog_.url ();}
  QString modCatalogueStatus () const {return remote_catalog_.status ();}
  bool modCatalogueLoading () const {return remote_catalog_.loading ();}
  bool modCatalogueDownloading () const {return remote_catalog_.downloading ();}
  void setModCatalogueUrl (const QString&);
  Q_INVOKABLE void refreshCatalogue (bool force = false);
  Q_INVOKABLE void cancelModDownload () {remote_catalog_.cancel ();}
  QVariantList modCatalog () const {return mod_catalog_;}
  CamoConfigurator* camoConfigurator () {return &camo_configurator_;}
  Q_INVOKABLE void configureCatalogMod (const QString&);
  Q_INVOKABLE void installCatalogMod (const QString&);
  Q_INVOKABLE void updateCatalogMod (const QString&);
  Q_INVOKABLE void uninstallCatalogMod (const QString&);
  QVariantList mods () const {return mods_;}
  QString activeModName () const;
  QString activeMod () const {return active_mod_;}
  QString modsMessage () const {return mods_message_;}
  void setActiveMod (const QString&);
  Q_INVOKABLE void refreshMods ();
  Q_INVOKABLE void openModsDirectory ();
  QString homeMap () const {return home_map_;}
  QStringList homeMapIds () const {return hero::ids ();}
  QStringList homeMapNames () const {return hero::names ();}
  void setHomeMap (const QString&);
  QString version () const;
  QString gameDirectory () const {return directory_;}
  bool containsGame () const {return contains_game_;}
  bool clientInstalled () const {return installed_;}
  QString clientVersion () const {return client_version_;}
  int architecture () const {return architecture_;}
  QString launchArguments () const {return arguments_;}
  int jobs () const {return jobs_;}
  bool prerelease () const {return prerelease_;}
  bool updateBeforePlay () const {return update_before_play_;}
  bool busy () const {return busy_;}
  QString status () const {return status_;}
  QString error () const {return error_;}
  QStringList messages () const {return messages_;}
  QVariantList transfers () const {return transfers_;}
  double progress () const {return progress_;}
  QString progressText () const {return progress_text_;}
  QString speed () const {return speed_;}
  QString eta () const {return eta_;}
  QString operationClient () const {return operation_client_;}
  void setArchitecture (int);
  void setLaunchArguments (QString);
  void setJobs (int);
  void setPrerelease (bool);
  void setUpdateBeforePlay (bool);
  Q_INVOKABLE void inspectDirectory (const QUrl&);
  Q_INVOKABLE void play ();
  Q_INVOKABLE void update ();
  Q_INVOKABLE void retry ();
  Q_INVOKABLE void joinServer (const QString& address);
  Q_INVOKABLE void openDirectory ();
  Q_INVOKABLE void openLogs ();
Q_SIGNALS:
  void modsChanged ();
  void homeMapChanged ();
  void stateChanged ();
  void operationStarted ();
  void attentionNeeded (QString message);
private:
  void beginCatalogInstall (const QString&, bool updating);
  void recoverModUpdates ();
  QString modSettingsKey () const;
  void refreshState ();
  void saveSettings ();
  void start (bool launch, const QString& server = {});
  void recordStatus (const QString&);
  QVariantList mods_, mod_catalog_;
  QString active_mod_, mods_message_;
  QString home_map_ {"mp_highrise"};
  QSettings settings_;
  RemoteCatalog remote_catalog_;
  CamoConfigurator camo_configurator_;
  std::thread worker_;
  QString directory_, arguments_, client_version_, error_, status_;
  QString progress_text_, speed_, eta_, operation_client_, retry_server_;
  QStringList messages_;
  QVariantList transfers_;
  int architecture_ {0}, jobs_ {8};
  bool contains_game_ {false}, installed_ {false}, busy_ {false};
  bool prerelease_ {false}, update_before_play_ {true}, retry_launch_ {false};
  double progress_ {0};
};
