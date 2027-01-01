#include "../include/engine_sim_application.h"

#include "../include/piston_object.h"
#include "../include/connecting_rod_object.h"
#include "../include/constants.h"
#include "../include/units.h"
#include "../include/crankshaft_object.h"
#include "../include/cylinder_bank_object.h"
#include "../include/cylinder_head_object.h"
#include "../include/ui_button.h"
#include "../include/combustion_chamber_object.h"
#include "../include/csv_io.h"
#include "../include/exhaust_system.h"
#include "../include/feedback_comb_filter.h"
#include "../include/utilities.h"

#include "../scripting/include/compiler.h"

#include <delta-studio/include/yds_error_handler.h>

#include "build_info.h"

#include <stdlib.h>
#include <fstream>
#include <sstream>

#if ATG_ENGINE_SIM_DISCORD_ENABLED
#include "../include/discord.h"
#endif

std::string EngineSimApplication::s_buildVersion = ENGINE_SIM_PROJECT_VERSION "a" "-" ENGINE_SIM_SYSTEM_NAME;

static const char *ScriptErrorMessage = "SCRIPT ERROR, SEE error_log.log";

struct LoggingErrorHandler : ysErrorHandler {
    void OnError(ysError error, unsigned int line, ysObject *object, const char *file) override {
        printf("Error @ %s:%i - %i\n", file, line, static_cast<int>(error));
    }
};

// The app's folder inside one of the user's base folders, following the XDG base directory
// specification: an unset or empty variable means the fallback, relative to the home folder.
static dbasic::Path userFolder(const char *variable, const char *fallback) {
    const char *base = getenv(variable);
    const char *home = getenv("HOME");

    dbasic::Path folder;
    if (base != nullptr && base[0] != '\0') {
        folder = dbasic::Path(base).Append("engine-sim");
    }
    else if (home != nullptr && home[0] != '\0') {
        folder = dbasic::Path(home).Append(fallback).Append("engine-sim");
    }
    else {
        return dbasic::GetModulePath();
    }

    try {
        if (!folder.Exists()) folder.CreateDir();
    }
    catch (const std::exception &e) {
        fprintf(stderr, "Can't create %s: %s\n", folder.ToString().c_str(), e.what());
    }

    return folder;
}

EngineSimApplication::EngineSimApplication() {
    m_assetPath = "";

    m_geometryVertexBuffer = nullptr;
    m_geometryIndexBuffer = nullptr;

    m_paused = false;
    m_inCabin = false;
    m_recording = false;
    m_screenResolutionIndex = 0;
    for (int i = 0; i < ScreenResolutionHistoryLength; ++i) {
        m_screenResolution[i][0] = m_screenResolution[i][1] = 0;
    }

    m_background = ysColor::srgbiToLinear(0x0E1012);
    m_foreground = ysColor::srgbiToLinear(0xFFFFFF);
    m_shadow = ysColor::srgbiToLinear(0x0E1012);
    m_highlight1 = ysColor::srgbiToLinear(0xEF4545);
    m_highlight2 = ysColor::srgbiToLinear(0xFFFFFF);
    m_pink = ysColor::srgbiToLinear(0xF394BE);
    m_red = ysColor::srgbiToLinear(0xEE4445);
    m_orange = ysColor::srgbiToLinear(0xF4802A);
    m_yellow = ysColor::srgbiToLinear(0xFDBD2E);
    m_blue = ysColor::srgbiToLinear(0x77CEE0);
    m_green = ysColor::srgbiToLinear(0xBDD869);

    m_displayHeight = (float)units::distance(2.0, units::foot);
    m_outputAudioBuffer = nullptr;
    m_audioSource = nullptr;

    m_simulator = nullptr;
    m_engineView = nullptr;
    m_rightGaugeCluster = nullptr;
    m_temperatureGauge = nullptr;
    m_oscCluster = nullptr;
    m_performanceCluster = nullptr;
    m_loadSimulationCluster = nullptr;
    m_mixerCluster = nullptr;
    m_infoCluster = nullptr;
    m_carListView = nullptr;
    m_optionsMenuView = nullptr;
    m_iceEngine = nullptr;
    m_mainRenderTarget = nullptr;

    m_vehicle = nullptr;
    m_transmission = nullptr;

    m_oscillatorSampleOffset = 0;
    m_gameWindowHeight = 256;
    m_screenWidth = 256;
    m_screenHeight = 256;
    m_screen = 0;
    m_viewParameters.Layer0 = 0;
    m_viewParameters.Layer1 = 0;

    m_displayAngle = 0.0f;

    ysErrorSystem::GetInstance()->AttachErrorHandler(&m_error_handler);
}

EngineSimApplication::~EngineSimApplication() {
    /* void */
}

void EngineSimApplication::initialize(void *instance, ysContextObject::DeviceAPI api) {
    dbasic::Path modulePath = dbasic::GetModulePath();

    // Check the env var for where to load fixed data from
    if (getenv("ENGINE_SIM_DATA_ROOT") != nullptr) {
        m_dataRoot = getenv("ENGINE_SIM_DATA_ROOT");
    } else {
        m_dataRoot = ENGINE_SIM_DATA_ROOT;
    }

    // Grab the userdata folder (input files that aren't from fixed data)
    m_userData = userFolder("XDG_DATA_HOME", ".local/share");

    // Setup output files (log files, videos, etc...)
    m_outputPath = userFolder("XDG_STATE_HOME", ".local/state");

    std::string enginePath = m_dataRoot.Append("dependencies/submodules/delta-studio/engines/basic").ToString();
    m_assetPath = m_dataRoot.Append("assets").ToString();

    // Read in local config to pick replacement locations
    dbasic::Path confPath = modulePath.Append("delta.conf");
    if (confPath.Exists()) {
        std::fstream confFile(confPath.ToString(), std::ios::in);

        std::getline(confFile, enginePath);
        std::getline(confFile, m_assetPath);
        enginePath = modulePath.Append(enginePath).ToString();
        m_assetPath = modulePath.Append(m_assetPath).ToString();
    }

    m_engine.GetConsole()->SetDefaultFontDirectory(enginePath + "/fonts/");

    const std::string shaderPath = enginePath + "/shaders/";
    const std::string winTitle = "Engine Sim | AngeTheGreat | v" + s_buildVersion;
    dbasic::DeltaEngine::GameEngineSettings settings;
    settings.API = api;
    settings.DepthBuffer = false;
    settings.Instance = instance;
    settings.ShaderDirectory = shaderPath.c_str();
    settings.WindowTitle = winTitle.c_str();
    settings.WindowPositionX = 0;
    settings.WindowPositionY = 0;
    settings.WindowStyle = ysWindow::WindowStyle::Windowed;
    settings.WindowWidth = 1920;
    settings.WindowHeight = 1080;

    if (m_engine.CreateGameWindow(settings) != ysError::None) {
        fprintf(stderr, "Can't create the window, or load the shaders in %s\n", shaderPath.c_str());
        exit(EXIT_FAILURE);
    }

    constexpr int MinWindowWidth = 960;
    constexpr int MinWindowHeight = 540;
    m_engine.GetGameWindow()->SetMinimumSize(MinWindowWidth, MinWindowHeight);

    m_engine.GetDevice()->CreateSubRenderTarget(
        &m_mainRenderTarget,
        m_engine.GetScreenRenderTarget(),
        0,
        0,
        0,
        0);

    m_engine.InitializeShaderSet(&m_shaderSet);
    m_shaders.Initialize(
        &m_shaderSet,
        m_mainRenderTarget,
        m_engine.GetScreenRenderTarget(),
        m_engine.GetDefaultShaderProgram(),
        m_engine.GetDefaultInputLayout());
    m_engine.InitializeConsoleShaders(&m_shaderSet);
    m_engine.SetShaderSet(&m_shaderSet);

    m_shaders.SetClearColor(ysColor::srgbiToLinear(0x34, 0x98, 0xdb));

    m_assetManager.SetEngine(&m_engine);

    m_engine.GetDevice()->CreateIndexBuffer(
        &m_geometryIndexBuffer, sizeof(unsigned short) * 200000, nullptr);
    m_engine.GetDevice()->CreateVertexBuffer(
        &m_geometryVertexBuffer, sizeof(dbasic::Vertex) * 100000, nullptr);

    m_geometryGenerator.initialize(100000, 200000);

    initialize();

    loadControllerMapping(userFolder("XDG_CONFIG_HOME", ".config"));
    m_gameController.initialize();
}

