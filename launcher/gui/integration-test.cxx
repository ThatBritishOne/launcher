// SPDX-License-Identifier: GPL-3.0-or-later
#include "game-discovery.hxx"
#include "startup-options.hxx"
#include "gui-update.hxx"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QProcess>
#include <QElapsedTimer>
#include <QThread>
#include <QProcessEnvironment>
#include <iostream>
#include <stdexcept>
namespace
{
  void require (bool value, const char* message) {if (!value) throw std::runtime_error (message);}
  void write (const QString& path, QByteArray data)
  {
    require (QDir ().mkpath (QFileInfo (path).absolutePath ()), "cannot create fixture directory");
    QFile file (path); require (file.open (QIODevice::WriteOnly) && file.write (data) == data.size (), "cannot write fixture");
  }
  template<class F> bool rejects (F f) {try {f (); return false;} catch (...) {return true;}}
}
int main (int argc, char** argv)
{
  QCoreApplication app (argc, argv);
  try
  {
    QTemporaryDir temporary; require (temporary.isValid (), "no temporary directory");
    const QString root (temporary.path () + "/Steam"), library (temporary.path () + "/Other Steam library");
    QString escaped (library); escaped.replace ('/', "\\\\");
    write (root + "/steamapps/libraryfolders.vdf", ("\"libraryfolders\" { // new format\n\"1\" { \"path\" \"" + escaped + "\" \"apps\" {\"10190\" \"1\"} } }").toUtf8 ());
    write (library + "/steamapps/appmanifest_10190.acf", "\"AppState\" {\"appid\" \"10190\" \"installdir\" \"MW2 copy\"}");
    require (QDir ().mkpath (library + "/steamapps/common/MW2 copy"), "cannot create empty stale game folder");
    require (game_discovery::installations ({root}).isEmpty (), "empty Steam folder was accepted as a game");
    write (library + "/steamapps/common/MW2 copy/iw4mp.exe", "game");
    auto found (game_discovery::installations ({root, library}));
    require (found.size () == 1 && found.first () == QFileInfo (library + "/steamapps/common/MW2 copy").canonicalFilePath (), "Steam library discovery or deduplication failed");
    write (library + "/steamapps/appmanifest_10190.acf", "\"WrongRoot\" {\"appid\" \"10190\" \"installdir\" \"MW2 copy\"}");
    require (game_discovery::installations ({root}).isEmpty (), "missing AppState was accepted");
    write (library + "/steamapps/appmanifest_10190.acf", "\"AppState\" {\"appid\" \"10190\" \"installdir\" \"../../elsewhere\"}");
    require (game_discovery::installations ({root}).isEmpty (), "manifest traversal was accepted");
    write (root + "/steamapps/libraryfolders.vdf", ("\"LibraryFolders\" {\"1\" \"" + library + "\"}").toUtf8 ());
    write (library + "/steamapps/appmanifest_10180.acf", "\"AppState\" {\"appid\" \"10180\" \"installdir\" \"MW2 copy\"}");
    require (game_discovery::installations ({root}).size () == 1, "legacy Steam library format was not recognized");
    write (library + "/steamapps/appmanifest_10180.acf", "\xef\xbb\xbf\"AppState\" {\"appid\" \"10180\" \"installdir\" \"MW2 copy\"}");
    require (game_discovery::installations ({root}).size () == 1, "UTF-8 BOM in a Steam manifest was not recognized");
    write (library + "/steamapps/appmanifest_10180.acf", "\"AppState\" {\"appid\" \"10180\" \"installdir\" \"MW2 copy\"");
    require (game_discovery::installations ({root}).isEmpty (), "incomplete Steam manifest was accepted");
    const auto options (parseStartupOptions ({"launcher", "--game-dir", "D:/My games/MW2", "--arch=x64", "--wait-pid", "123", "--game-args", "argument with spaces", "--skip-remote"}));
    require (options.root == "D:/My games/MW2" && options.architecture == 1 && options.waitPid == 123 && options.launch && options.offline && options.gameArguments == QStringList {"argument with spaces"}, "startup arguments lost their values");
    require (parseStartupOptions ({"launcher", "iw4x://[::1]:28960/"}).server == "[::1]:28960", "IPv6 server link was not normalized");
    require (parseStartupOptions ({"launcher", "--open-server-link", "iw4x://127.0.0.1:28960"}).server == "127.0.0.1:28960", "browser server link was not accepted");
    require (rejects ([] {parseStartupOptions ({"launcher", "--open-server-link", "iw4x://host:28960", "--proxy", "http://unexpected"});}), "browser activation accepted injected command switches");
    for (const auto* url: {"iw4x://host:0", "iw4x://host:99999", "iw4x://user@host:28960", "iw4x://host:28960/+exec", "iw4x://host:28960?command=quit"})
      require (rejects ([&] {parseStartupOptions ({"launcher", url});}), "unsafe server URL accepted");
    require (rejects ([] {parseStartupOptions ({"launcher", "--wait-pid", "-1"});}), "invalid wait PID accepted");
    require (parseStartupOptions ({"launcher", "--wait-pid", "123"}).architecture == 0, "built-in x86 update handoff inherited an unrelated saved client preference");
    require (rejects ([] {parseStartupOptions ({"launcher", "--arch", "arm"});}), "invalid architecture accepted");
    require (rejects ([] {parseStartupOptions ({"launcher", "--game-dir"});}), "missing option value accepted");
    require (rejects ([] {parseStartupOptions ({"launcher", "--self-update-only", "--skip-remote"});}), "offline startup was allowed to check launcher releases");
    require (GuiUpdate::newer ("gui-v0.10.0", "0.9.9") && !GuiUpdate::newer ("gui-v0.1.0", "0.1.0") && !GuiUpdate::newer ("1.0.0-beta", "0.0.0"), "release version comparison failed");
    const QString asset ("IW4x-Launcher-windows-x64-setup.exe");
    const auto release ([&] (QString tag, QString owner = "ThatBritishOne/launcher")
    {
      QJsonArray assets;
      for (const auto& name: {asset, asset + ".sha256"}) assets.append (QJsonObject {{"name", name}, {"size", 123}, {"browser_download_url", "https://github.com/" + owner + "/releases/download/" + tag + '/' + name}});
      return QJsonObject {{"tag_name", tag}, {"draft", false}, {"prerelease", false}, {"assets", assets}};
    });
    require (GuiUpdate::newer ("gui-v0.1.0-test.2", "0.1.0-test.1") &&
      GuiUpdate::newer ("gui-v0.1.0-test.10", "0.1.0-test.2") &&
      GuiUpdate::newer ("gui-v0.1.0", "0.1.0-test.10") &&
      !GuiUpdate::newer ("gui-v0.1.0-test.1", "0.1.0"), "testing version ordering failed");
    auto testing (release ("gui-v0.2.0-test.1")); testing["prerelease"] = true;
    const auto testingData (QJsonDocument (QJsonArray {testing}).toJson ());
    require (GuiUpdate::findRelease (testingData, "0.1.0", asset).isEmpty (), "stable build accepted a test release");
    require (GuiUpdate::findRelease (testingData, "0.1.0-test.1", asset)["version"] == "0.2.0-test.1", "test build ignored a test release");
    testing["draft"] = true;
    require (GuiUpdate::findRelease (QJsonDocument (QJsonArray {testing}).toJson (), "0.1.0-test.1", asset).isEmpty (), "test build accepted a draft");
    auto draft (release ("gui-v9.0.0")); draft["draft"] = true;
    const QJsonArray releases {draft, release ("gui-v0.2.0"), release ("gui-v0.10.0"), release ("gui-v8.0.0", "attacker/launcher"), release ("v99.0.0")};
    const auto update (GuiUpdate::findRelease (QJsonDocument (releases).toJson (), "0.1.0", asset));
    require (update["version"] == "0.10.0", "GUI release discovery selected a draft, old release, wrong repository or CLI package");
    require (rejects ([&] {GuiUpdate::findRelease ("{\"message\":\"rate limit\"}", "0.1.0", asset);}), "GitHub error response accepted as a release");
    require (GuiUpdate::findRelease (QJsonDocument (releases).toJson (), "1.0.0", asset).isEmpty (), "older launcher offered as an update");
    const QByteArray sum (64, 'a');
    require (GuiUpdate::checksum (sum + "  " + asset.toUtf8 () + "\n", asset, "sha256:" + QString::fromLatin1 (sum)) == QString::fromLatin1 (sum), "valid launcher checksum was rejected");
    require (rejects ([&] {GuiUpdate::checksum (sum + "  malicious.exe", asset);}) &&
      rejects ([&] {GuiUpdate::checksum (sum + "  " + asset.toUtf8 (), asset, "sha256:" + QString (64, 'b'));}) &&
      rejects ([&] {GuiUpdate::checksum (sum + "  " + asset.toUtf8 () + "\n" + sum + "  extra.exe", asset);}), "mismatched or ambiguous launcher checksum was accepted");
#ifdef _WIN32
    const QString work (temporary.path () + "/Unicode é % game folder"); require (QDir ().mkpath (work), "cannot create bridge directory");
    const QString helper (work + "/iw4x-launcher.exe"), gui (work + "/gui.exe"), setup (work + "/setup.exe");
    require (QFile::copy (app.applicationDirPath () + "/iw4x-launcher-bridge.exe", helper) &&
      QFile::copy (app.applicationDirPath () + "/bridge-probe.exe", gui) && QFile::copy (gui, setup), "cannot copy native bridge fixtures");
    write (work + "/.iw4x-gui-launcher", gui.toUtf8 () + '\n');
    const QString guiLog (work + "/gui.txt"), installerLog (work + "/setup.txt");
    auto fixtureEnvironment (QProcessEnvironment::systemEnvironment ());
    fixtureEnvironment.insert ("BRIDGE_TEST_GUI_LOG", guiLog); fixtureEnvironment.insert ("BRIDGE_TEST_INSTALLER_LOG", installerLog);
    const auto read ([&] (const QString& path)
    {for (int i (0); i < 100 && !QFile::exists (path); ++i) QThread::msleep (20); QFile file (path); if (!file.open (QIODevice::ReadOnly)) return QString (); return QString::fromUtf8 (file.readAll ());});
    QProcess bridge; bridge.setProcessEnvironment (fixtureEnvironment); bridge.start (helper, {"--wait-pid", "1234", "--game-args", "argument with spaces and a \"quote\"", "iw4x://127.0.0.1:28960"});
    require (bridge.waitForFinished (5000) && bridge.exitCode () == 0, "game update bridge did not start the GUI");
    auto text (read (guiLog));
    require (text.contains ("--game-dir") && text.contains (work) && text.contains ("--wait-pid") && text.contains ("iw4x://127.0.0.1:28960") && text.contains ("\\\"quote\\\""), "native bridge lost Unicode paths, quoting or update arguments");
    QFile::remove (guiLog);
    QProcess old; old.start (gui, {"--hold"}); require (old.waitForStarted (), "cannot start old-process fixture");
    QElapsedTimer waited; waited.start ();
    bridge.start (helper, {"--install-gui-update", QString::number (old.processId ()), setup, gui, work + "/installer.log", "--no-3d"});
    require (bridge.waitForFinished (10000) && bridge.exitCode () == 0 && waited.elapsed () >= 300, "update helper did not wait for the old GUI or restart successfully");
    text = read (guiLog);
    require (read (installerLog).contains ("/VERYSILENT") && read (installerLog).contains (work) && text.contains ("--no-3d"), "installer target or restart arguments were lost");
    QFile::remove (guiLog); fixtureEnvironment.insert ("BRIDGE_TEST_INSTALLER_EXIT", "7"); bridge.setProcessEnvironment (fixtureEnvironment);
    old.waitForFinished (); old.start (gui, {"--hold"}); require (old.waitForStarted (), "cannot restart old-process fixture");
    bridge.start (helper, {"--install-gui-update", QString::number (old.processId ()), setup, gui, work + "/failed.log"});
    require (bridge.waitForFinished (10000) && bridge.exitCode () != 0 && read (guiLog).contains ("--launcher-update-error="), "failed installer did not reopen the existing GUI with its log path");
    require (read (work + "/failed.log").contains ("7"), "installer failure had no diagnostic log");
    old.waitForFinished ();
#endif
    std::cout << "Steam discovery, startup handoff and GUI release checks passed\n";
    return 0;
  }
  catch (const std::exception& e) {std::cerr << e.what () << '\n'; return 1;}
}
