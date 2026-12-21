#include <QtTest>

#include "speedteststats.h"
#include "speedtestclient.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QtEndian>
#include <QThread>

#include <atomic>
#include <thread>

namespace {
const QString kTicket = QStringLiteral("abcdefghijklmnopqrstuvwxyz0123456789");

// A scripted iperf3 server for one connection, run with blocking Qt calls on its own thread.
// Behaviours: "refuse" (ACCESS_DENIED after the cookie), "noUdpReply" (never answers the UDP
// connect), "noData" (full protocol but no datagrams; reports 1000 sent).
class FakeServer
{
public:
    explicit FakeServer(QString behaviour) : m_Behaviour(std::move(behaviour))
    {
        m_Thread = std::thread([this] { run(); });
        while (!m_Ready) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    ~FakeServer() { m_Stop = true; m_Thread.join(); }

    quint16 port() const { return m_Port; }
    bool sawCookie() const { return m_SawCookie; }
    bool sawClientEnd() const { return m_SawClientEnd; }  // byte 12 or disconnect after start

private:
    static bool readExactly(QTcpSocket& s, char* out, int n, int timeoutMs = 5000)
    {
        int got = 0;
        while (got < n) {
            if (s.bytesAvailable() == 0 && !s.waitForReadyRead(timeoutMs)) {
                return false;
            }
            got += int(s.read(out + got, n - got));
        }
        return true;
    }
    static void sendState(QTcpSocket& s, signed char st) { s.write(reinterpret_cast<char*>(&st), 1); s.waitForBytesWritten(1000); }
    static bool readJson(QTcpSocket& s)
    {
        quint32 lenBe;
        if (!readExactly(s, reinterpret_cast<char*>(&lenBe), 4)) return false;
        QByteArray json(int(qFromBigEndian(lenBe)), '\0');
        return readExactly(s, json.data(), json.size());
    }

    void run()
    {
        QTcpServer server;
        QUdpSocket udp;
        // TCP and UDP must share one port number, like iperf3: retry until both are free.
        for (;;) {
            server.listen(QHostAddress::LocalHost, 0);
            if (udp.bind(QHostAddress::LocalHost, server.serverPort())) {
                break;
            }
            server.close();
        }
        m_Port = server.serverPort();
        m_Ready = true;
        while (!m_Stop && !server.waitForNewConnection(100)) {}
        if (m_Stop) return;
        QTcpSocket* s = server.nextPendingConnection();
        char cookie[37];
        if (!readExactly(*s, cookie, 37)) return;
        m_SawCookie = QByteArray(cookie, 36) == kTicket.toLatin1();
        if (m_Behaviour == "refuse") { sendState(*s, -1); s->waitForDisconnected(1000); return; }
        sendState(*s, 9);
        if (!readJson(*s)) return;
        sendState(*s, 10);
        if (m_Behaviour == "noUdpReply") { s->waitForDisconnected(5000); return; }
        if (m_Behaviour == "noUdpReplyClose") { QThread::msleep(300); s->close(); return; }
        if (!udp.waitForReadyRead(5000)) return;
        QHostAddress from; quint16 fromPort;
        char msg[16];
        udp.readDatagram(msg, sizeof(msg), &from, &fromPort);
        quint32 reply = qToLittleEndian<quint32>(0x39383736);
        udp.writeDatagram(reinterpret_cast<char*>(&reply), 4, from, fromPort);
        sendState(*s, 1);
        sendState(*s, 2);
        if (m_Behaviour == "spoofed") {
            // Valid-looking test datagrams from another port than the server's.
            QUdpSocket spoofer;
            spoofer.bind(QHostAddress::LocalHost, 0);
            for (quint32 seq = 1; seq <= 200; ++seq) {
                QByteArray d(1200, '\0');
                qToBigEndian<quint32>(1, d.data());
                qToBigEndian<quint32>(0, d.data() + 4);
                qToBigEndian<quint32>(seq, d.data() + 8);
                spoofer.writeDatagram(d, from, fromPort);
            }
            spoofer.waitForBytesWritten(1000);
        }
        signed char st = 0;
        if (!readExactly(*s, reinterpret_cast<char*>(&st), 1, 10000)) { m_SawClientEnd = true; return; }
        if (st != 4) { m_SawClientEnd = true; return; }
        sendState(*s, 13);
        if (!readJson(*s)) return;
        QByteArray results = R"({"cpu_util_total":0,"cpu_util_user":0,"cpu_util_system":0,"sender_has_retransmits":-1,"streams":[{"id":1,"bytes":1200000,"retransmits":-1,"jitter":0,"errors":0,"packets":1000,"start_time":0,"end_time":1}]})";
        quint32 lenBe = qToBigEndian<quint32>(quint32(results.size()));
        s->write(reinterpret_cast<char*>(&lenBe), 4);
        s->write(results);
        sendState(*s, 14);
        readExactly(*s, reinterpret_cast<char*>(&st), 1, 2000);
    }

    QString m_Behaviour;
    std::thread m_Thread;
    std::atomic<bool> m_Ready {false}, m_Stop {false}, m_SawCookie {false}, m_SawClientEnd {false};
    std::atomic<quint16> m_Port {0};
};

QString iperf3Path()
{
    QString env = qEnvironmentVariable("IPERF3");
    return env.isEmpty() ? QStringLiteral("C:/Tools/iperf3/iperf3.exe") : env;
}

// Answers every ticket request with kTicket and the given port.
void autoTicket(SpeedTestClient& client, quint16 port)
{
    QObject::connect(&client, &SpeedTestClient::ticketNeeded, &client, [&client, port] {
        client.ticketReady(kTicket, port);
    });
}
}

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