void EngineSimApplication::initialize() {
    m_shaders.SetClearColor(ysColor::srgbiToLinear(0x34, 0x98, 0xdb));
    m_assetManager.CompileInterchangeFile((m_assetPath + "/assets").c_str(), 1.0f, true);
    m_assetManager.LoadSceneFile((m_assetPath + "/assets").c_str(), true);

    m_textRenderer.SetEngine(&m_engine);
    m_textRenderer.SetRenderer(m_engine.GetUiRenderer());
    m_textRenderer.SetFont(m_engine.GetConsole()->GetFont());

    if (!loadScript("")) {
        exit(EXIT_FAILURE);
    }

    m_audioBuffer.initialize(44100, 44100);
    m_audioBuffer.m_writePointer = (int)(44100 * 0.1);

    ysAudioParameters params;
    params.m_bitsPerSample = 16;
    params.m_channelCount = 1;
    params.m_sampleRate = 44100;
    m_outputAudioBuffer =
        m_engine.GetAudioDevice()->CreateBuffer(&params, 44100);

    m_audioSource = m_engine.GetAudioDevice()->CreateSource(m_outputAudioBuffer);
    m_audioSource->SetMode((m_simulator->getEngine() != nullptr)
        ? ysAudioSource::Mode::Loop
        : ysAudioSource::Mode::Stop);
    m_audioSource->SetPan(0.0f);
    m_audioSource->SetVolume(1.0f);

#ifdef ATG_ENGINE_SIM_DISCORD_ENABLED
    // Create a global instance of discord-rpc
    CDiscord::CreateInstance();

    // Enable it, this needs to be set via a config file of some sort. 
    GetDiscordManager()->SetUseDiscord(true);
    DiscordRichPresence passMe = { 0 };

    std::string engineName = (m_iceEngine != nullptr)
        ? m_iceEngine->getName()
        : "Broken Engine";

    GetDiscordManager()->SetStatus(passMe, engineName, s_buildVersion);
#endif /* ATG_ENGINE_SIM_DISCORD_ENABLED */
}

void EngineSimApplication::startSimulation() {
    m_simulationThread.start(m_simulator, &m_snapshots, m_controls, m_paused, [this] { feedAudio(); });
}

void EngineSimApplication::feedAudio() {
    const SampleOffset safeWritePosition = m_audioSource->GetCurrentWritePosition();
    const SampleOffset writePosition = m_audioBuffer.m_writePointer;

    SampleOffset targetWritePosition =
        m_audioBuffer.getBufferIndex(safeWritePosition, (int)(44100 * 0.1));
    SampleOffset maxWrite = m_audioBuffer.offsetDelta(writePosition, targetWritePosition);

    SampleOffset currentLead = m_audioBuffer.offsetDelta(safeWritePosition, writePosition);
    SampleOffset newLead = m_audioBuffer.offsetDelta(safeWritePosition, targetWritePosition);

    // The lead only ever shrinks between ticks, so if it looks longer than what was written,
    // playback has overtaken the write pointer
    if (currentLead > newLead + (SampleOffset)(44100 * 0.05)) {
        silenceAudio(0, 44100);
        m_audioBuffer.m_writePointer = m_audioBuffer.getBufferIndex(safeWritePosition, (int)(44100 * 0.05));
        currentLead = m_audioBuffer.offsetDelta(safeWritePosition, m_audioBuffer.m_writePointer);
        maxWrite = m_audioBuffer.offsetDelta(m_audioBuffer.m_writePointer, targetWritePosition);
    }

    if (currentLead > newLead) {
        maxWrite = 0;
    }

    int16_t *samples = new int16_t[maxWrite];
    const int readSamples = m_simulator->readAudioOutput(maxWrite, samples);

    for (SampleOffset i = 0; i < (SampleOffset)readSamples && i < maxWrite; ++i) {
        const int16_t sample = samples[i];
        if (m_oscillatorSampleOffset % 4 == 0) {
            m_snapshots.telemetry().audioWaveform.add(
                m_oscillatorSampleOffset,
                sample / (float)(INT16_MAX));
        }

        m_audioBuffer.writeSample(sample, m_audioBuffer.m_writePointer, (int)i);

        m_oscillatorSampleOffset = (m_oscillatorSampleOffset + 1) % (44100 / 10);
    }

    delete[] samples;

    if (readSamples > 0) {
        SampleOffset size0, size1;
        void *data0, *data1;
        m_audioSource->LockBufferSegment(
            m_audioBuffer.m_writePointer, readSamples, &data0, &size0, &data1, &size1);

        m_audioBuffer.copyBuffer(
            reinterpret_cast<int16_t *>(data0), m_audioBuffer.m_writePointer, size0);
        m_audioBuffer.copyBuffer(
            reinterpret_cast<int16_t *>(data1),
            m_audioBuffer.getBufferIndex(m_audioBuffer.m_writePointer, size0),
            size1);

        m_audioSource->UnlockBufferSegments(data0, size0, data1, size1);
        m_audioBuffer.commitBlock(readSamples);
    }

    // The rest of the buffer still holds the previous second. Silence it, so that a late
    // tick leaves a gap instead of repeating old sound.
    silenceAudio(
        m_audioBuffer.m_writePointer,
        m_audioBuffer.offsetDelta(m_audioBuffer.m_writePointer, m_audioSource->GetCurrentPosition()));

    m_snapshots.telemetry().addInputBufferUsageSample(
        (double)m_simulator->getSynthesizerInputLatency() / m_simulator->getSynthesizerInputLatencyTarget());
    m_snapshots.telemetry().addAudioLatencySample(
        m_audioBuffer.offsetDelta(m_audioSource->GetCurrentWritePosition(), m_audioBuffer.m_writePointer) / (44100 * 0.1));
}

void EngineSimApplication::silenceAudio(SampleOffset offset, SampleOffset samples) {
    if (samples == 0) return;

    SampleOffset size0 = 0, size1 = 0;
    void *data0 = nullptr, *data1 = nullptr;
    const ysError error =
        m_audioSource->LockBufferSegment(offset, samples, &data0, &size0, &data1, &size1);
    if (error != ysError::None) return;

    if (size0 > 0) memset(data0, 0, size0 * sizeof(int16_t));
    if (size1 > 0) memset(data1, 0, size1 * sizeof(int16_t));

    m_audioSource->UnlockBufferSegments(data0, size0, data1, size1);
}

void EngineSimApplication::render() {
    for (SimulationObject *object : m_objects) {
        object->generateGeometry();
    }

    m_viewParameters.Sublayer = 0;
    for (SimulationObject *object : m_objects) {
        object->render(&getViewParameters());
    }

    m_viewParameters.Sublayer = 1;
    for (SimulationObject *object : m_objects) {
        object->render(&getViewParameters());
    }

    m_viewParameters.Sublayer = 2;
    for (SimulationObject *object : m_objects) {
        object->render(&getViewParameters());
    }

    m_uiManager.render();
}

