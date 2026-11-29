// SPDX-License-Identifier: GPL-3.0-or-later
// Native integration fixture, never shipped with the launcher.
#ifdef _WIN32
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>
int main ()
{
  const std::wstring command (GetCommandLineW ());
  if (command.find (L"--hold") != std::wstring::npos) {Sleep (600); return 0;}
  std::wstring name (32768, L'\0'); name.resize (GetModuleFileNameW (nullptr, name.data (), DWORD (name.size ())));
  const bool installer (std::filesystem::path (name).filename () == L"setup.exe");
  std::wstring output (32768, L'\0');
  const DWORD length (GetEnvironmentVariableW (installer ? L"BRIDGE_TEST_INSTALLER_LOG" : L"BRIDGE_TEST_GUI_LOG", output.data (), DWORD (output.size ())));
  if (!length || length >= output.size ()) return 8; output.resize (length);
  const int size (WideCharToMultiByte (CP_UTF8, 0, command.data (), int (command.size ()), nullptr, 0, nullptr, nullptr));
  std::string text (size, '\0'); WideCharToMultiByte (CP_UTF8, 0, command.data (), int (command.size ()), text.data (), size, nullptr, nullptr);
  std::ofstream file (std::filesystem::path (output), std::ios::binary); file << text; file.close ();
  if (installer) {char code[8] {}; GetEnvironmentVariableA ("BRIDGE_TEST_INSTALLER_EXIT", code, 8); return atoi (code);}
  return file ? 0 : 9;
}
#endif
