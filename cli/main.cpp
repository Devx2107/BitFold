#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "core/engine.h"
#include <iostream>
#include <string>

namespace {
std::atomic_bool cancelled{false};
BOOL WINAPI onConsoleEvent(DWORD event) {
    if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT) { cancelled.store(true); return TRUE; }
    return FALSE;
}
}
int wmain(int argc, wchar_t** argv) {
    if (argc != 4 || (std::wstring(argv[1]) != L"compress" && std::wstring(argv[1]) != L"decompress")) {
        std::cerr << "Usage: bitfold_cli compress|decompress INPUT OUTPUT\nOutput must not exist. Ctrl+C cancels safely.\n";
        return 2;
    }
    SetConsoleCtrlHandler(onConsoleEvent, TRUE);
    auto progress = [](const bitfold::Progress& p) {
        std::cerr << '\r' << bitfold::stageName(p.stage) << " " << p.percent << "%       ";
    };
    auto result = std::wstring(argv[1]) == L"compress"
        ? bitfold::compress(argv[2], argv[3], progress, cancelled)
        : bitfold::decompress(argv[2], argv[3], progress, cancelled);
    std::cerr << "\n" << result.message << "\n";
    if (!result.leftoverTemporary.empty()) std::wcerr << L"Temporary file: " << result.leftoverTemporary.native() << L"\n";
    if (result.status == bitfold::Status::Success)
        std::cout << "Input: " << result.inputBytes << " bytes\nOutput: " << result.outputBytes
                  << " bytes\nTime: " << result.elapsedSeconds << " s\n";
    return result.status == bitfold::Status::Success ? 0 : result.status == bitfold::Status::Cancelled ? 130 : 1;
}
