#pragma once

#include "speedtestclient.h"

#include <QObject>

class NvComputer;

// QML front end for SpeedTestClient: gets the host's address and, for each step,
// a one-time ticket from Apollo over the paired HTTPS connection.
class SpeedTest : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)

public:
    explicit SpeedTest(QObject* parent = nullptr);
    ~SpeedTest() override;

    // computerModel is the ComputerModel the PC view uses.
    Q_INVOKABLE void start(QObject* computerModel, int computerIndex);
    Q_INVOKABLE void cancel();

    bool isRunning() const { return m_Client.isRunning(); }

signals:
    void stepStarted(int bitrateKbps);
    void stepFinished(int bitrateKbps, double receivedKbps, double lossPercent, double jitterMs);
    void finished(int rttMs, int recommendedKbps);
    void failed(const QString& message);
    void runningChanged();

private:
    void fetchTicket();

    SpeedTestClient m_Client;
    NvComputer* m_Computer = nullptr;
    int m_Generation = 0;  // ticket replies from an earlier run are ignored
};
