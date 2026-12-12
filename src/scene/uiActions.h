#pragma once

#include <string>

class UIActions {
public:
    bool reqLightsReload = false;
    bool reqReload = false;
    std::string reload = "";

    void requestReload(std::string sceneName);
    void requestLightsReload();
};