float EngineSimApplication::pixelsToUnits(float pixels) const {
    const float f = m_displayHeight / m_engineView->m_bounds.height();
    return pixels * f;
}

float EngineSimApplication::unitsToPixels(float units) const {
    const float f = m_engineView->m_bounds.height() / m_displayHeight;
    return units * f;
}

void EngineSimApplication::run() {
    startSimulation();

    while (true) {
        // The previous frame showed that it is loading. The list only closes after the next key
        // presses are read, so that it also gets those made while the app was busy.
        const bool loading = m_carList.isLoading();
        const bool loaded = loading && reloadScript(m_carList.getCars()[m_carList.getSelection()].script);

        m_engine.StartFrame();

        if (!m_engine.IsOpen()) break;

        m_gameController.update();
        if (m_gameController.justConnected()) {
            m_infoCluster->setLogMessage(m_controllerMappingWarned
                ? "CONTROLLER CONNECTED. MAPPING PROBLEMS: SEE TERMINAL"
                : "CONTROLLER CONNECTED: " + m_gameController.getName());
        }
        else if (m_gameController.justDisconnected()) {
            m_infoCluster->setLogMessage("CONTROLLER DISCONNECTED");
        }

        processOverlayInput();
        if (loading) m_carList.finishLoading(loaded ? "" : ScriptErrorMessage);

        if (processKeyDown(ysKey::Code::Escape)) {
            break;
        }

        if (processKeyDown(ysKey::Code::Return) || processControllerActionDown(ControllerMapping::Action::Reload)) {
            m_reloadRequested = true;
        }

        if (processKeyDown(ysKey::Code::L) || processControllerActionDown(ControllerMapping::Action::CarList)) {
            m_carList.open(m_dataRoot.ToString(), m_carScript);
        }

        if (processKeyDown(ysKey::Code::O)) {
            m_optionsMenu.open();
        }

        if (processKeyDown(ysKey::Code::Tab) || processControllerActionDown(ControllerMapping::Action::ScreenNext)) {
            m_screen = (m_screen + 1) % 3;
        }
        else if (processControllerActionDown(ControllerMapping::Action::ScreenPrevious)) {
            m_screen = (m_screen + 2) % 3;
        }

        if (processKeyDown(ysKey::Code::F)) {
            if (m_engine.GetGameWindow()->GetWindowStyle() != ysWindow::WindowStyle::Fullscreen) {
                m_engine.GetGameWindow()->SetWindowStyle(ysWindow::WindowStyle::Fullscreen);
                m_infoCluster->setLogMessage("Entered fullscreen mode");
            }
            else {
                m_engine.GetGameWindow()->SetWindowStyle(ysWindow::WindowStyle::Windowed);
                m_infoCluster->setLogMessage("Exited fullscreen mode");
            }
        }

        if (processControllerActionDown(ControllerMapping::Action::ViewReset)) {
            m_displayAngle = 0.0f;
        }

        // Before the window size is read, which a reload can change
        if (m_reloadRequested) {
            m_reloadRequested = false;
            reloadScript(m_carScript);
        }

        m_gameWindowHeight = m_engine.GetGameWindow()->GetGameHeight();
        m_screenHeight = m_engine.GetGameWindow()->GetScreenHeight();
        m_screenWidth = m_engine.GetGameWindow()->GetScreenWidth();

        updateScreenSizeStability();

        processViewInput(m_engine.GetFrameLength());
        processEngineInput();

        if (processKeyDown(ysKey::Code::K) || processControllerActionDown(ControllerMapping::Action::Pause)) {
            m_paused = !m_paused;
            m_infoCluster->setLogMessage(m_paused
                ? "Simulation paused"
                : "Simulation resumed");
        }

        m_simulationThread.setControls(m_controls, m_paused);
        if (processKeyDown(ysKey::Code::Right) && m_paused) m_simulationThread.step();

        if (processKeyDown(ysKey::Code::Insert) &&
            m_engine.GetGameWindow()->IsActive()) {
            if (!isRecording() && readyToRecord()) {
                startRecording();
            }
            else if (isRecording()) {
                stopRecording();
            }
        }

        if (isRecording() && !readyToRecord()) {
            stopRecording();
        }

        m_snapshots.acquire();

        m_uiManager.update(m_engine.GetFrameLength());

        renderScene();

        m_engine.EndFrame();

        if (isRecording()) {
            recordFrame();
        }
    }

    if (isRecording()) {
        stopRecording();
    }

    m_simulationThread.stop();
    m_simulator->endAudioRenderingThread();
}

void EngineSimApplication::destroy() {
    m_gameController.shutdown();

    m_shaderSet.Destroy();

    m_engine.GetDevice()->DestroyGPUBuffer(m_geometryVertexBuffer);
    m_engine.GetDevice()->DestroyGPUBuffer(m_geometryIndexBuffer);

    m_assetManager.Destroy();
    m_engine.Destroy();

    m_simulator->destroy();
    m_audioBuffer.destroy();

    m_geometryGenerator.destroy();
}

void EngineSimApplication::loadEngine(
    Engine *engine,
    Vehicle *vehicle,
    Transmission *transmission)
{
    destroyObjects();

    if (m_simulator != nullptr) {
        m_simulator->releaseSimulation();
        delete m_simulator;
    }

    if (m_vehicle != nullptr) {
        delete m_vehicle;
        m_vehicle = nullptr;
    }

    if (m_transmission != nullptr) {
        delete m_transmission;
        m_transmission = nullptr;
    }

    if (m_iceEngine != nullptr) {
        m_iceEngine->destroy();
        delete m_iceEngine;
    }

    m_iceEngine = engine;
    m_vehicle = vehicle;
    m_transmission = transmission;

    m_simulator = engine->createSimulator(vehicle, transmission);

    m_viewParameters.Layer1 = engine->getMaxDepth();
    if (m_viewParameters.Layer0 >= m_viewParameters.Layer1) {
        m_viewParameters.Layer0 = 0; // The previous engine had more layers
    }

    engine->calculateDisplacement();

    m_controls = SimulationControls();
    m_controls.simulationFrequency = static_cast<int>(engine->getSimulationFrequency());
    m_controls.audio = m_simulator->synthesizer().getAudioParameters();
    m_controls.audio.inputSampleNoise = static_cast<float>(engine->getInitialJitter());
    m_controls.audio.airNoise = static_cast<float>(engine->getInitialNoise());
    m_controls.audio.dF_F_mix = static_cast<float>(engine->getInitialHighFrequencyGain());
    m_controls.audio.cabin = m_inCabin ? 1.0f : 0.0f;
    m_controls.audio.gearWhineEnabled = m_optionsMenu.isGearWhineEnabled();
    m_controls.audio.gearWhineVolume = m_optionsMenu.getGearWhineVolume();
    m_controls.applyTo(m_simulator);

    m_snapshots.load(m_simulator);
    createObjects();

    for (int i = 0; i < engine->getExhaustSystemCount(); ++i) {
        ImpulseResponse *response = engine->getExhaustSystem(i)->getImpulseResponse();

        ysAudioWaveFile waveFile;
        const bool loaded =
            waveFile.OpenFile(response->getFilename().c_str()) == ysAudioFile::Error::None
            && waveFile.GetAudioParameters()->m_bitsPerSample == 16
            && waveFile.GetAudioParameters()->m_channelCount == 1
            && waveFile.InitializeInternalBuffer(waveFile.GetSampleCount()) == ysAudioFile::Error::None
            && waveFile.FillBuffer(0) == ysAudioFile::Error::None;
        waveFile.CloseFile();

        if (!loaded) {
            fprintf(stderr, "Can't use impulse response %s, so its exhaust is unfiltered: it must be a 16-bit mono WAV\n",
                response->getFilename().c_str());
        }

        const int16_t unfiltered = INT16_MAX;
        m_simulator->synthesizer().initializeImpulseResponse(
            loaded ? reinterpret_cast<const int16_t *>(waveFile.GetBuffer()) : &unfiltered,
            loaded ? waveFile.GetSampleCount() : 1,
            response->getVolume(),
            i
        );

        waveFile.DestroyInternalBuffer();
    }

    m_simulator->startAudioRenderingThread();
}