    void realIperfServer()
    {
        if (!QFile::exists(iperf3Path())) {
            QSKIP("iperf3 not found");
        }
        QProcess server;
        server.start(iperf3Path(), {"-s", "-p", "5299"});
        QVERIFY(server.waitForStarted());
        QTest::qWait(500);

        SpeedTestClient client;
        client.setSteps({5000, 10000});
        client.setStepSeconds(2);
        autoTicket(client, 5299);
        QSignalSpy steps(&client, &SpeedTestClient::stepFinished);
        QSignalSpy finished(&client, &SpeedTestClient::finished);
        QSignalSpy failed(&client, &SpeedTestClient::failed);
        client.start("127.0.0.1");
        QVERIFY(finished.wait(20000) || !failed.isEmpty());
        server.kill();
        server.waitForFinished();

        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        QCOMPARE(steps.size(), 2);
        for (int i = 0; i < 2; ++i) {
            int target = steps[i][0].toInt();
            double received = steps[i][1].toDouble();
            double loss = steps[i][2].toDouble();
            QVERIFY2(loss < 1.0, qPrintable(QString::number(loss)));
            QVERIFY2(qAbs(received - target) < target * 0.15, qPrintable(QString("%1 vs %2").arg(received).arg(target)));
        }
        QVERIFY(finished.first()[0].toInt() >= 0);
        QCOMPARE(finished.first()[1].toInt(), 8000);
        QVERIFY(!client.isRunning());
    }

    // Opt-in: against Apollo's built-in server (see SpeedTestInterop.DISABLED_Serve in Apollo).
    void apolloServer()
    {
        quint16 port = quint16(qEnvironmentVariableIntValue("PHEME_APOLLO_SPEEDTEST_PORT"));
        if (port == 0) {
            QSKIP("set PHEME_APOLLO_SPEEDTEST_PORT to run against Apollo");
        }
        SpeedTestClient client;
        client.setSteps({5000, 20000, 80000});
        client.setStepSeconds(2);
        autoTicket(client, port);
        QSignalSpy steps(&client, &SpeedTestClient::stepFinished);
        QSignalSpy finished(&client, &SpeedTestClient::finished);
        QSignalSpy failed(&client, &SpeedTestClient::failed);
        client.start("127.0.0.1");
        QVERIFY(finished.wait(30000) || !failed.isEmpty());
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        QCOMPARE(steps.size(), 3);
        for (const auto& step : steps) {
            int target = step[0].toInt();
            QVERIFY2(step[2].toDouble() < 1.0, qPrintable(QString("loss %1 at %2").arg(step[2].toDouble()).arg(target)));
            QVERIFY2(qAbs(step[1].toDouble() - target) < target * 0.15, qPrintable(QString("%1 vs %2").arg(step[1].toDouble()).arg(target)));
        }
        QCOMPARE(finished.first()[1].toInt(), 64000);
    }

    void refusedSaysBusy()
    {
        FakeServer server("refuse");
        SpeedTestClient client;
        autoTicket(client, server.port());
        QSignalSpy failed(&client, &SpeedTestClient::failed);
        client.start("127.0.0.1");
        QVERIFY(failed.wait(5000));
        QVERIFY2(failed.first().first().toString().contains("busy"), qPrintable(failed.first().first().toString()));
        QVERIFY(server.sawCookie());
        QVERIFY(!client.isRunning());
    }

