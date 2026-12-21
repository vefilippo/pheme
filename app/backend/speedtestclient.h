#pragma once

#include "speedteststats.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVector>

class QTcpSocket;
class QUdpSocket;

// iperf3 client for Apollo's built-in speed test: UDP, reverse mode (the host sends),
// one stream. Runs a sequence of fixed-bitrate steps; each step is one iperf3 test and
// needs a fresh one-time ticket, which the owner supplies when ticketNeeded() is emitted.
// Event driven: lives on the thread that created it and never blocks.
class SpeedTestClient : public QObject
{
    Q_OBJECT

public:
    explicit SpeedTestClient(QObject* parent = nullptr);
    ~SpeedTestClient() override;

    void start(const QString& host);
    void cancel();

    void setSteps(const QVector<int>& stepsKbps) { m_Steps = stepsKbps; }
    void setStepSeconds(int seconds) { m_StepSeconds = seconds; }
    void setTimeoutMs(int ms) { m_TimeoutMs = ms; }

    bool isRunning() const { return m_Running; }

public slots:
    // Answers to ticketNeeded().
    void ticketReady(const QString& ticket, quint16 port);
    void ticketFailed(const QString& message);

signals:
    void ticketNeeded();
    void stepStarted(int bitrateKbps);
    void stepFinished(int bitrateKbps, double receivedKbps, double lossPercent, double jitterMs);
    void finished(int rttMs, int recommendedKbps);
    void failed(const QString& message);
    void runningChanged();

private:
    enum class Phase { Idle, WaitingTicket, Connecting, Control, WaitingUdp, Running };

    void beginStep();
    void requestTicket();
    void finishStep();
    void fail(const QString& message);
    void closeSockets(bool notifyServer);
    void setRunning(bool running);
    void restartTimeout();

    void onConnected();
    void onTcpReadyRead();
    void onTcpLost();
    void onUdpReadyRead();
    void onTimeout();
    void onStepElapsed();
    void sendUdpConnect();

    void handleState(signed char state);
    void writeState(signed char state);
    void writeJson(const QByteArray& json);
    QByteArray paramsJson() const;
    QByteArray resultsJson() const;

    // Configuration
    QVector<int> m_Steps {5000, 10000, 20000, 40000, 80000};
    int m_StepSeconds = 4;
    int m_TimeoutMs = 10000;

    // Run state
    bool m_Running = false;
    QString m_Host;
    int m_StepIndex = 0;
    QVector<SpeedTestStep> m_Results;
    int m_RttMs = -1;

    // Step state
    Phase m_Phase = Phase::Idle;
    QString m_Ticket;
    quint16 m_Port = 0;
    QPointer<QTcpSocket> m_Tcp;
    QPointer<QUdpSocket> m_Udp;
    QHostAddress m_UdpPeer;
    QByteArray m_In;
    bool m_ExpectServerResults = false;
    bool m_ExpectErrorCodes = false;
    qint64 m_ServerPackets = 0;
    int m_BusyRetries = 0;
    UdpStatsAccumulator m_Stats;
    QElapsedTimer m_ConnectClock;
    QTimer m_Timeout;
    QTimer m_StepTimer;
    QTimer m_UdpRetry;
};
