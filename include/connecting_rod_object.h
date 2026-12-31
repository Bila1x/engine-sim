#ifndef ATG_ENGINE_SIM_CONNECTING_ROD_OBJECT_H
#define ATG_ENGINE_SIM_CONNECTING_ROD_OBJECT_H

#include "simulation_object.h"

#include "geometry_generator.h"

class ConnectingRodObject : public SimulationObject {
    public:
        ConnectingRodObject();
        virtual ~ConnectingRodObject();

        virtual void generateGeometry();
        virtual void render(const ViewParameters *view);
        virtual void process(float dt);
        virtual void destroy();

        int m_cylinder;

    protected:
        GeometryGenerator::GeometryIndices
            m_connectingRodBody,
            m_pins;
};

#endif /* ATG_ENGINE_SIM_CONNECTING_ROD_OBJECT_H */
