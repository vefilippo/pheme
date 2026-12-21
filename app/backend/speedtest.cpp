#include "speedtest.h"

#include "nvcomputer.h"
#include "nvhttp.h"
#include "../gui/computermodel.h"

#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>

SpeedTest::SpeedTest(QObject* parent)
    : QObject(parent)
{
    connect(&m_Client, &SpeedTestClient::ticketNeeded, this, &SpeedTest::fetchTicket);
    connect(&m_Client, &SpeedTestClient::stepStarted, this, &SpeedTest::stepStarted);
    connect(&m_Client, &SpeedTestClient::stepFinished, this, &SpeedTest::stepFinished);
    connect(&m_Client, &SpeedTestClient::finished, this, &SpeedTest::finished);
    connect(&m_Client, &SpeedTestClient::failed, this, &SpeedTest::failed);
    connect(&m_Client, &SpeedTestClient::runningChanged, this, &SpeedTest::runningChanged);
}

SpeedTest::~SpeedTest()
{
    m_Client.cancel();
}

void SpeedTest::start(QObject* computerModel, int computerIndex)
{
    auto model = qobject_cast<ComputerModel*>(computerModel);
    NvComputer* computer = model ? model->computerAt(computerIndex) : nullptr;
    if (computer == nullptr || m_Client.isRunning()) {
        return;
    }

    QString host;
    {
        QReadLocker lock(&computer->lock);
        host = computer->activeAddress.address();
    }
    if (host.isEmpty()) {
        emit failed(tr("This host isn't reachable right now."));
        return;
    }

    m_Computer = computer;
    m_Generation++;
    m_Client.start(host);
}

void SpeedTest::cancel()
{
    m_Generation++;
    m_Client.cancel();
}

void SpeedTest::fetchTicket()
{
    QPointer<SpeedTest> self(this);
    NvComputer* computer = m_Computer;
    int generation = m_Generation;

    QThreadPool::globalInstance()->start([self, computer, generation]() {
        SpeedTestTicket ticket;
        QString error;
        try {
            NvHTTP http(computer);
            ticket = http.requestSpeedTestTicket();
        }
        catch (const QtNetworkReplyException& e) {
            switch (e.getError()) {
            case QNetworkReply::AuthenticationRequiredError:
                error = SpeedTest::tr("This device isn't allowed to run a speed test on this host. In Apollo's web page, give it the View permission.");
                break;
            case QNetworkReply::ContentNotFoundError:
                error = SpeedTest::tr("This host doesn't offer speed tests. Update Apollo on it, or turn on Speed test in Apollo's Network settings.");
                break;
            default:
                error = SpeedTest::tr("Couldn't get a speed test ticket from the host: %1").arg(QString::fromUtf8(e.getErrorText()));
                break;
            }
        }
        catch (const GfeHttpResponseException& e) {
            error = SpeedTest::tr("Couldn't get a speed test ticket from the host: %1").arg(e.toQString());
        }

        // Back to the GUI thread; the SpeedTest may be gone by then.
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, generation, ticket, error]() {
            if (!self || generation != self->m_Generation) {
                return;
            }
            if (error.isEmpty()) {
                self->m_Client.ticketReady(ticket.ticket, ticket.port);
            }
            else {
                self->m_Client.ticketFailed(error);
            }
        }, Qt::QueuedConnection);
    });
}
