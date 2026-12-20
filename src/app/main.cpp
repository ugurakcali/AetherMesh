#include "app/app.h"

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int)
{
    return App::Run(inst, cmd);
}