void EngineSimApplication::drawGenerated(
    const GeometryGenerator::GeometryIndices &indices,
    int layer)
{
    drawGenerated(indices, layer, m_shaders.GetRegularFlags());
}

void EngineSimApplication::drawGeneratedUi(
    const GeometryGenerator::GeometryIndices &indices,
    int layer)
{
    drawGenerated(indices, layer, m_shaders.GetUiFlags());
}

void EngineSimApplication::drawGenerated(
    const GeometryGenerator::GeometryIndices &indices,
    int layer,
    dbasic::StageEnableFlags flags)
{
    m_engine.DrawGeneric(
        flags,
        m_geometryIndexBuffer,
        m_geometryVertexBuffer,
        sizeof(dbasic::Vertex),
        indices.BaseIndex,
        indices.BaseVertex,
        indices.FaceCount,
        false,
        layer);
}

void EngineSimApplication::configure(const ApplicationSettings &settings) {
    m_applicationSettings = settings;

    if (settings.startFullscreen) {
        m_engine.GetGameWindow()->SetWindowStyle(ysWindow::WindowStyle::Fullscreen);
    }

    m_background = ysColor::srgbiToLinear(m_applicationSettings.colorBackground);
    m_foreground = ysColor::srgbiToLinear(m_applicationSettings.colorForeground);
    m_shadow = ysColor::srgbiToLinear(m_applicationSettings.colorShadow);
    m_highlight1 = ysColor::srgbiToLinear(m_applicationSettings.colorHighlight1);
    m_highlight2 = ysColor::srgbiToLinear(m_applicationSettings.colorHighlight2);
    m_pink = ysColor::srgbiToLinear(m_applicationSettings.colorPink);
    m_red = ysColor::srgbiToLinear(m_applicationSettings.colorRed);
    m_orange = ysColor::srgbiToLinear(m_applicationSettings.colorOrange);
    m_yellow = ysColor::srgbiToLinear(m_applicationSettings.colorYellow);
    m_blue = ysColor::srgbiToLinear(m_applicationSettings.colorBlue);
    m_green = ysColor::srgbiToLinear(m_applicationSettings.colorGreen);
}

void EngineSimApplication::createObjects() {
    const EngineDescription &engine = *getSnapshot().engine;
    for (int i = 0; i < static_cast<int>(engine.cylinders.size()); ++i) {
        ConnectingRodObject *rodObject = new ConnectingRodObject;
        rodObject->initialize(this);
        rodObject->m_cylinder = i;
        m_objects.push_back(rodObject);

        PistonObject *pistonObject = new PistonObject;
        pistonObject->initialize(this);
        pistonObject->m_cylinder = i;
        m_objects.push_back(pistonObject);

        CombustionChamberObject *ccObject = new CombustionChamberObject;
        ccObject->initialize(this);
        ccObject->m_cylinder = i;
        m_objects.push_back(ccObject);
    }

    for (int i = 0; i < static_cast<int>(engine.crankshafts.size()); ++i) {
        CrankshaftObject *crankshaftObject = new CrankshaftObject;
        crankshaftObject->initialize(this);
        crankshaftObject->m_crankshaft = i;
        m_objects.push_back(crankshaftObject);
    }

    for (int i = 0; i < static_cast<int>(engine.banks.size()); ++i) {
        CylinderBankObject *cbObject = new CylinderBankObject;
        cbObject->initialize(this);
        cbObject->m_bank = i;
        m_objects.push_back(cbObject);

        CylinderHeadObject *chObject = new CylinderHeadObject;
        chObject->initialize(this);
        chObject->m_bank = i;
        m_objects.push_back(chObject);
    }
}

void EngineSimApplication::destroyObjects() {
    for (SimulationObject *object : m_objects) {
        object->destroy();
        delete object;
    }

    m_objects.clear();
}

const SimulationObject::ViewParameters &
    EngineSimApplication::getViewParameters() const
{
    return m_viewParameters;
}

bool EngineSimApplication::isKeyDown(ysKey::Code key) {
    return !isOverlayOpen()
        && !m_capturedKeys.contains(static_cast<int>(key))
        && m_engine.IsKeyDown(key);
}

bool EngineSimApplication::processKeyDown(ysKey::Code key) {
    return !isOverlayOpen()
        && !m_capturedKeys.contains(static_cast<int>(key))
        && m_engine.ProcessKeyDown(key);
}

bool EngineSimApplication::isControllerDown(ControllerButton button) {
    return !isOverlayOpen()
        && !m_capturedControllerButtons.contains(static_cast<int>(button))
        && m_gameController.isDown(button);
}

bool EngineSimApplication::processControllerDown(ControllerButton button) {
    return !isOverlayOpen()
        && !m_capturedControllerButtons.contains(static_cast<int>(button))
        && m_gameController.wasPressed(button);
}

bool EngineSimApplication::isControllerActionDown(ControllerMapping::Action action) {
    if (ControllerMapping::isAxis(action)) return false;
    return isControllerDown(m_controllerMapping.getButton(action));
}

bool EngineSimApplication::processControllerActionDown(ControllerMapping::Action action) {
    if (ControllerMapping::isAxis(action)) return false;
    return processControllerDown(m_controllerMapping.getButton(action));
}

float EngineSimApplication::getControllerAxis(ControllerMapping::Action action) {
    if (!ControllerMapping::isAxis(action) || isOverlayOpen()) return 0.0f;
    return m_gameController.getAxis(m_controllerMapping.getAxis(action));
}

void EngineSimApplication::loadControllerMapping(const dbasic::Path &configFolder) {
    std::string warning;

    const dbasic::Path bundled = m_dataRoot.Append("configuration/controller.conf");
    if (bundled.Exists()) m_controllerMapping.loadFile(bundled.ToString(), &warning);

    const dbasic::Path user = configFolder.Append("controller.conf");
    if (user.Exists()) m_controllerMapping.loadFile(user.ToString(), &warning);

    m_controllerMapping.reportSharedInputs(&warning);
    m_gameController.setDeadzones(
        m_controllerMapping.getStickDeadzone(), m_controllerMapping.getTriggerDeadzone());

    m_controllerMappingWarned = !warning.empty();
    if (m_controllerMappingWarned) {
        fprintf(stderr, "Controller mapping:\n%s\n", warning.c_str());
        if (m_infoCluster != nullptr) m_infoCluster->setLogMessage("CONTROLLER MAPPING: SEE TERMINAL");
    }
}

void EngineSimApplication::syncOptionsToControls() {
    m_controls.audio.gearWhineEnabled = m_optionsMenu.isGearWhineEnabled();
    m_controls.audio.gearWhineVolume = m_optionsMenu.getGearWhineVolume();
    if (m_infoCluster != nullptr) {
        std::stringstream ss;
        ss << "Gear whine: " << (m_controls.audio.gearWhineEnabled ? "ON" : "OFF")
           << " (" << static_cast<int>(std::lround(m_controls.audio.gearWhineVolume * 100.0f)) << "%)";
        m_infoCluster->setLogMessage(ss.str());
    }
}

