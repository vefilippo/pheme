#pragma once

#include <QSet>
#include <QVector>
#include <QtGlobal>

// Receiver-side accounting for one iperf3 UDP test, computed the way iperf3 does.
class UdpStatsAccumulator
{
public:
    // seq: the iperf3 packet counter (from 1); sentSec/sentUsec: the sender's timestamp
    // from the packet header; arrivalUsec: local arrival time in microseconds.
    void addPacket(quint32 seq, quint32 sentSec, quint32 sentUsec, qint64 arrivalUsec, int bytes);

    // Ignore sequence numbers above this (0: no limit) and the invalid 0.
    void setMaxSeq(quint32 maxSeq) { m_MaxSeq = maxSeq; }

    qint64 packetsReceived() const { return m_Received; }
    qint64 bytesReceived() const { return m_Bytes; }
    qint64 outOfOrder() const { return m_OutOfOrder; }
    double jitterMs() const { return m_JitterUs / 1000.0; }

    // Lost packets in percent of what was sent. senderPackets is the sender's own count
    // (from its results), so packets lost at the end of the test count too; when it is
    // lower than the highest sequence seen, the highest sequence is used instead.
    double lossPercent(qint64 senderPackets) const;

private:
    qint64 m_Received = 0;
    qint64 m_Bytes = 0;
    qint64 m_OutOfOrder = 0;
    quint32 m_HighestSeq = 0;
    quint32 m_MaxSeq = 0;
    QSet<quint32> m_Seen;
    bool m_HaveTransit = false;
    qint64 m_PrevTransitUs = 0;
    double m_JitterUs = 0;
};

struct SpeedTestStep
{
    int bitrateKbps;
    double receivedKbps;
    double lossPercent;
    double jitterMs;
};

// 0.8 x the highest step that lost at most 1%, rounded down to 500 kbps; 0 if none.
int recommendedBitrateKbps(const QVector<SpeedTestStep>& steps);

// The test stops after a step that lost more than 5%.
bool shouldStopAfter(const SpeedTestStep& step);
