#pragma once

#include "grpc_client.hpp"

#include <QObject>
#include <QEvent>
#include <QGuiApplication>
#include <atomic>

class TouchNotifier : public QObject
{
    Q_OBJECT

public:
    explicit TouchNotifier(std::shared_ptr<Client> client, QGuiApplication *app,
            qint64 throttleMs = 2000, QObject *parent = nullptr);

    void start();
    void stop();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    std::shared_ptr<Client> m_client;

    void notifyBackendAsync();

    QGuiApplication *m_app = nullptr;
    qint64 m_throttleMs;
    qint64 m_lastSentMs = 0;
    std::atomic<bool> m_running{false};
};