void EngineSimApplication::processOverlayInput() {
    const bool carListOpen = m_carList.isOpen();
    const bool optionsOpen = m_optionsMenu.isOpen();
    const bool open = carListOpen || optionsOpen;
    const bool fine = m_engine.IsKeyDown(ysKey::Code::Shift);

    for (int i = 0; i < static_cast<int>(ysKey::Code::Count); ++i) {
        const ysKey::Code key = static_cast<ysKey::Code>(i);
        if (!m_capturedKeys.update(i, open, m_engine.IsKeyDown(key))) continue;

        if (carListOpen) {
            if (key == ysKey::Code::Up) m_carList.move(-1);
            else if (key == ysKey::Code::Down) m_carList.move(1);
            else if (key == ysKey::Code::Return) m_carList.startLoading();
            else if (key == ysKey::Code::Escape) m_carList.close();
        }
        else if (optionsOpen) {
            if (key == ysKey::Code::Up) m_optionsMenu.move(-1);
            else if (key == ysKey::Code::Down) m_optionsMenu.move(1);
            else if (key == ysKey::Code::Left) {
                m_optionsMenu.adjust(-1, fine);
                syncOptionsToControls();
            }
            else if (key == ysKey::Code::Right) {
                m_optionsMenu.adjust(1, fine);
                syncOptionsToControls();
            }
            else if (key == ysKey::Code::Return || key == ysKey::Code::Space) {
                m_optionsMenu.activate();
                syncOptionsToControls();
            }
            else if (key == ysKey::Code::Escape || key == ysKey::Code::O) {
                m_optionsMenu.close();
            }
        }
    }

    for (int i = 0; i < GameController::ButtonCount; ++i) {
        const ControllerButton button = static_cast<ControllerButton>(i);
        if (!m_capturedControllerButtons.update(i, open, m_gameController.isDown(button))) continue;

        if (carListOpen) {
            if (button == m_controllerMapping.getButton(ControllerMapping::Action::ListUp)) m_carList.move(-1);
            else if (button == m_controllerMapping.getButton(ControllerMapping::Action::ListDown)) m_carList.move(1);
            else if (button == m_controllerMapping.getButton(ControllerMapping::Action::ListLoad)) m_carList.startLoading();
            else if (button == m_controllerMapping.getButton(ControllerMapping::Action::ListClose)) m_carList.close();
        }
        else if (optionsOpen) {
            if (button == m_controllerMapping.getButton(ControllerMapping::Action::ListUp)) m_optionsMenu.move(-1);
            else if (button == m_controllerMapping.getButton(ControllerMapping::Action::ListDown)) m_optionsMenu.move(1);
            else if (button == m_controllerMapping.getButton(ControllerMapping::Action::ListLoad)) {
                m_optionsMenu.activate();
                syncOptionsToControls();
            }
            else if (button == m_controllerMapping.getButton(ControllerMapping::Action::ListClose)) {
                m_optionsMenu.close();
            }
        }
    }
}

bool EngineSimApplication::reloadScript(const std::string &carScript) {
    m_simulationThread.stop();
    m_audioSource->SetMode(ysAudioSource::Mode::Stop);
    silenceAudio(0, 44100);
    const bool loaded = loadScript(carScript);
    m_audioSource->SetMode(ysAudioSource::Mode::Loop);
    startSimulation();

    if (loaded) {
        m_carScript = carScript;
        if (m_paused) m_infoCluster->setLogMessage("Simulation paused");
    }

    // Leave the time this took out of the average frame rate
    ysTimingSystem::Get()->Initialize();

    return loaded;
}

bool EngineSimApplication::loadScript(const std::string &carScript) {
    Engine *engine = nullptr;
    Vehicle *vehicle = nullptr;
    Transmission *transmission = nullptr;

#ifdef ATG_ENGINE_SIM_PIRANHA_ENABLED
    // Search for user defined assets first, then fallback to data
    std::vector<piranha::IrPath> searchPaths;
    searchPaths.push_back(m_userData.Append("assets").ToString());
    searchPaths.push_back(m_dataRoot.Append("assets").ToString());
    searchPaths.push_back(m_dataRoot.Append("es").ToString());

    std::string problem;
    std::vector<piranha::IrPath> scripts;
    if (carScript.empty()) {
        // Try and load the local version first, if not fallback to the default one in data
        scripts.push_back(m_userData.Append("assets/main.mr").ToString());
        scripts.push_back(m_dataRoot.Append("assets/main.mr").ToString());
        problem = "No assets/main.mr in " + m_userData.ToString() + " or " + m_dataRoot.ToString();
    }
    else {
        const std::string path = m_outputPath.Append("picked_car.mr").ToString();
        std::ofstream file(path);
        file << CarList::mainScript(carScript);
        file.close();
        if (file) scripts.push_back(path);
        problem = "Can't write " + path;
    }

    for (const auto &script : scripts) {
        // Skip this path if the script doesn't exist
        if (!script.exists()) {
            continue;
        }

        std::ostringstream outputLog;

        es_script::Compiler compiler;
        compiler.initialize(searchPaths);
        const bool compiled = compiler.compile(script.toString(), outputLog);
        if (compiled) {
            const es_script::Compiler::Output output = compiler.execute(outputLog);
            // A car doesn't set a theme, so keep the one from main.mr. A script without an
            // engine changes nothing.
            if (carScript.empty() && output.engine != nullptr) configure(output.applicationSettings);

            engine = output.engine;
            vehicle = output.vehicle;
            transmission = output.transmission;
        }

        compiler.destroy();

        const std::string log = outputLog.str();
        problem = carScript.empty() ? script.toString() : carScript;
        if (!compiled) problem += " doesn't compile:\n" + log;
        else if (!log.empty()) problem += " doesn't run:\n" + log;
        else problem += " doesn't set an engine";

        // Don't try any other scripts or we'd nuke the error log
        break;
    }

    // Emptied if all went well
    const auto outputLogPath = m_outputPath.Append("error_log.log").ToString();
    std::ofstream outputLogFile(outputLogPath, std::ios::out);

    if (engine == nullptr) {
        outputLogFile << problem << "\n";
        fprintf(stderr, "%s\nThis is also in %s\n", problem.c_str(), outputLogPath.c_str());
        if (m_infoCluster != nullptr) m_infoCluster->setLogMessage(ScriptErrorMessage);

        // Keep the current engine, if there is one
        return false;
    }
#endif /* ATG_ENGINE_SIM_PIRANHA_ENABLED */

    if (vehicle == nullptr) {
        Vehicle::Parameters vehParams;
        vehParams.mass = units::mass(1597, units::kg);
        vehParams.diffRatio = 3.42;
        vehParams.tireRadius = units::distance(10, units::inch);
        vehParams.dragCoefficient = 0.25;
        vehParams.crossSectionArea = units::distance(6.0, units::foot) * units::distance(6.0, units::foot);
        vehParams.rollingResistance = 2000.0;
        vehicle = new Vehicle;
        vehicle->initialize(vehParams);
    }

    if (transmission == nullptr) {
        const double gearRatios[] = { 2.97, 2.07, 1.43, 1.00, 0.84, 0.56 };
        Transmission::Parameters tParams;
        tParams.GearCount = 6;
        tParams.GearRatios = gearRatios;
        tParams.MaxClutchTorque = units::torque(1000.0, units::ft_lb);
        transmission = new Transmission;
        transmission->initialize(tParams);
    }

    loadEngine(engine, vehicle, transmission);
    refreshUserInterface();

    return true;
}

