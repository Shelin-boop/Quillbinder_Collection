#pragma once
// The real model: Quillbinder's AI engine (libqbai of the package "ai-engine", tools/QbAi.h: llama.cpp on ggml with Vulkan), which
// the server carries beside itself. The library is opened with QLibrary and every call runs in one thread of this class.
// The device is chosen by the program's one rule (core/AiEngine.h, pickDevice): the graphics card whose free memory holds the model, a
// card with memory of its own before a graphics part of the processor, else the processor.
#include "Worker.h"

#include "core/AiEngine.h"

#include <QMutex>
#include <QThread>
#include <QTimer>

namespace qbts {

class Runner;

class EngineWorker : public Worker
{
    Q_OBJECT
public:
    // library: libqbai's file
    explicit EngineWorker(const QString &library, QObject *parent = nullptr);
    ~EngineWorker() override;

    struct Model {
        QString id, title, prompt, path;
    };
    void setModel(const Model &model);                // an empty path: none is downloaded
    Model model() const { return m_model; }
    void setDevice(const QString &choice);            // "auto", "cpu" or "gpu:<name>" (ai::Device::choice)
    void setRestMinutes(int minutes);                 // 0: the model stays in the memory

    State state() const override { return m_state; }
    QString modelTitle() const override { return m_model.title; }
    QString modelPrompt() const override { return m_model.prompt; }
    void wake() override;
    void rest() override;
    void ask(const Question &q) override;

    // looked up once at the start: the devices of this computer (the processor first); empty until devicesKnown()
    QList<qb::ai::Device> devices() const { return m_devices; }
    bool areDevicesKnown() const { return m_known; }
    // where the model is (or was the last time): "NVIDIA GeForce RTX 3060"; empty: not loaded yet
    QString deviceName() const { return m_deviceName; }
    bool onProcessor() const { return m_onProcessor; }
    QString problem() const { return m_problem; }     // the engine's own words (English), for a detail line

signals:
    void devicesKnown();

private:
    void setState(State s);
    void load();
    void restartRest();

    QThread m_thread;
    Runner *m_runner = nullptr;
    Model m_model;
    QString m_choice = QStringLiteral("auto");
    State m_state = State::NoModel;
    QList<qb::ai::Device> m_devices;
    bool m_known = false, m_onProcessor = false;
    QString m_deviceName, m_problem;
    QTimer m_rest;
    int m_loads = 0;                                  // counts the loads asked for: an older one's result is not taken
    bool m_busy = false;                              // a question is being worked on
    std::shared_ptr<std::atomic_bool> m_stop;
};

} // namespace qbts