    void udpReplyTimeout()
    {
        FakeServer server("noUdpReply");
        SpeedTestClient client;
        client.setTimeoutMs(1500);
        autoTicket(client, server.port());
        QSignalSpy failed(&client, &SpeedTestClient::failed);
        client.start("127.0.0.1");
        QVERIFY(failed.wait(4000));
        QVERIFY2(failed.first().first().toString().contains("UDP"), qPrintable(failed.first().first().toString()));
    }

    void noDataIsTotalLoss()
    {
        FakeServer server("noData");
        SpeedTestClient client;
        client.setSteps({5000, 10000});
        client.setStepSeconds(1);
        autoTicket(client, server.port());
        QSignalSpy steps(&client, &SpeedTestClient::stepFinished);
        QSignalSpy finished(&client, &SpeedTestClient::finished);
        QSignalSpy failed(&client, &SpeedTestClient::failed);
        client.start("127.0.0.1");
        QVERIFY(finished.wait(8000));
        QVERIFY(failed.isEmpty());
        QCOMPARE(steps.size(), 1);  // stopped after the first step
        QCOMPARE(steps.first()[2].toDouble(), 100.0);
        QCOMPARE(finished.first()[1].toInt(), 0);
    }

    void cancelMidStep()
    {
        FakeServer server("noData");
        SpeedTestClient client;
        client.setStepSeconds(3);
        autoTicket(client, server.port());
        QSignalSpy finished(&client, &SpeedTestClient::finished);
        QSignalSpy failed(&client, &SpeedTestClient::failed);
        client.start("127.0.0.1");
        QTest::qWait(1000);
        QVERIFY(client.isRunning());
        client.cancel();
        QVERIFY(!client.isRunning());
        QTest::qWait(500);
        QVERIFY(finished.isEmpty());
        QVERIFY(failed.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(server.sawClientEnd(), 3000);
    }

    void ticketFailureIsReported()
    {
        SpeedTestClient client;
        QObject::connect(&client, &SpeedTestClient::ticketNeeded, &client, [&client] {
            client.ticketFailed("This device isn't allowed to run a speed test on this host.");
        });
        QSignalSpy failed(&client, &SpeedTestClient::failed);
        client.start("127.0.0.1");
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 1000);
        QVERIFY(failed.first().first().toString().contains("allowed"));
        QVERIFY(!client.isRunning());
    }

    void udpBlockedWhileServerCloses()
    {
        FakeServer server("noUdpReplyClose");
        SpeedTestClient client;
        autoTicket(client, server.port());
        QSignalSpy failed(&client, &SpeedTestClient::failed);
        client.start("127.0.0.1");
        QVERIFY(failed.wait(4000));
        QVERIFY2(failed.first().first().toString().contains("UDP"), qPrintable(failed.first().first().toString()));
    }

    void foreignDatagramsAreIgnored()
    {
        FakeServer server("spoofed");
        SpeedTestClient client;
        client.setSteps({5000});
        client.setStepSeconds(1);
        autoTicket(client, server.port());
        QSignalSpy steps(&client, &SpeedTestClient::stepFinished);
        QSignalSpy finished(&client, &SpeedTestClient::finished);
        client.start("127.0.0.1");
        QVERIFY(finished.wait(8000));
        QCOMPARE(steps.size(), 1);
        QCOMPARE(steps.first()[2].toDouble(), 100.0);  // the spoofed packets didn't count
    }

    void sequenceBeyondLimitIsIgnored()
    {
        UdpStatsAccumulator acc;
        acc.setMaxSeq(100);
        feed(acc, 100);
        acc.addPacket(4000000000u, 1, 0, 3000000, 1200);
        acc.addPacket(0, 1, 0, 3000000, 1200);
        QCOMPARE(acc.packetsReceived(), 100);
        QCOMPARE(acc.lossPercent(100), 0.0);
    }

    void stopRule()
    {
        QCOMPARE(shouldStopAfter({10000, 9500, 5.0, 1}), false);
        QCOMPARE(shouldStopAfter({10000, 9400, 5.1, 1}), true);
    }
};

QTEST_GUILESS_MAIN(TestSpeedTest)
#include "tst_speedtest.moc"
