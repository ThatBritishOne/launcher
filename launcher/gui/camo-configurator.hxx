// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "camo-library.hxx"
#include "weapon-preview.hxx"
#include <QObject>
#include <QVariantList>

class CamoConfigurator: public QObject
{
  Q_OBJECT
  Q_PROPERTY(QObject* weaponPreview READ weaponPreview CONSTANT)
  Q_PROPERTY(bool opened READ opened NOTIFY changed)
  Q_PROPERTY(QString title READ title NOTIFY changed)
  Q_PROPERTY(QString message READ message NOTIFY changed)
  Q_PROPERTY(bool failed READ failed NOTIFY changed)
  Q_PROPERTY(QVariantList camos READ camos NOTIFY changed)
  Q_PROPERTY(QStringList selections READ selections NOTIFY changed)
  Q_PROPERTY(QStringList appliedSelections READ appliedSelections NOTIFY changed)
  Q_PROPERTY(QVariantList originals READ originals NOTIFY changed)
  Q_PROPERTY(QVariantList presets READ presets NOTIFY changed)
  Q_PROPERTY(QString selectedPreset READ selectedPreset NOTIFY changed)
  Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
public:
  QObject* weaponPreview () {return &weapon_;}
  Q_INVOKABLE void previewWeapon (int slot);
  bool opened () const {return opened_;}
  QString title () const {return library_.manifest["name"].toString ();}
  QString message () const {return message_;}
  bool failed () const {return failed_;}
  QVariantList camos () const {return camos_;}
  QStringList selections () const;
  QStringList appliedSelections () const;
  QVariantList originals () const {return originals_;}
  QVariantList presets () const {return presets_;}
  QString selectedPreset () const;
  bool dirty () const {return opened_ && choices_ != applied_choices_;}
  Q_INVOKABLE void choosePreset (const QString&);
  void open (const QString& game, const QString& archive);
  Q_INVOKABLE void close ();
  Q_INVOKABLE void choose (int slot, const QString& id);
  Q_INVOKABLE void useDefaults ();
  Q_INVOKABLE void apply ();
  Q_INVOKABLE void restore ();
Q_SIGNALS:
  void changed ();
private:
  WeaponPreview weapon_;
  camo_library::Library library_;
  QJsonObject choices_, applied_choices_;
  QMap<QString, QJsonObject> preset_choices_;
  QVariantList camos_, originals_, presets_;
  QString game_, message_;
  bool opened_ {false}, failed_ {false};
};