void EngineSimApplication::processViewInput(float dt) {
    dt = static_cast<float>(clamp(dt, 1 / 200.0f, 1 / 30.0f));

    if (isKeyDown(ysKey::Code::F1)) {
        m_displayAngle += dt * 1.0f;
    }
    else if (isKeyDown(ysKey::Code::F2)) {
        m_displayAngle -= dt * 1.0f;
    }
    else if (processKeyDown(ysKey::Code::F3)) {
        m_displayAngle = 0.0f;
    }

    const float controllerView = getControllerAxis(ControllerMapping::Action::ViewRotate);
    if (controllerView != 0.0f) {
        m_displayAngle += controllerView * dt * 1.5f;
    }
}

void EngineSimApplication::processEngineInput() {
    const SimulationSnapshot &snapshot = getSnapshot();
    const EngineDescription &engine = *snapshot.engine;

    m_controls.simulationSpeed = 1.0;
    if (isKeyDown(ysKey::Code::N1)) {
        m_controls.simulationSpeed = 1 / 10.0;
    }
    else if (isKeyDown(ysKey::Code::N2)) {
        m_controls.simulationSpeed = 1 / 100.0;
    }
    else if (isKeyDown(ysKey::Code::N3)) {
        m_controls.simulationSpeed = 1 / 200.0;
    }
    else if (isKeyDown(ysKey::Code::N4)) {
        m_controls.simulationSpeed = 1 / 500.0;
    }
    else if (isKeyDown(ysKey::Code::N5)) {
        m_controls.simulationSpeed = 1 / 1000.0;
    }

    const float dt = m_engine.GetFrameLength();
    const bool fineControlMode = isKeyDown(ysKey::Code::Space);

    const int mouseWheel = m_engine.GetMouseWheel();
    const int mouseWheelDelta = mouseWheel - m_lastMouseWheel;
    m_lastMouseWheel = mouseWheel;

    bool fineControlInUse = false;
    if (isKeyDown(ysKey::Code::Z)) {
        const double rate = fineControlMode
            ? 0.001
            : 0.01;

        Synthesizer::AudioParameters &audio = m_controls.audio;
        audio.volume = clamp(audio.volume + mouseWheelDelta * rate * dt);

        fineControlInUse = true;

        m_infoCluster->setLogMessage("[Z] - Set volume to " + std::to_string(audio.volume));
    }
    else if (isKeyDown(ysKey::Code::X)) {
        const double rate = fineControlMode
            ? 0.001
            : 0.01;

        Synthesizer::AudioParameters &audio = m_controls.audio;
        audio.convolution = clamp(audio.convolution + mouseWheelDelta * rate * dt);

        fineControlInUse = true;

        m_infoCluster->setLogMessage("[X] - Set convolution level to " + std::to_string(audio.convolution));
    }
    else if (isKeyDown(ysKey::Code::C)) {
        const double rate = fineControlMode
            ? 0.00001
            : 0.001;

        Synthesizer::AudioParameters &audio = m_controls.audio;
        audio.dF_F_mix = clamp(audio.dF_F_mix + mouseWheelDelta * rate * dt);

        fineControlInUse = true;

        m_infoCluster->setLogMessage("[C] - Set high freq. gain to " + std::to_string(audio.dF_F_mix));
    }
    else if (isKeyDown(ysKey::Code::V)) {
        const double rate = fineControlMode
            ? 0.001
            : 0.01;

        Synthesizer::AudioParameters &audio = m_controls.audio;
        audio.airNoise = clamp(audio.airNoise + mouseWheelDelta * rate * dt);

        fineControlInUse = true;

        m_infoCluster->setLogMessage("[V] - Set low freq. noise to " + std::to_string(audio.airNoise));
    }
    else if (isKeyDown(ysKey::Code::B)) {
        const double rate = fineControlMode
            ? 0.001
            : 0.01;

        Synthesizer::AudioParameters &audio = m_controls.audio;
        audio.inputSampleNoise = clamp(audio.inputSampleNoise + mouseWheelDelta * rate * dt);

        fineControlInUse = true;

        m_infoCluster->setLogMessage("[B] - Set high freq. noise to " + std::to_string(audio.inputSampleNoise));
    }
    else if (isKeyDown(ysKey::Code::N)) {
        const double rate = fineControlMode
            ? 10.0
            : 100.0;

        m_controls.simulationFrequency = static_cast<int>(clamp(
            m_controls.simulationFrequency + mouseWheelDelta * rate * dt,
            400.0, 400000.0));
        fineControlInUse = true;

        m_infoCluster->setLogMessage("[N] - Set simulation freq to " + std::to_string(m_controls.simulationFrequency));
    }
    else if (isKeyDown(ysKey::Code::G) && m_controls.dynoHold) {
        if (mouseWheelDelta > 0) {
            m_controls.dynoSpeed += engine.dynoHoldStep;
        }
        else if (mouseWheelDelta < 0) {
            m_controls.dynoSpeed -= engine.dynoHoldStep;
        }

        m_controls.dynoSpeed = clamp(m_controls.dynoSpeed, engine.dynoMinSpeed, engine.dynoMaxSpeed);

        m_infoCluster->setLogMessage("[G] - Set dyno speed to " + std::to_string(units::toRpm(m_controls.dynoSpeed)));
        fineControlInUse = true;
    }

    int holdSpeedDirection = 0;
    if (m_controls.dynoHold) {
        const bool up = isControllerActionDown(ControllerMapping::Action::HoldSpeedUp);
        const bool down = isControllerActionDown(ControllerMapping::Action::HoldSpeedDown);
        if (up && !down) holdSpeedDirection = 1;
        else if (down && !up) holdSpeedDirection = -1;
    }

    bool changeHoldSpeed = false;
    if (holdSpeedDirection != m_controllerHoldSpeedDirection) {
        m_controllerHoldSpeedDirection = holdSpeedDirection;
        m_controllerHoldSpeedTimer = 0.0;
        changeHoldSpeed = holdSpeedDirection != 0;
    }
    else if (holdSpeedDirection != 0) {
        constexpr double InitialDelay = 0.35;
        constexpr double RepeatInterval = 0.08;
        m_controllerHoldSpeedTimer += dt;
        if (m_controllerHoldSpeedTimer >= InitialDelay) {
            m_controllerHoldSpeedTimer = InitialDelay - RepeatInterval;
            changeHoldSpeed = true;
        }
    }

    if (changeHoldSpeed) {
        m_controls.dynoSpeed += holdSpeedDirection * engine.dynoHoldStep;
        m_controls.dynoSpeed = clamp(m_controls.dynoSpeed, engine.dynoMinSpeed, engine.dynoMaxSpeed);
        m_infoCluster->setLogMessage("Set dyno speed to " + std::to_string(units::toRpm(m_controls.dynoSpeed)));
    }

    const double prevTargetThrottle = m_targetSpeedSetting;
    m_targetSpeedSetting = fineControlMode ? m_targetSpeedSetting : 0.0;
    if (isKeyDown(ysKey::Code::Q)) {
        m_targetSpeedSetting = 0.01;
    }
    else if (isKeyDown(ysKey::Code::W)) {
        m_targetSpeedSetting = 0.1;
    }
    else if (isKeyDown(ysKey::Code::E)) {
        m_targetSpeedSetting = 0.2;
    }
    else if (isKeyDown(ysKey::Code::R)) {
        m_targetSpeedSetting = 1.0;
    }
    else if (fineControlMode && !fineControlInUse) {
        m_targetSpeedSetting = clamp(m_targetSpeedSetting + mouseWheelDelta * 0.0001);
    }

    if (prevTargetThrottle != m_targetSpeedSetting) {
        m_infoCluster->setLogMessage("Speed control set to " + std::to_string(m_targetSpeedSetting));
    }

    // Kept out of m_targetSpeedSetting, which fine control holds on to
    const double controllerThrottle = clamp(
        getControllerAxis(ControllerMapping::Action::Throttle), 0.0f, 1.0f);
    const double targetThrottle = controllerThrottle > 0.0 ? controllerThrottle : m_targetSpeedSetting;
    m_speedSetting = targetThrottle * 0.5 + 0.5 * m_speedSetting;

    m_controls.speedControl = m_speedSetting;
    if (processKeyDown(ysKey::Code::M)) {
        const int currentLayer = getViewParameters().Layer0;
        if (currentLayer + 1 < engine.maxDepth) {
            setViewLayer(currentLayer + 1);
        }

        m_infoCluster->setLogMessage("[M] - Set render layer to " + std::to_string(getViewParameters().Layer0));
    }

    if (processKeyDown(ysKey::Code::OEM_Comma)) {
        if (getViewParameters().Layer0 - 1 >= 0)
            setViewLayer(getViewParameters().Layer0 - 1);

        m_infoCluster->setLogMessage("[,] - Set render layer to " + std::to_string(getViewParameters().Layer0));
    }

    if (processKeyDown(ysKey::Code::P) || processControllerActionDown(ControllerMapping::Action::Cabin)) {
        m_inCabin = !m_inCabin;

        m_controls.audio.cabin = m_inCabin ? 1.0f : 0.0f;

        m_infoCluster->setLogMessage(m_inCabin
            ? "Listening from the cabin"
            : "Listening from outside");
    }

    if (processKeyDown(ysKey::Code::D) || processControllerActionDown(ControllerMapping::Action::Dyno)) {
        m_controls.dynoEnabled = !m_controls.dynoEnabled;

        const std::string msg = m_controls.dynoEnabled
            ? "DYNOMOMETER ENABLED"
            : "DYNOMOMETER DISABLED";
        m_infoCluster->setLogMessage(msg);
    }

    if (processKeyDown(ysKey::Code::H) || processControllerActionDown(ControllerMapping::Action::RpmHold)) {
        m_controls.dynoHold = !m_controls.dynoHold;

        const std::string msg = m_controls.dynoHold
            ? m_controls.dynoEnabled ? "HOLD ENABLED" : "HOLD ON STANDBY [ENABLE DYNO. FOR HOLD]"
            : "HOLD DISABLED";
        m_infoCluster->setLogMessage(msg);
    }

    if (m_controls.dynoEnabled) {
        if (!m_controls.dynoHold && !m_paused) {
            if (snapshot.dynoTorque > units::torque(1.0, units::ft_lb)) {
                m_controls.dynoSpeed += units::rpm(500) * dt;
            }
            else {
                m_controls.dynoSpeed *= (1 / (1 + dt));
            }

            if (m_controls.dynoSpeed > engine.redline) {
                m_controls.dynoEnabled = false;
                m_controls.dynoSpeed = units::rpm(0);
            }
        }
    }
    else {
        if (!m_controls.dynoHold) {
            m_controls.dynoSpeed = units::rpm(0);
        }
    }

    m_controls.dynoSpeed = clamp(m_controls.dynoSpeed, engine.dynoMinSpeed, engine.dynoMaxSpeed);

    const bool prevStarterEnabled = m_controls.starterEnabled;
    if (isKeyDown(ysKey::Code::S) || isControllerActionDown(ControllerMapping::Action::Starter)) {
        m_controls.starterEnabled = true;
    }
    else {
        m_controls.starterEnabled = false;
    }

    if (prevStarterEnabled != m_controls.starterEnabled) {
        const std::string msg = m_controls.starterEnabled
            ? "STARTER ENABLED"
            : "STARTER DISABLED";
        m_infoCluster->setLogMessage(msg);
    }

    if (processKeyDown(ysKey::Code::A) || processControllerActionDown(ControllerMapping::Action::Ignition)) {
        m_controls.ignitionEnabled = !m_controls.ignitionEnabled;

        const std::string msg = m_controls.ignitionEnabled
            ? "IGNITION ENABLED"
            : "IGNITION DISABLED";
        m_infoCluster->setLogMessage(msg);
    }

    if (processKeyDown(ysKey::Code::Up) || processControllerActionDown(ControllerMapping::Action::ShiftUp)) {
        if (m_controls.gear + 1 < engine.gearCount) ++m_controls.gear;

        m_infoCluster->setLogMessage(
            "UPSHIFTED TO " + std::to_string(m_controls.gear + 1));
    }
    else if (processKeyDown(ysKey::Code::Down) || processControllerActionDown(ControllerMapping::Action::ShiftDown)) {
        if (m_controls.gear > -1) --m_controls.gear;

        if (m_controls.gear != -1) {
            m_infoCluster->setLogMessage(
                "DOWNSHIFTED TO " + std::to_string(m_controls.gear + 1));
        }
        else {
            m_infoCluster->setLogMessage("SHIFTED TO NEUTRAL");
        }
    }

    const double controllerClutch = clamp(
        getControllerAxis(ControllerMapping::Action::Clutch), 0.0f, 1.0f);
    if (controllerClutch > 0.0) {
        m_targetClutchPressure = 1.0 - controllerClutch;
    }
    else if (isKeyDown(ysKey::Code::T)) {
        m_targetClutchPressure -= 0.2 * dt;
    }
    else if (isKeyDown(ysKey::Code::U)) {
        m_targetClutchPressure += 0.2 * dt;
    }
    else if (isKeyDown(ysKey::Code::Shift)) {
        m_targetClutchPressure = 0.0;
        m_infoCluster->setLogMessage("CLUTCH DEPRESSED");
    }
    else if (!isKeyDown(ysKey::Code::Y)) {
        m_targetClutchPressure = 1.0;
    }

    m_targetClutchPressure = clamp(m_targetClutchPressure);

    double clutchRC = 0.001;
    if (isKeyDown(ysKey::Code::Space)) {
        clutchRC = 1.0;
    }

    const double clutch_s = dt / (dt + clutchRC);
    m_clutchPressure = m_clutchPressure * (1 - clutch_s) + m_targetClutchPressure * clutch_s;
    m_controls.clutchPressure = m_clutchPressure;
}

