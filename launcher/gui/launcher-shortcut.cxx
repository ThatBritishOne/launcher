// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher-shortcut.hxx"
#include <QFileInfo>
#include <QFile>
#include <QDir>
#include <QSaveFile>
#include <QProcess>
#include <QStandardPaths>
#include <launcher/launcher-connect-protocol.hxx>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#include <propsys.h>
#endif

void createLauncherShortcut (const QString& file, const QString& executable)
{
#ifdef _WIN32
  const auto check ([] (HRESULT result) {if (FAILED (result)) throw std::runtime_error ("Could not create the launcher shortcut.");});
  const HRESULT initialized (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
  if (initialized != RPC_E_CHANGED_MODE) check (initialized);
  struct Apartment {bool owned; ~Apartment () {if (owned) CoUninitialize ();}} apartment {SUCCEEDED (initialized)};
  const auto release ([] (auto* value) {if (value) value->Release ();});
  IShellLinkW* pointer (nullptr);
  check (CoCreateInstance (CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**> (&pointer)));
  std::unique_ptr<IShellLinkW, decltype (release)> link (pointer, release);
  const auto target (executable.toStdWString ()), directory (QFileInfo (executable).absolutePath ().toStdWString ());
  check (link->SetPath (target.c_str ()));
  check (link->SetWorkingDirectory (directory.c_str ()));
  check (link->SetDescription (L"IW4x Launcher"));
  check (link->SetIconLocation (target.c_str (), 0));
  IPropertyStore* properties (nullptr);
  check (link->QueryInterface (IID_IPropertyStore, reinterpret_cast<void**> (&properties)));
  std::unique_ptr<IPropertyStore, decltype (release)> store (properties, release);
  const PROPERTYKEY identity {{0x9f4c2855, 0x9f79, 0x4b39, {0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3}}, 5};
  PROPVARIANT value {}; value.vt = VT_LPWSTR; value.pwszVal = const_cast<wchar_t*> (L"IW4x.Launcher");
  check (store->SetValue (identity, value)); check (store->Commit ());
  IPersistFile* persist (nullptr);
  check (link->QueryInterface (IID_IPersistFile, reinterpret_cast<void**> (&persist)));
  std::unique_ptr<IPersistFile, decltype (release)> writer (persist, release);
  check (writer->Save (file.toStdWString ().c_str (), TRUE));
#else
  (void)file; (void)executable;
  throw std::runtime_error ("This shortcut command is available on Windows.");
#endif
}

void registerLauncherProtocol (const QString& executable)
{
#ifdef _WIN32
  launcher::refresh_connect_protocol (std::filesystem::path (executable.toStdWString ()), "--open-server-link");
  wchar_t actual[32768] {}; DWORD size (sizeof actual);
  if (RegGetValueW (HKEY_CURRENT_USER, L"SOFTWARE\\Classes\\iw4x\\shell\\open\\command", nullptr, RRF_RT_REG_SZ, nullptr, actual, &size) != ERROR_SUCCESS ||
      QString::fromWCharArray (actual) != '"' + executable + "\" \"--open-server-link\" \"%1\"")
    throw std::runtime_error ("Windows could not register this launcher as the iw4x link handler.");
#else
  const QString directory (QStandardPaths::writableLocation (QStandardPaths::GenericDataLocation) + "/applications");
  if (!QDir ().mkpath (directory)) throw std::runtime_error ("Cannot create the application registration directory.");
  QString quoted (executable);
  quoted.replace ('\\', "\\\\").replace ('"', "\\\"").replace ('`', "\\`").replace ('$', "\\$").replace ('%', "%%");
  const QString path (directory + "/iw4x-launcher.desktop");
  const QString iconDirectory (QStandardPaths::writableLocation (QStandardPaths::GenericDataLocation) + "/icons/hicolor/256x256/apps");
  if (!QDir ().mkpath (iconDirectory)) throw std::runtime_error ("Cannot create the launcher icon directory.");
  QFile icon (":/artwork/icon.png"); QSaveFile iconFile (iconDirectory + "/iw4x-launcher.png");
  if (!icon.open (QIODevice::ReadOnly) || !iconFile.open (QIODevice::WriteOnly)) throw std::runtime_error ("Cannot install the launcher icon.");
  const auto iconData (icon.readAll ());
  if (iconFile.write (iconData) != iconData.size () || !iconFile.commit ()) throw std::runtime_error ("Cannot install the launcher icon.");
  QSaveFile file (path);
  const auto data (QString ("[Desktop Entry]\nType=Application\nName=IW4x Launcher\nIcon=iw4x-launcher\nExec=\"%1\" --open-server-link %u\nTerminal=false\nCategories=Game;\nMimeType=x-scheme-handler/iw4x;\n").arg (quoted).toUtf8 ());
  if (!file.open (QIODevice::WriteOnly) || file.write (data) != data.size () || !file.commit ()) throw std::runtime_error ("Cannot register the launcher application.");
  QProcess process; process.start ("xdg-mime", {"default", "iw4x-launcher.desktop", "x-scheme-handler/iw4x"});
  if (!process.waitForFinished (10000) || process.exitCode () != 0) throw std::runtime_error ("Could not set the iw4x link handler. Check your desktop's default applications.");
#endif
}
