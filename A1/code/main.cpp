#include <iostream>
#include <filesystem>

#include "ui/UI.hpp"

using namespace std;

#ifdef _WIN32
    #ifndef _DEBUG
        // #pragma comment( linker, "/subsystem:windows /entry:mainCRTStartup")
    #endif
#endif

#include <windows.h>

int main() {
    // ComponentManager scans ./components even when launched from an IDE.
    wchar_t executable[32768];
    auto length=GetModuleFileNameW(nullptr,executable,DWORD(std::size(executable)));
    if (length && length<std::size(executable))
        std::filesystem::current_path(std::filesystem::path(executable).parent_path());
    NRenderer::UI ui{1600, 900, "服务于本科教学的三维渲染系统"};
    try {
        ui.init();
    }
    catch (const exception& e) {
        cerr<<e.what()<<endl;
    }

    ui.run();
    
    return 0;
}