void EngineSimApplication::renderScene() {
    getShaders()->ResetBaseColor();
    getShaders()->SetObjectTransform(ysMath::LoadIdentity());

    m_textRenderer.SetColor(ysColor::linearToSrgb(m_foreground));
    m_shaders.SetClearColor(ysColor::linearToSrgb(m_shadow));

    const int screenWidth = m_engine.GetGameWindow()->GetGameWidth();
    const int screenHeight = m_engine.GetGameWindow()->GetGameHeight();
    const float aspectRatio = screenWidth / (float)screenHeight;

    const Point cameraPos = m_engineView->getCameraPosition();
    m_shaders.m_cameraPosition = ysMath::LoadVector(cameraPos.x, cameraPos.y);

    m_shaders.CalculateUiCamera(screenWidth, screenHeight);

    if (m_screen == 0) {
        Bounds windowBounds((float)screenWidth, (float)screenHeight, { 0, (float)screenHeight });
        Grid grid;
        grid.v_cells = 2;
        grid.h_cells = 3;
        Grid grid3x3;
        grid3x3.v_cells = 3;
        grid3x3.h_cells = 3;
        m_engineView->setDrawFrame(true);
        m_engineView->setBounds(grid.get(windowBounds, 1, 0, 1, 1));
        m_engineView->setLocalPosition({ 0, 0 });

        m_rightGaugeCluster->m_bounds = grid.get(windowBounds, 2, 0, 1, 2);
        m_oscCluster->m_bounds = grid.get(windowBounds, 1, 1);
        m_performanceCluster->m_bounds = grid3x3.get(windowBounds, 0, 1);
        m_loadSimulationCluster->m_bounds = grid3x3.get(windowBounds, 0, 2);

        Grid grid1x3;
        grid1x3.v_cells = 3;
        grid1x3.h_cells = 1;
        m_mixerCluster->m_bounds = grid1x3.get(grid3x3.get(windowBounds, 0, 0), 0, 2);
        m_infoCluster->m_bounds = grid1x3.get(grid3x3.get(windowBounds, 0, 0), 0, 0, 1, 2);

        m_engineView->setVisible(true);
        m_rightGaugeCluster->setVisible(true);
        m_oscCluster->setVisible(true);
        m_performanceCluster->setVisible(true);
        m_loadSimulationCluster->setVisible(true);
        m_mixerCluster->setVisible(true);
        m_infoCluster->setVisible(true);

        m_oscCluster->activate();
    }
    else if (m_screen == 1) {
        Bounds windowBounds((float)screenWidth, (float)screenHeight, { 0, (float)screenHeight });
        m_engineView->setDrawFrame(false);
        m_engineView->setBounds(windowBounds);
        m_engineView->setLocalPosition({ 0, 0 });
        m_engineView->activate();

        m_engineView->setVisible(true);
        m_rightGaugeCluster->setVisible(false);
        m_oscCluster->setVisible(false);
        m_performanceCluster->setVisible(false);
        m_loadSimulationCluster->setVisible(false);
        m_mixerCluster->setVisible(false);
        m_infoCluster->setVisible(false);
    }
    else if (m_screen == 2) {
        Bounds windowBounds((float)screenWidth, (float)screenHeight, { 0, (float)screenHeight });
        Grid grid;
        grid.v_cells = 1;
        grid.h_cells = 3;
        m_engineView->setDrawFrame(true);
        m_engineView->setBounds(grid.get(windowBounds, 0, 0, 2, 1));
        m_engineView->setLocalPosition({ 0, 0 });
        m_engineView->activate();

        m_rightGaugeCluster->m_bounds = grid.get(windowBounds, 2, 0, 1, 1);

        m_engineView->setVisible(true);
        m_rightGaugeCluster->setVisible(true);
        m_oscCluster->setVisible(false);
        m_performanceCluster->setVisible(false);
        m_loadSimulationCluster->setVisible(false);
        m_mixerCluster->setVisible(false);
        m_infoCluster->setVisible(false);
    }

    const float cameraAspectRatio =
        m_engineView->m_bounds.width() / m_engineView->m_bounds.height();
    m_engine.GetDevice()->ResizeRenderTarget(
        m_mainRenderTarget,
        m_engineView->m_bounds.width(),
        m_engineView->m_bounds.height(),
        m_engineView->m_bounds.width(),
        m_engineView->m_bounds.height()
    );
    m_engine.GetDevice()->RepositionRenderTarget(
        m_mainRenderTarget,
        m_engineView->m_bounds.getPosition(Bounds::tl).x,
        screenHeight - m_engineView->m_bounds.getPosition(Bounds::tl).y
    );
    m_shaders.CalculateCamera(
        cameraAspectRatio * m_displayHeight / m_engineView->m_zoom,
        m_displayHeight / m_engineView->m_zoom,
        m_engineView->m_bounds,
        m_screenWidth,
        m_screenHeight,
        m_displayAngle);

    // Over the engine, the only part of any screen without text, which would show through
    m_carListView->m_bounds = m_engineView->m_bounds;
    m_carListView->setVisible(m_carList.isOpen());
    if (m_carList.isOpen()) m_carListView->activate();

    m_optionsMenuView->m_bounds = m_engineView->m_bounds;
    m_optionsMenuView->setVisible(m_optionsMenu.isOpen());
    if (m_optionsMenu.isOpen()) m_optionsMenuView->activate();

    m_geometryGenerator.reset();

    render();

    m_engine.GetDevice()->EditBufferDataRange(
        m_geometryVertexBuffer,
        (char *)m_geometryGenerator.getVertexData(),
        sizeof(dbasic::Vertex) * m_geometryGenerator.getCurrentVertexCount(),
        0);

    m_engine.GetDevice()->EditBufferDataRange(
        m_geometryIndexBuffer,
        (char *)m_geometryGenerator.getIndexData(),
        sizeof(unsigned short) * m_geometryGenerator.getCurrentIndexCount(),
        0);
}

