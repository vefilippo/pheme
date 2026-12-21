#include <QtTest>

#include "speedteststats.h"

class TestSpeedTest : public QObject
{
    Q_OBJECT

private:
    // Feed packets 1..count (skipping those in `missing`), sent every 1 ms and
    // arriving after `delayUs` (+ optional per-packet extra delay).
    static void feed(UdpStatsAccumulator& acc, quint32 count, const QSet<quint32>& missing = {},
                     std::function<qint64(quint32)> extraDelayUs = nullptr)
    {
        for (quint32 seq = 1; seq <= count; ++seq) {
            if (missing.contains(seq)) {
                continue;
            }
            qint64 sentUs = 1000000LL + seq * 1000LL;
            qint64 arrivalUs = sentUs + 20000 + (extraDelayUs ? extraDelayUs(seq) : 0);
            acc.addPacket(seq, quint32(sentUs / 1000000), quint32(sentUs % 1000000), arrivalUs, 1200);
        }
    }

private slots:
    void noLoss()
    {
        UdpStatsAccumulator acc;
        feed(acc, 100);
        QCOMPARE(acc.packetsReceived(), 100);
        QCOMPARE(acc.bytesReceived(), 120000);
        QCOMPARE(acc.lossPercent(100), 0.0);
    }

    void gapCountsAsLoss()
    {
        UdpStatsAccumulator acc;
        QSet<quint32> missing;
        for (quint32 s = 41; s <= 50; ++s) missing.insert(s);
        feed(acc, 100, missing);
        QCOMPARE(acc.lossPercent(100), 10.0);
    }

    void tailLossUsesSenderCount()
    {
        UdpStatsAccumulator acc;
        feed(acc, 90);
        QCOMPARE(acc.lossPercent(100), 10.0);
    }

    void senderCountBelowHighestSeqIsIgnored()
    {
        UdpStatsAccumulator acc;
        feed(acc, 100, {50});
        QCOMPARE(acc.lossPercent(0), 1.0);
    }

    void nothingReceivedIsTotalLoss()
    {
        UdpStatsAccumulator acc;
        QCOMPARE(acc.lossPercent(1000), 100.0);
        QCOMPARE(acc.lossPercent(0), 100.0);
    }

    void outOfOrderIsNotLoss()
    {
        UdpStatsAccumulator acc;
        for (quint32 seq : {1u, 3u, 2u, 4u}) {
            acc.addPacket(seq, 1, seq * 1000, 2000000 + seq * 1000, 1200);
        }
        QCOMPARE(acc.outOfOrder(), 1);
        QCOMPARE(acc.lossPercent(4), 0.0);
    }

    void duplicateIsCountedOnce()
    {
        UdpStatsAccumulator acc;
        for (quint32 seq : {1u, 2u, 2u, 3u}) {
            acc.addPacket(seq, 1, seq * 1000, 2000000 + seq * 1000, 1200);
        }
        QCOMPARE(acc.packetsReceived(), 3);
        QCOMPARE(acc.lossPercent(3), 0.0);
    }

    void constantDelayZeroJitter()
    {
        UdpStatsAccumulator acc;
        feed(acc, 200);
        QCOMPARE(acc.jitterMs(), 0.0);
    }

    void jitterGrowsWithVariableDelay()
    {
        UdpStatsAccumulator acc;
        feed(acc, 200, {}, [](quint32 seq) { return (seq % 2) ? 4000 : 0; });
        QVERIFY2(acc.jitterMs() > 1.0, qPrintable(QString::number(acc.jitterMs())));
    }

    void recommend()
    {
        QVector<SpeedTestStep> steps {{5000, 5000, 0.0, 1}, {10000, 9950, 0.5, 1}, {20000, 19000, 3.0, 2}};
        QCOMPARE(recommendedBitrateKbps(steps), 8000);
    }

    void recommendRoundsDownTo500()
    {
        QVector<SpeedTestStep> steps {{5000, 5000, 0.0, 1}, {13000, 13000, 1.0, 1}};
        QCOMPARE(recommendedBitrateKbps(steps), 10000);  // 0.8 * 13000 = 10400 -> 10000
    }

    void recommendNone()
    {
        QVector<SpeedTestStep> steps {{5000, 4000, 2.0, 1}};
        QCOMPARE(recommendedBitrateKbps(steps), 0);
        QCOMPARE(recommendedBitrateKbps({}), 0);
    }

    void stopRule()
    {
        QCOMPARE(shouldStopAfter({10000, 9500, 5.0, 1}), false);
        QCOMPARE(shouldStopAfter({10000, 9400, 5.1, 1}), true);
    }
};

QTEST_GUILESS_MAIN(TestSpeedTest)
#include "tst_speedtest.moc"
