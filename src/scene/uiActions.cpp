#include "uiActions.h"

void UIActions::requestReload(std::string sceneName) {
    reqReload = true;
    reload = sceneName;
}

void UIActions::requestLightsReload() {
    reqLightsReload = true;
}
