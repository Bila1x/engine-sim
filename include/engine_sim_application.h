#ifndef ATG_ENGINE_SIM_ENGINE_SIM_APPLICATION_H
#define ATG_ENGINE_SIM_ENGINE_SIM_APPLICATION_H

#include "geometry_generator.h"
#include "simulator.h"
#include "simulation_controls.h"
#include "simulation_snapshot.h"
#include "simulation_thread.h"
#include "engine.h"
#include "simulation_object.h"
#include "ui_manager.h"
#include "dynamometer.h"
#include "oscilloscope.h"
#include "audio_buffer.h"
#include "convolution_filter.h"
#include "shaders.h"
#include "engine_view.h"
#include "right_gauge_cluster.h"
#include "cylinder_temperature_gauge.h"
#include "synthesizer.h"
#include "oscilloscope_cluster.h"
#include "performance_cluster.h"
#include "load_simulation_cluster.h"
#include "mixer_cluster.h"
#include "info_cluster.h"
#include "captured_keys.h"
#include "car_list.h"
#include "car_list_view.h"
#include "options_menu.h"
#include "options_menu_view.h"
#include "controller_mapping.h"
#include "game_controller.h"
#include "application_settings.h"
#include "transmission.h"

#include "delta.h"
#include "dtv.h"

#include <vector>

class EngineSimApplication {
    private:
        static std::string s_buildVersion;

    public:
        EngineSimApplication();
        virtual ~EngineSimApplication();

        static std::string getBuildVersion() { return s_buildVersion; }

        void initialize(void *instance, ysContextObject::DeviceAPI api);
        void run();
        void destroy();

        void loadEngine(Engine *engine, Vehicle *vehicle, Transmission *transmission);
        void drawGenerated(
                const GeometryGenerator::GeometryIndices &indices,
                int layer = 0);
        void drawGeneratedUi(
                const GeometryGenerator::GeometryIndices &indices,
                int layer = 0);
        void drawGenerated(
                const GeometryGenerator::GeometryIndices &indices,
                int layer,
                dbasic::StageEnableFlags flags);
        void configure(const ApplicationSettings &settings);
        GeometryGenerator *getGeometryGenerator() { return &m_geometryGenerator; }

        Shaders *getShaders() { return &m_shaders; }
        dbasic::TextRenderer *getTextRenderer() { return &m_textRenderer; }

        void createObjects();
        void destroyObjects();
        dbasic::DeltaEngine *getEngine() { return &m_engine; }

        float pixelsToUnits(float pixels) const;
        float unitsToPixels(float units) const;

        ysVector getBackgroundColor() const { return m_background; }
        ysVector getForegroundColor() const { return m_foreground; }
        ysVector getHightlight1Color() const { return m_highlight1; }
        ysVector getPink() const { return m_pink; }
        ysVector getGreen() const { return m_green; }
        ysVector getYellow() const { return m_yellow; }
        ysVector getRed() const { return m_red; }
        ysVector getOrange() const { return m_orange; }
        ysVector getBlue() const { return m_blue; }

        const SimulationObject::ViewParameters &getViewParameters() const;
        void setViewLayer(int view) { m_viewParameters.Layer0 = view; }

        dbasic::AssetManager *getAssetManager() { return &m_assetManager; }

        int getScreenWidth() const { return m_screenWidth; }
        int getScreenHeight() const { return m_screenHeight; }

        const SimulationSnapshot &getSnapshot() const { return m_snapshots.latest(); }
        InfoCluster *getInfoCluster() { return m_infoCluster; }
        ApplicationSettings* getAppSettings() { return &m_applicationSettings; }

        // Use these for every key of the car and the app: they leave out those meant for the car list
        bool isKeyDown(ysKey::Code key);
        bool processKeyDown(ysKey::Code key);

    protected:
        bool isControllerDown(ControllerButton button);
        bool processControllerDown(ControllerButton button);
        bool isControllerActionDown(ControllerMapping::Action action);
        bool processControllerActionDown(ControllerMapping::Action action);
        float getControllerAxis(ControllerMapping::Action action);
        void loadControllerMapping(const dbasic::Path &configFolder);

        // An empty path stands for main.mr
        bool loadScript(const std::string &carScript);
        bool reloadScript(const std::string &carScript);
        bool isOverlayOpen() const { return m_carList.isOpen() || m_optionsMenu.isOpen(); }
        void processOverlayInput();
        void syncOptionsToControls();
        void processViewInput(float dt);
        void processEngineInput();
        void renderScene();

