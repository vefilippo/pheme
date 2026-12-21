#include "speedtestclient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QtEndian>

#include <chrono>

namespace {
// iperf3 control states, sent as one signed byte.
const signed char TEST_START = 1;
const signed char TEST_RUNNING = 2;
const signed char TEST_END = 4;
const signed char PARAM_EXCHANGE = 9;
const signed char CREATE_STREAMS = 10;
const signed char SERVER_TERMINATE = 11;
const signed char CLIENT_TERMINATE = 12;
const signed char EXCHANGE_RESULTS = 13;
const signed char DISPLAY_RESULTS = 14;
const signed char IPERF_DONE = 16;
const signed char ACCESS_DENIED = -1;
const signed char SERVER_ERROR = -2;

// iperf3 writes these 32-bit values in the sender's byte order (little endian on x86/ARM).
const quint32 UDP_CONNECT_MSG = 0x36373839;
const quint32 UDP_CONNECT_REPLY = 0x39383736;
const quint32 LEGACY_UDP_CONNECT_REPLY = 987654321;

const int DATAGRAM_LEN = 1200;
const int MAX_JSON = 64 * 1024;

qint64 nowUs()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::system_clock::now().time_since_epoch()).count();
}

bool isConnectReply(const QByteArray& d)
{
    if (d.size() != 4) {
        return false;
    }
    quint32 le = qFromLittleEndian<quint32>(d.constData());
    quint32 be = qFromBigEndian<quint32>(d.constData());
    for (quint32 v : {le, be}) {
        if (v == UDP_CONNECT_REPLY || v == LEGACY_UDP_CONNECT_REPLY) {
            return true;
        }
    }
    return false;
}
}

SpeedTestClient::SpeedTestClient(QObject* parent)
    : QObject(parent)
{
    m_Timeout.setSingleShot(true);
    m_StepTimer.setSingleShot(true);
    m_UdpRetry.setInterval(500);
    connect(&m_Timeout, &QTimer::timeout, this, &SpeedTestClient::onTimeout);
    connect(&m_StepTimer, &QTimer::timeout, this, &SpeedTestClient::onStepElapsed);
    connect(&m_UdpRetry, &QTimer::timeout, this, &SpeedTestClient::sendUdpConnect);
}

SpeedTestClient::~SpeedTestClient()
{
    closeSockets(true);
}

void SpeedTestClient::start(const QString& host)
{
    if (m_Running) {
        return;
    }
    m_Host = host;
    m_StepIndex = 0;
    m_Results.clear();
    m_RttMs = -1;
    setRunning(true);
    beginStep();
}

void SpeedTestClient::cancel()
{
    if (!m_Running) {
        return;
    }
    closeSockets(true);
    m_Phase = Phase::Idle;
    setRunning(false);
}

void SpeedTestClient::setRunning(bool running)
{
    if (m_Running != running) {
        m_Running = running;
        emit runningChanged();
    }
}

void SpeedTestClient::beginStep()
{
    m_BusyRetries = 0;
    emit stepStarted(m_Steps[m_StepIndex]);
    requestTicket();
}

void SpeedTestClient::requestTicket()
{
    m_Phase = Phase::WaitingTicket;
    m_In.clear();
    m_ExpectServerResults = false;
    m_ExpectErrorCodes = false;
    m_ServerPackets = 0;
    m_Stats = UdpStatsAccumulator();
    emit ticketNeeded();
}

void SpeedTestClient::ticketFailed(const QString& message)
{
    if (m_Phase == Phase::WaitingTicket) {
        fail(message);
    }
}

