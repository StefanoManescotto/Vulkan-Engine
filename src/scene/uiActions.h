#pragma once

#include <string>

class UIActions {
public:
    bool reqReload = false;
    std::string reload = "";

    void requestReload(std::string sceneName);
};