        void refreshUserInterface();

    protected:
        SimulationControls m_controls;
        bool m_reloadRequested = false;

        double m_speedSetting = 1.0;
        double m_targetSpeedSetting = 1.0;

        double m_clutchPressure = 1.0;
        double m_targetClutchPressure = 1.0;
        int m_lastMouseWheel = 0;
        double m_controllerHoldSpeedTimer = 0.0;
        int m_controllerHoldSpeedDirection = 0;

    protected:
        virtual void initialize();
        void startSimulation();
        void feedAudio(); // On the simulation thread
        virtual void render();
        void silenceAudio(SampleOffset offset, SampleOffset samples);

        float m_displayAngle;
        float m_displayHeight;
        int m_gameWindowHeight;
        int m_screenWidth;
        int m_screenHeight;
        
        ApplicationSettings m_applicationSettings;
        dbasic::ShaderSet m_shaderSet;
        Shaders m_shaders;

        dbasic::DeltaEngine m_engine;
        dbasic::AssetManager m_assetManager;

        dbasic::Path m_dataRoot;
        dbasic::Path m_userData;
        dbasic::Path m_outputPath;

        std::string m_assetPath;

        CarList m_carList;
        OptionsMenu m_optionsMenu;
        std::string m_carScript; // Last picked in the list, or empty
        ControllerMapping m_controllerMapping;
        bool m_controllerMappingWarned = false;
        GameController m_gameController;
        CapturedKeys m_capturedKeys;
        CapturedKeys m_capturedControllerButtons;

        ysRenderTarget *m_mainRenderTarget;
        ysGPUBuffer *m_geometryVertexBuffer;
        ysGPUBuffer *m_geometryIndexBuffer;

        GeometryGenerator m_geometryGenerator;
        dbasic::TextRenderer m_textRenderer;

        std::vector<SimulationObject *> m_objects;
        Engine *m_iceEngine;
        Vehicle *m_vehicle;
        Transmission *m_transmission;
        Simulator *m_simulator;
        SnapshotPublisher m_snapshots;

        // While it runs, everything else here leaves the simulator, its engine, vehicle and
        // transmission, and the audio buffers and source alone
        SimulationThread m_simulationThread;

        UiManager m_uiManager;
        EngineView *m_engineView;
        RightGaugeCluster *m_rightGaugeCluster;
        OscilloscopeCluster *m_oscCluster;
        CylinderTemperatureGauge *m_temperatureGauge;
        PerformanceCluster *m_performanceCluster;
        LoadSimulationCluster *m_loadSimulationCluster;
        MixerCluster *m_mixerCluster;
        InfoCluster *m_infoCluster;
        CarListView *m_carListView;
        OptionsMenuView *m_optionsMenuView;
        SimulationObject::ViewParameters m_viewParameters;

        bool m_paused;
        bool m_inCabin; // Listening position; kept when another car is loaded

    protected:
        void startRecording();
        void updateScreenSizeStability();
        bool readyToRecord();
        void stopRecording();
        void recordFrame();
        bool isRecording() const { return m_recording; }

        static constexpr int ScreenResolutionHistoryLength = 5;
        int m_screenResolution[ScreenResolutionHistoryLength][2];
        int m_screenResolutionIndex;
        bool m_recording;

        ysVector m_background;
        ysVector m_foreground;
        ysVector m_shadow;
        ysVector m_highlight1;
        ysVector m_highlight2;

        ysVector m_pink;
        ysVector m_orange;
        ysVector m_yellow;
        ysVector m_red;
        ysVector m_green;
        ysVector m_blue;

        ysAudioBuffer *m_outputAudioBuffer;
        AudioBuffer m_audioBuffer;
        ysAudioSource *m_audioSource;

        int m_oscillatorSampleOffset;
        int m_screen;

        struct LoggingErrorHandler *m_error_handler;

#ifdef ATG_ENGINE_SIM_VIDEO_CAPTURE
        atg_dtv::Encoder m_encoder;
#endif /* ATG_ENGINE_SIM_VIDEO_CAPTURE */
};

#endif /* ATG_ENGINE_SIM_ENGINE_SIM_APPLICATION_H */
