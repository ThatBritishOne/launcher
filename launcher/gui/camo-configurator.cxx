// SPDX-License-Identifier: GPL-3.0-or-later
#include "camo-configurator.hxx"
#include "camo-preview.hxx"
#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <stdexcept>
#include <launcher/launcher-service.hxx>
#include <launcher/launcher-utility.hxx>

QStringList CamoConfigurator::selections () const
{
  QStringList result;
  for (const auto& slot: camo_library::slots ()) result.append (choices_[slot].toString ());
  return result;
}

QStringList CamoConfigurator::appliedSelections () const
{
  QStringList result;
  for (const auto& slot: camo_library::slots ()) result.append (applied_choices_[slot].toString ());
  return result;
}

QString CamoConfigurator::selectedPreset () const
{
  for (auto i (preset_choices_.begin ()); i != preset_choices_.end (); ++i)
    if (i.value () == choices_) return i.key ();
  return {};
}

void CamoConfigurator::choosePreset (const QString& id)
{
  if (!opened_ || !preset_choices_.contains (id)) return;
  choices_ = preset_choices_.value (id);
  failed_ = false; message_ = tr ("Preset selected for all eight slots. You can customise individual slots before pressing Apply.");
  Q_EMIT changed ();
}

void CamoConfigurator::open (const QString& game, const QString& archive)
{
  auto library (camo_library::load (archive));
  QVariantList camos;
  for (const auto& value: library.manifest["camos"].toArray ())
  {
    auto camo (value.toObject ().toVariantMap ());
    QBuffer input;
    input.setData (library.files.value (camo["thumbnail"].toString ()));
    input.open (QIODevice::ReadOnly);
    QImageReader reader (&input, "PNG");
    const QSize size (reader.size ());
    if (!size.isValid () || size.width () > 4096 || size.height () > 4096)
      throw std::runtime_error ("Unsupported camo thumbnail dimensions.");
    reader.setScaledSize (size.scaled (240, 120, Qt::KeepAspectRatio));
    const auto image (reader.read ());
    if (image.isNull ()) throw std::runtime_error ("Cannot decode a camo thumbnail.");
    QByteArray png; QBuffer output (&png); output.open (QIODevice::WriteOnly);
    if (!image.save (&output, "PNG")) throw std::runtime_error ("Cannot prepare a camo thumbnail.");
    camo["thumbnailUrl"] = "data:image/png;base64," + QString::fromLatin1 (png.toBase64 ());
    camos.append (camo);
  }
  QVariantList presets;
  QMap<QString, QJsonObject> presetChoices;
  QStringList groups;
  for (const auto& value: library.manifest["camos"].toArray ())
  {
    const QString group (value.toObject ()["group"].toString ());
    if (!group.isEmpty () && !groups.contains (group)) groups.append (group);
  }
  for (const auto& group: groups)
  {
    QJsonObject preset; bool duplicate (false);
    for (const auto& value: library.manifest["camos"].toArray ())
    {
      const auto camo (value.toObject ()); const QString slot (camo["sourceSlot"].toString ());
      if (camo["group"] != group || !camo_library::slots ().contains (slot)) continue;
      if (preset.contains (slot)) {duplicate = true; break;}
      preset[slot] = camo["id"];
    }
    if (!duplicate && preset.size () == 8)
    {presetChoices[group] = preset; presets.append (QVariantMap {{"id", group}, {"name", group}});}
  }
  const auto originals (camo_preview::originals (game));
  const auto current (camo_library::selection (game));
  QJsonObject choices (library.manifest["defaults"].toObject ());
  if (current["libraryId"] == library.manifest["id"])
    for (const auto& slot: camo_library::slots ())
      for (const auto& value: library.manifest["camos"].toArray ())
        if (value.toObject ()["id"] == current["choices"].toObject ()[slot]) choices[slot] = value.toObject ()["id"];
  applied_choices_ = current["libraryId"] == library.manifest["id"] ? current["choices"].toObject () : QJsonObject ();
  weapon_.configure (game);
  game_ = game; library_ = std::move (library); choices_ = choices; camos_ = camos;
  originals_ = originals; presets_ = presets; preset_choices_ = presetChoices;
  message_ = tr ("Choose a slot, then a camo. Close IW4x before applying; start it again to see your changes.");
  failed_ = false; opened_ = true; Q_EMIT changed ();
}

void CamoConfigurator::close ()
{weapon_.close (); opened_ = false; camos_.clear (); originals_.clear (); presets_.clear (); preset_choices_.clear (); library_ = {}; choices_ = {}; applied_choices_ = {}; Q_EMIT changed ();}

void CamoConfigurator::choose (int index, const QString& id)
{
  if (!opened_ || index < 0 || index >= 8) return;
  for (const auto& value: library_.manifest["camos"].toArray ()) if (value.toObject ()["id"] == id)
  {
    choices_[camo_library::slots ()[index]] = id;
    failed_ = false; message_ = tr ("Selection changed. Press Apply after closing IW4x."); Q_EMIT changed (); return;
  }
}

void CamoConfigurator::useDefaults ()
{if (opened_) {choices_ = library_.manifest["defaults"].toObject (); message_ = tr ("Default choices selected. Press Apply to use them."); failed_ = false; Q_EMIT changed ();}}

void CamoConfigurator::apply ()
{
  if (!opened_) return;
  try
  {
    launcher::installation_guard lock (launcher::from_utf8 (game_.toUtf8 ().toStdString ()));
    camo_library::apply (game_, library_, choices_);
    applied_choices_ = choices_;
    failed_ = false; message_ = tr ("Camos applied. Start IW4x again, then choose your camo in Create a Class.");
  }
  catch (const std::exception& e) {failed_ = true; message_ = QString::fromUtf8 (e.what ());}
  Q_EMIT changed ();
}

void CamoConfigurator::restore ()
{
  if (!opened_) return;
  try
  {
    launcher::installation_guard lock (launcher::from_utf8 (game_.toUtf8 ().toStdString ()));
    camo_library::restore (game_);
    applied_choices_ = {};
    failed_ = false; message_ = tr ("Original textures restored. Start IW4x again to see the change.");
  }
  catch (const std::exception& e) {failed_ = true; message_ = QString::fromUtf8 (e.what ());}
  Q_EMIT changed ();
}

void CamoConfigurator::previewWeapon (int slot)
{
  if (!opened_ || slot < 0 || slot >= 8) return;
  const auto id (choices_[camo_library::slots ()[slot]].toString ());
  for (const auto& value: library_.manifest["camos"].toArray ())
  {
    const auto camo (value.toObject ());
    if (camo["id"] == id)
    {weapon_.setCamo (library_.files.value ("images/" + camo["image"].toString () + ".iwi")); weapon_.open (); return;}
  }
}
