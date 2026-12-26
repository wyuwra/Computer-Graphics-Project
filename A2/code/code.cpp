#include "code.h"
#include "UI.h"
#include <string>

int exportFrames();
int experiments(bool save);
int main(int argc, char** argv) {
    if (argc == 2) {
        std::string flag(argv[1]);
        if (flag == "--export" || flag == "--test")
            return experiments(flag == "--export");
        if (flag == "--frames") return exportFrames();
        if (flag == "--smoke") return FluidSimulation::UI().run(true);
        return 1;
    }
    return FluidSimulation::UI().run();
}
