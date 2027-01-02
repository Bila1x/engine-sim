#ifndef ATG_ENGINE_SIM_OPTIONS_MENU_VIEW_H
#define ATG_ENGINE_SIM_OPTIONS_MENU_VIEW_H

#include "ui_element.h"

#include "options_menu.h"

// Draws the options menu in the middle of its bounds. The application handles its keys.
class OptionsMenuView : public UiElement {
    public:
        OptionsMenuView();
        virtual ~OptionsMenuView();

        virtual void render();

        void setOptionsMenu(const OptionsMenu *optionsMenu) { m_optionsMenu = optionsMenu; }

    protected:
        const OptionsMenu *m_optionsMenu = nullptr;
};

#endif /* ATG_ENGINE_SIM_OPTIONS_MENU_VIEW_H */
