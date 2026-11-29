// SPDX-License-Identifier: GPL-3.0-or-later
#include "startup-options.hxx"
#include <QUrl>
#include <stdexcept>
StartupOptions parseStartupOptions (const QStringList& arguments)
{
  // Browser protocol activation accepts exactly one URL, never extra switches.
  if (arguments.size () > 1 && arguments[1] == "--open-server-link")
  {
    if (arguments.size () != 3 || !arguments[2].startsWith ("iw4x:", Qt::CaseInsensitive))
      throw std::runtime_error ("A server link must contain exactly one iw4x URL.");
    return parseStartupOptions ({arguments[0], arguments[2]});
  }
  StartupOptions result;
  for (qsizetype i (1); i < arguments.size (); ++i)
  {
    const QString original (arguments[i]), key (original.section ('=', 0, 0));
    const auto value ([&] () -> QString
    {
      if (original.contains ('=')) return original.mid (original.indexOf ('=') + 1);
      if (++i == arguments.size ()) throw std::runtime_error ((key + " needs a value").toStdString ());
      return arguments[i];
    });
    if (key == "--game-dir" || key == "--path") result.root = value ();
    else if (key == "--arch")
    {
      const auto text (value ());
      if (text != "x86" && text != "x64") throw std::runtime_error ("--arch must be x86 or x64");
      result.architecture = text == "x64" ? 1 : 0; result.launch = true;
    }
    else if (key == "--wait-pid")
    {
      bool ok; result.waitPid = value ().toUInt (&ok);
      if (!ok || !result.waitPid) throw std::runtime_error ("--wait-pid needs a positive process ID");
      result.launch = true;
    }
    else if (key == "--jobs" || key == "-j")
    {
      bool ok; int n (value ().toInt (&ok)); if (!ok || n < 1 || n > 99) throw std::runtime_error ("--jobs must be between 1 and 99"); result.jobs = n;
    }
    else if (key == "--game-args") result.gameArguments << value ();
    else if (key == "--proxy") result.proxy = value ();
    else if (key == "--skip-launch") result.skipLaunch = true;
    else if (key == "--launch") result.launch = true;
    else if (key == "--skip-remote") result.offline = true;
    else if (key == "--prerelease") result.prerelease = true;
    else if (key == "--no-self-update") result.noSelfUpdate = true;
    else if (key == "--self-update-only") result.selfUpdateOnly = true;
    else if (key == "--no-connect-protocol") result.noProtocol = true;
    else if (key == "--force-steam-runtime") result.forceSteamRuntime = true;
    else if (original.startsWith ("iw4x:", Qt::CaseInsensitive))
    {
      const QUrl url (original, QUrl::StrictMode);
      if (url.scheme ().compare ("iw4x", Qt::CaseInsensitive) || url.host ().isEmpty () || !url.userInfo ().isEmpty () ||
          url.port () < 1 || url.port () > 65535 || (!url.path ().isEmpty () && url.path () != "/") || url.hasQuery () || url.hasFragment () || !url.isValid ())
        throw std::runtime_error ("Invalid iw4x server link. Expected iw4x://host:port");
      QString host (url.host ()); if (host.contains (':')) host = '[' + host + ']';
      if (!result.server.isEmpty ()) throw std::runtime_error ("Only one server link can be opened at a time");
      result.server = host + ':' + QString::number (url.port ()); result.launch = true;
    }
  }
  if (!result.server.isEmpty () && result.skipLaunch) throw std::runtime_error ("A server link cannot be combined with --skip-launch");
  // The x86 client's built-in updater passes --wait-pid without --arch.
  if (result.waitPid && !result.architecture) result.architecture = 0;
  if (result.selfUpdateOnly && result.offline) throw std::runtime_error ("Launcher update checks are disabled by --skip-remote.");
  return result;
}