void SpeedTestClient::ticketReady(const QString& ticket, quint16 port)
{
    if (m_Phase != Phase::WaitingTicket) {
        return;
    }
    m_Ticket = ticket;
    m_Port = port;
    m_Phase = Phase::Connecting;

    m_Tcp = new QTcpSocket(this);
    connect(m_Tcp, &QTcpSocket::connected, this, &SpeedTestClient::onConnected);
    connect(m_Tcp, &QTcpSocket::readyRead, this, &SpeedTestClient::onTcpReadyRead);
    connect(m_Tcp, &QTcpSocket::disconnected, this, &SpeedTestClient::onTcpLost);
    connect(m_Tcp, &QAbstractSocket::errorOccurred, this, &SpeedTestClient::onTcpLost);
    m_ConnectClock.start();
    restartTimeout();
    m_Tcp->connectToHost(m_Host, m_Port);
}

void SpeedTestClient::restartTimeout()
{
    m_Timeout.start(m_TimeoutMs);
}

void SpeedTestClient::onConnected()
{
    int rtt = int(m_ConnectClock.elapsed());
    m_RttMs = m_RttMs < 0 ? rtt : qMin(m_RttMs, rtt);

    QByteArray cookie = m_Ticket.toLatin1().left(36);
    cookie.append(36 - cookie.size() + 1, '\0');  // 36 characters + NUL
    m_Tcp->write(cookie);
    m_Phase = Phase::Control;
    restartTimeout();
}

void SpeedTestClient::onTcpLost()
{
    switch (m_Phase) {
    case Phase::Idle:
    case Phase::WaitingTicket:
        return;
    case Phase::Connecting:
        fail(tr("Apollo answered, but its speed test port %1 can't be reached. Check that the router forwards TCP and UDP %1 to the host.").arg(m_Port));
        return;
    case Phase::WaitingUdp:
        // The host gave up waiting for our UDP datagrams.
        fail(tr("TCP port %1 works, but no UDP gets through. Check that the router forwards UDP %1 to the host.").arg(m_Port));
        return;
    default:
        fail(tr("Lost the connection to the host during the speed test."));
        return;
    }
}

void SpeedTestClient::onTimeout()
{
    switch (m_Phase) {
    case Phase::Connecting:
        fail(tr("Apollo answered, but its speed test port %1 can't be reached. Check that the router forwards TCP and UDP %1 to the host.").arg(m_Port));
        break;
    case Phase::WaitingUdp:
        fail(tr("TCP port %1 works, but no UDP gets through. Check that the router forwards UDP %1 to the host.").arg(m_Port));
        break;
    case Phase::Control:
        fail(tr("The host's speed test stopped answering."));
        break;
    default:
        break;
    }
}

void SpeedTestClient::onTcpReadyRead()
{
    if (!m_Tcp) {
        return;
    }
    m_In.append(m_Tcp->readAll());
    if (m_Phase != Phase::Running) {
        restartTimeout();
    }

    for (;;) {
        if (m_ExpectErrorCodes) {
            if (m_In.size() < 8) {
                return;
            }
            fail(tr("The host refused the speed test settings."));
            return;
        }
        if (m_ExpectServerResults) {
            if (m_In.size() < 4) {
                return;
            }
            quint32 len = qFromBigEndian<quint32>(m_In.constData());
            if (len > quint32(MAX_JSON)) {
                fail(tr("The host's speed test sent an unreadable reply."));
                return;
            }
            if (m_In.size() < int(4 + len)) {
                return;
            }
            QJsonObject results = QJsonDocument::fromJson(m_In.mid(4, int(len))).object();
            QJsonArray streams = results.value("streams").toArray();
            if (!streams.isEmpty()) {
                m_ServerPackets = qint64(streams.first().toObject().value("packets").toDouble());
            }
            m_In.remove(0, int(4 + len));
            m_ExpectServerResults = false;
            continue;
        }
        if (m_In.isEmpty()) {
            return;
        }
        signed char state = static_cast<signed char>(m_In.at(0));
        m_In.remove(0, 1);
        handleState(state);
        if (m_Phase == Phase::Idle || m_Phase == Phase::WaitingTicket || !m_Tcp) {
            return;  // failed, finished or moved on to the next step
        }
    }
}

