// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone process fixture: no launcher/Qt runtime DLL manifest to relocate.
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

std::string quote (const std::string& value)
{
  std::string result ("\"");
  for (const unsigned char c: value)
  {
    if (c == '\\' || c == '"') result += '\\';
    if (c < 32) return "\"invalid-control-character\"";
    result += static_cast<char> (c);
  }
  return result + '"';
}

int main (int argc, char* argv[])
{
  std::vector<std::string> args;
  std::filesystem::path marker;
#ifdef _WIN32
  int count (0);
  auto** wide (CommandLineToArgvW (GetCommandLineW (), &count));
  if (!wide) return 1;
  if (count >= 3) marker = wide[2];
  for (int i (0); i < count; ++i)
  {
    const int size (WideCharToMultiByte (CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr));
    std::string text (size, '\0');
    WideCharToMultiByte (CP_UTF8, 0, wide[i], -1, text.data (), size, nullptr, nullptr);
    text.pop_back ();
    args.push_back (std::move (text));
  }
  LocalFree (wide);
#else
  if (argc < 3) return 1;
  marker = argv[2];
  for (int i (0); i < argc; ++i) args.push_back (argv[i]);
#endif
  const auto cwd (std::filesystem::current_path ().u8string ());
  {
    std::ofstream trace ("probe-launches.log", std::ios::app);
    for (const auto& arg: args) trace << quote (arg) << ' ';
    trace << '\n';
  }
  if (args.size () > 1 && args[1] == "--fail") return 7;
  if (args.size () < 3 || args[1] != "--probe") return 1;
  std::filesystem::path temporary (marker);
  temporary += ".tmp";
  std::ofstream file (temporary, std::ios::binary);
  file << "{\"cwd\":" << quote (std::string (reinterpret_cast<const char*> (cwd.data ()), cwd.size ())) << ",\"arguments\":[";
  for (std::size_t i (0); i < args.size (); ++i)
    file << (i == 0 ? "" : ",") << quote (args[i]);
  file << "]}";
  file.close ();
  if (!file) return 1;
  std::filesystem::rename (temporary, marker);
}
