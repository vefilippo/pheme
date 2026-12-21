#include "speedteststats.h"

#include <cmath>

void UdpStatsAccumulator::addPacket(quint32 seq, quint32 sentSec, quint32 sentUsec, qint64 arrivalUsec, int bytes)
{
    if (seq == 0 || (m_MaxSeq != 0 && seq > m_MaxSeq) || m_Seen.contains(seq)) {
        return;
    }
    m_Seen.insert(seq);
    m_Received++;
    m_Bytes += bytes;

    if (seq < m_HighestSeq) {
        m_OutOfOrder++;
    }
    else {
        m_HighestSeq = seq;
    }

    // RFC 1889 interarrival jitter, as iperf3 computes it.
    qint64 transitUs = arrivalUsec - (qint64(sentSec) * 1000000 + sentUsec);
    if (m_HaveTransit) {
        double d = std::abs(double(transitUs - m_PrevTransitUs));
        m_JitterUs += (d - m_JitterUs) / 16.0;
    }
    m_PrevTransitUs = transitUs;
    m_HaveTransit = true;
}

double UdpStatsAccumulator::lossPercent(qint64 senderPackets) const
{
    qint64 sent = qMax(senderPackets, qint64(m_HighestSeq));
    if (sent <= 0) {
        return 100.0;
    }
    qint64 lost = qMax<qint64>(0, sent - m_Received);
    return 100.0 * double(lost) / double(sent);
}

int recommendedBitrateKbps(const QVector<SpeedTestStep>& steps)
{
    int best = 0;
    for (const SpeedTestStep& step : steps) {
        if (step.lossPercent <= 1.0 && step.bitrateKbps > best) {
            best = step.bitrateKbps;
        }
    }
    int recommended = int(best * 0.8);
    return recommended - recommended % 500;
}

bool shouldStopAfter(const SpeedTestStep& step)
{
    return step.lossPercent > 5.0;
}