void SpeedTestClient::handleState(signed char state)
{
    switch (state) {
    case PARAM_EXCHANGE:
        writeJson(paramsJson());
        break;
    case CREATE_STREAMS:
        m_UdpPeer = m_Tcp->peerAddress();
        m_Udp = new QUdpSocket(this);
        m_Udp->bind(m_UdpPeer.protocol() == QAbstractSocket::IPv6Protocol ? QHostAddress::AnyIPv6 : QHostAddress::AnyIPv4, 0);
        m_Udp->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, 4 * 1024 * 1024);
        connect(m_Udp, &QUdpSocket::readyRead, this, &SpeedTestClient::onUdpReadyRead);
        m_Phase = Phase::WaitingUdp;
        sendUdpConnect();
        m_UdpRetry.start();
        restartTimeout();
        break;
    case TEST_START:
        break;
    case TEST_RUNNING: {
        // A sequence number far beyond what this step can send is not from this test.
        qint64 expected = qint64(m_Steps[m_StepIndex]) * 1000 * m_StepSeconds / (DATAGRAM_LEN * 8);
        m_Stats.setMaxSeq(quint32(expected * 2 + 1000));
        m_Phase = Phase::Running;
        m_Timeout.stop();
        m_StepTimer.start(m_StepSeconds * 1000);
        break;
    }
    case EXCHANGE_RESULTS:
        writeJson(resultsJson());
        m_ExpectServerResults = true;
        break;
    case DISPLAY_RESULTS:
        writeState(IPERF_DONE);
        finishStep();
        break;
    case ACCESS_DENIED:
        if (m_StepIndex > 0 && m_BusyRetries < 5) {
            // Most likely the host is still wrapping up our own previous step.
            m_BusyRetries++;
            closeSockets(false);
            m_Phase = Phase::Idle;
            QTimer::singleShot(1000, this, [this] {
                if (m_Running && m_Phase == Phase::Idle) {
                    requestTicket();
                }
            });
            break;
        }
        fail(tr("The host is busy with another speed test, or the test ticket expired. Try again in a minute."));
        break;
    case SERVER_ERROR:
        m_ExpectErrorCodes = true;
        break;
    case SERVER_TERMINATE:
        fail(tr("The host stopped the speed test."));
        break;
    default:
        break;  // states this client doesn't act on
    }
}

void SpeedTestClient::sendUdpConnect()
{
    if (!m_Udp || m_Phase != Phase::WaitingUdp) {
        m_UdpRetry.stop();
        return;
    }
    QByteArray msg(4, '\0');
    qToLittleEndian<quint32>(UDP_CONNECT_MSG, msg.data());
    m_Udp->writeDatagram(msg, m_UdpPeer, m_Port);
}

void SpeedTestClient::onUdpReadyRead()
{
    while (m_Udp && m_Udp->hasPendingDatagrams()) {
        QByteArray d(int(qMax<qint64>(m_Udp->pendingDatagramSize(), 0)), '\0');
        QHostAddress sender;
        quint16 senderPort = 0;
        qint64 n = m_Udp->readDatagram(d.data(), d.size(), &sender, &senderPort);
        if (n < 0 || senderPort != m_Port || !sender.isEqual(m_UdpPeer, QHostAddress::ConvertV4MappedToIPv4)) {
            continue;  // only the host's speed test port may feed this test
        }
        d.resize(int(n));
        qint64 arrival = nowUs();

        if (m_Phase == Phase::WaitingUdp) {
            if (isConnectReply(d)) {
                m_UdpRetry.stop();
                m_Phase = Phase::Control;
                restartTimeout();
            }
            continue;
        }
        if (d.size() >= 12) {
            const char* p = d.constData();
            m_Stats.addPacket(qFromBigEndian<quint32>(p + 8), qFromBigEndian<quint32>(p),
                              qFromBigEndian<quint32>(p + 4), arrival, d.size());
        }
    }
}

void SpeedTestClient::onStepElapsed()
{
    if (m_Phase != Phase::Running) {
        return;
    }
    m_Phase = Phase::Control;
    writeState(TEST_END);
    restartTimeout();
}