void EngineSimApplication::refreshUserInterface() {
    m_uiManager.destroy();
    m_uiManager.initialize(this);

    m_engineView = m_uiManager.getRoot()->addElement<EngineView>();
    m_rightGaugeCluster = m_uiManager.getRoot()->addElement<RightGaugeCluster>();
    m_oscCluster = m_uiManager.getRoot()->addElement<OscilloscopeCluster>();
    m_performanceCluster = m_uiManager.getRoot()->addElement<PerformanceCluster>();
    m_loadSimulationCluster = m_uiManager.getRoot()->addElement<LoadSimulationCluster>();
    m_mixerCluster = m_uiManager.getRoot()->addElement<MixerCluster>();
    m_infoCluster = m_uiManager.getRoot()->addElement<InfoCluster>();
    m_carListView = m_uiManager.getRoot()->addElement<CarListView>();
    m_optionsMenuView = m_uiManager.getRoot()->addElement<OptionsMenuView>();

    m_carListView->setCarList(&m_carList);
    m_optionsMenuView->setOptionsMenu(&m_optionsMenu);
}

void EngineSimApplication::startRecording() {
    m_recording = true;

#ifdef ATG_ENGINE_SIM_VIDEO_CAPTURE
    atg_dtv::Encoder::VideoSettings settings{};

    // Output filename
    settings.fname = "../workspace/video_capture/engine_sim_video_capture.mp4";
    settings.inputWidth = m_engine.GetScreenWidth();
    settings.inputHeight = m_engine.GetScreenHeight();
    settings.width = settings.inputWidth;
    settings.height = settings.inputHeight;
    settings.hardwareEncoding = true;
    settings.inputAlpha = true;
    settings.bitRate = 40000000;

    m_encoder.run(settings, 2);
#endif /* ATG_ENGINE_SIM_VIDEO_CAPTURE */
}

void EngineSimApplication::updateScreenSizeStability() {
    m_screenResolution[m_screenResolutionIndex][0] = m_engine.GetScreenWidth();
    m_screenResolution[m_screenResolutionIndex][1] = m_engine.GetScreenHeight();

    m_screenResolutionIndex = (m_screenResolutionIndex + 1) % ScreenResolutionHistoryLength;
}

bool EngineSimApplication::readyToRecord() {
    const int w = m_screenResolution[0][0];
    const int h = m_screenResolution[0][1];

    if (w <= 0 && h <= 0) return false;
    if ((w % 2) != 0 || (h % 2) != 0) return false;

    for (int i = 1; i < ScreenResolutionHistoryLength; ++i) {
        if (m_screenResolution[i][0] != w) return false;
        if (m_screenResolution[i][1] != h) return false;
    }

    return true;
}

void EngineSimApplication::stopRecording() {
    m_recording = false;

#ifdef ATG_ENGINE_SIM_VIDEO_CAPTURE
    m_encoder.commit();
    m_encoder.stop();
#endif /* ATG_ENGINE_SIM_VIDEO_CAPTURE */
}

void EngineSimApplication::recordFrame() {
#ifdef ATG_ENGINE_SIM_VIDEO_CAPTURE
    atg_dtv::Frame *frame = m_encoder.newFrame(false);
    if (frame != nullptr && m_encoder.getError() == atg_dtv::Encoder::Error::None) {
        m_engine.GetDevice()->ReadRenderTarget(m_engine.GetScreenRenderTarget(), frame->m_rgb);
    }

    m_encoder.submitFrame();
#endif /* ATG_ENGINE_SIM_VIDEO_CAPTURE */
}
