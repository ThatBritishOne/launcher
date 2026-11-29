// SPDX-License-Identifier: GPL-3.0-or-later
// Small native helper: no Qt or compiler DLLs are required by game update handoffs.
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
  std::wstring quote (const std::wstring& value)
  {
    std::wstring result (L"\""); unsigned slashes (0);
    for (wchar_t ch: value)
    {
      if (ch == L'\\') {++slashes; continue;}
      result.append (slashes * (ch == L'"' ? 2 : 1), L'\\'); slashes = 0;
      if (ch == L'"') result += L'\\'; result += ch;
    }
    result.append (slashes * 2, L'\\'); return result + L'"';
  }
  bool start (const std::wstring& exe, const std::vector<std::wstring>& args, const std::wstring& cwd, DWORD* code = nullptr)
  {
    std::wstring command (quote (exe)); for (const auto& arg: args) command += L' ' + quote (arg);
    STARTUPINFOW startup {}; startup.cb = sizeof startup; PROCESS_INFORMATION process {};
    if (!CreateProcessW (exe.c_str (), command.data (), nullptr, nullptr, FALSE, CREATE_NEW_PROCESS_GROUP, nullptr,
                        cwd.empty () ? nullptr : cwd.c_str (), &startup, &process)) return false;
    CloseHandle (process.hThread);
    if (code) {WaitForSingleObject (process.hProcess, INFINITE); GetExitCodeProcess (process.hProcess, code);}
    CloseHandle (process.hProcess); return true;
  }
  bool wait (DWORD id)
  {
    if (!id || id == GetCurrentProcessId ()) return false;
    HANDLE process (OpenProcess (SYNCHRONIZE, FALSE, id));
    if (!process) return GetLastError () == ERROR_INVALID_PARAMETER;
    const DWORD result (WaitForSingleObject (process, 60000)); CloseHandle (process); return result == WAIT_OBJECT_0;
  }
  void report (const std::filesystem::path& log, const std::string& message)
  {
    std::error_code error;
    if (!std::filesystem::exists (log, error)) {std::ofstream file (log, std::ios::binary); file << message << '\n';}
  }
}
int main ()
{
  int count; auto** raw (CommandLineToArgvW (GetCommandLineW (), &count)); if (!raw) return 1;
  std::vector<std::wstring> arguments (raw, raw + count); LocalFree (raw);
  if (arguments.size () >= 6 && arguments[1] == L"--install-gui-update")
  {
    const std::filesystem::path gui {arguments[4]};
    const std::filesystem::path log {arguments[5]}; DWORD code (1);
    wchar_t* end; const unsigned long id (wcstoul (arguments[2].c_str (), &end, 10));
    if (*end || !wait (id))
    {
      report (log, "The previous launcher did not exit before the update timeout. No installation was started.");
      MessageBoxW (nullptr, L"The launcher did not finish closing. No update was installed. Close it completely and try again.", L"IW4x Launcher", MB_ICONERROR); return 2;
    }
    const bool installed (start (arguments[3], {L"/VERYSILENT", L"/SUPPRESSMSGBOXES", L"/SP-", L"/NORESTART",
           L"/DIR=" + gui.parent_path ().wstring (), L"/LOG=" + log.wstring ()}, gui.parent_path ().wstring (), &code));
    if (!installed || code != 0)
    {
      report (log, installed ? "The installer returned exit code " + std::to_string (code) : "Could not start installer. Windows error " + std::to_string (GetLastError ()));
      start (gui.wstring (), {L"--launcher-update-error=" + log.wstring ()}, gui.parent_path ().wstring ()); return 3;
    }
    if (start (gui.wstring (), {arguments.begin () + 6, arguments.end ()}, gui.parent_path ().wstring ())) return 0;
    MessageBoxW (nullptr, L"The launcher update was installed but could not be opened. Open the launcher directly or reinstall it using the setup download.", L"IW4x Launcher", MB_ICONERROR); return 4;
  }
  std::wstring buffer (32768, L'\0'); const DWORD length (GetModuleFileNameW (nullptr, buffer.data (), DWORD (buffer.size ())));
  if (!length || length >= buffer.size ()) return 1; buffer.resize (length);
  const auto root (std::filesystem::path (buffer).parent_path ());
  std::ifstream input (root / L".iw4x-gui-launcher", std::ios::binary);
  std::string utf8 ((std::istreambuf_iterator<char> (input)), {});
  while (!utf8.empty () && (utf8.back () == '\r' || utf8.back () == '\n')) utf8.pop_back ();
  if (utf8.empty () || utf8.size () > 32768) return 1;
  const int size (MultiByteToWideChar (CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data (), int (utf8.size ()), nullptr, 0));
  if (!size) return 1;
  std::wstring target (size, L'\0'); MultiByteToWideChar (CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data (), int (utf8.size ()), target.data (), size);
  std::vector<std::wstring> args {L"--game-dir", root.wstring ()}; args.insert (args.end (), arguments.begin () + 1, arguments.end ());
  if (start (target, args, root.wstring ())) return 0;
  MessageBoxW (nullptr, L"The IW4x GUI launcher could not be opened. Open it directly and reinstall the game update bridge in Settings.", L"IW4x Launcher", MB_ICONERROR);
  return 1;
}
#endif