void SpeedTestClient::finishStep()
{
    // Datagrams still queued belong to this step.
    onUdpReadyRead();

    SpeedTestStep step;
    step.bitrateKbps = m_Steps[m_StepIndex];
    step.receivedKbps = double(m_Stats.bytesReceived()) * 8.0 / 1000.0 / m_StepSeconds;
    step.lossPercent = m_Stats.lossPercent(m_ServerPackets);
    step.jitterMs = m_Stats.jitterMs();
    m_Results.append(step);

    closeSockets(false);
    m_Phase = Phase::Idle;
    emit stepFinished(step.bitrateKbps, step.receivedKbps, step.lossPercent, step.jitterMs);

    if (!m_Running) {
        return;  // cancelled from a slot connected to stepFinished
    }
    m_StepIndex++;
    if (shouldStopAfter(step) || m_StepIndex >= m_Steps.size()) {
        setRunning(false);
        emit finished(m_RttMs, recommendedBitrateKbps(m_Results));
    }
    else {
        beginStep();
    }
}

void SpeedTestClient::fail(const QString& message)
{
    closeSockets(true);
    m_Phase = Phase::Idle;
    setRunning(false);
    emit failed(message);
}

void SpeedTestClient::closeSockets(bool notifyServer)
{
    m_Timeout.stop();
    m_StepTimer.stop();
    m_UdpRetry.stop();
    if (m_Tcp) {
        m_Tcp->disconnect(this);
        if (notifyServer && m_Tcp->state() == QAbstractSocket::ConnectedState) {
            signed char state = CLIENT_TERMINATE;
            m_Tcp->write(reinterpret_cast<const char*>(&state), 1);
            m_Tcp->flush();
        }
        m_Tcp->disconnectFromHost();
        m_Tcp->deleteLater();
        m_Tcp = nullptr;
    }
    if (m_Udp) {
        m_Udp->disconnect(this);
        m_Udp->close();
        m_Udp->deleteLater();
        m_Udp = nullptr;
    }
}

void SpeedTestClient::writeState(signed char state)
{
    if (m_Tcp) {
        m_Tcp->write(reinterpret_cast<const char*>(&state), 1);
    }
}

void SpeedTestClient::writeJson(const QByteArray& json)
{
    if (!m_Tcp) {
        return;
    }
    QByteArray len(4, '\0');
    qToBigEndian<quint32>(quint32(json.size()), len.data());
    m_Tcp->write(len);
    m_Tcp->write(json);
}

QByteArray SpeedTestClient::paramsJson() const
{
    QJsonObject params;
    params["udp"] = true;
    params["reverse"] = true;
    params["omit"] = 0;
    params["time"] = m_StepSeconds;
    params["parallel"] = 1;
    params["len"] = DATAGRAM_LEN;
    params["bandwidth"] = double(m_Steps[m_StepIndex]) * 1000.0;
    params["pacing_timer"] = 1000;
    params["client_version"] = "3.17";
    return QJsonDocument(params).toJson(QJsonDocument::Compact);
}

QByteArray SpeedTestClient::resultsJson() const
{
    qint64 lost = qMax<qint64>(0, qMax<qint64>(m_ServerPackets, 0) - m_Stats.packetsReceived());
    QJsonObject stream;
    stream["id"] = 1;
    stream["bytes"] = double(m_Stats.bytesReceived());
    stream["retransmits"] = -1;
    stream["jitter"] = m_Stats.jitterMs() / 1000.0;
    stream["errors"] = double(lost);
    stream["omitted_errors"] = 0;
    stream["packets"] = double(m_Stats.packetsReceived());
    stream["omitted_packets"] = 0;
    stream["start_time"] = 0;
    stream["end_time"] = m_StepSeconds;

    QJsonObject results;
    results["cpu_util_total"] = 0;
    results["cpu_util_user"] = 0;
    results["cpu_util_system"] = 0;
    results["sender_has_retransmits"] = -1;
    results["streams"] = QJsonArray {stream};
    return QJsonDocument(results).toJson(QJsonDocument::Compact);
}
