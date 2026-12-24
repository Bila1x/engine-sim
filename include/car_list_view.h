#ifndef ATG_ENGINE_SIM_CAR_LIST_VIEW_H
#define ATG_ENGINE_SIM_CAR_LIST_VIEW_H

#include "ui_element.h"

#include "car_list.h"

// Draws the list of cars in the middle of its bounds. The application handles its keys.
class CarListView : public UiElement {
    public:
        CarListView();
        virtual ~CarListView();

        virtual void render();

        void setCarList(const CarList *carList) { m_carList = carList; }

    protected:
        const CarList *m_carList;
};

#endif /* ATG_ENGINE_SIM_CAR_LIST_VIEW_H */
