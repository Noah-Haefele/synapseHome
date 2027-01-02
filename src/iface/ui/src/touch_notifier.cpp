#include "touch_notifier.hpp"
#include "grpc_client.hpp"

#include <QDateTime>
#include <QDebug>
#include <thread>

TouchNotifier::TouchNotifier(std::shared_ptr<Client> client, QGuiApplication *app,
        qint64 throttleMs, QObject *parent)
    : QObject(parent)
    , m_client(std::move(client))
    , m_app(app)
    , m_throttleMs(throttleMs)
{
}

void TouchNotifier::start()
{
    if (m_running.exchange(true)) {
        return; // already running
    }
    m_app->installEventFilter(this);
}

void TouchNotifier::stop()
{
    if (!m_running.exchange(false)) {
        return;
    }
    m_app->removeEventFilter(this);
}

bool TouchNotifier::eventFilter(QObject *watched, QEvent *event)
{
    if (m_running.load()) {
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
        case QEvent::KeyPress: {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            const bool click = event->type() == QEvent::TouchBegin
                || event->type() == QEvent::MouseButtonPress;
            if (click || now - m_lastSentMs >= m_throttleMs) {
                m_lastSentMs = now;
                if (notifyBackend()) {
                    return true;
                }
            }
            break;
        }
        default:
            break;
        }
    }

    return QObject::eventFilter(watched, event);
}

bool TouchNotifier::notifyBackend()
{
    return m_client->displayClicked();
}
