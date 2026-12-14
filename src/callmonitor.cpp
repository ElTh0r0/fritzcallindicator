// SPDX-FileCopyrightText: 2024-2025 Thorsten Roth
// SPDX-FileCopyrightText: 2020 Peter Most
// SPDX-License-Identifier: GPL-3.0-or-later

#include "callmonitor.h"

#include <QTimer>

CallMonitor::CallMonitor(QObject *pParent) noexcept : QObject(pParent) {
  qDebug() << Q_FUNC_INFO;
  m_pSocket = new QTcpSocket(this);
  connect(m_pSocket, &QTcpSocket::disconnected, this, [this] {
    // Delay reconnect
    QTimer::singleShot(m_nRetryInterval * 1000, this, [this] {
      if (!m_sHostName.isEmpty() &&
          m_pSocket->state() == QTcpSocket::SocketState::UnconnectedState) {
        reconnect();
      }
    });
  });
  connect(m_pSocket, &QTcpSocket::errorOccurred, this, &CallMonitor::onError);
  connect(m_pSocket, &QTcpSocket::stateChanged, this,
          &CallMonitor::stateChanged);
  connect(m_pSocket, &QTcpSocket::readyRead, this, &CallMonitor::onReadyRead);
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void CallMonitor::connectTo(const QString &sHostName, uint nPortNumber,
                            uint nRetryInterval) noexcept {
  qDebug() << Q_FUNC_INFO;
  m_nRetryInterval = nRetryInterval;
  if (sHostName != m_sHostName || nPortNumber != m_nPortNumber) {
    disconnectFrom();

    m_sHostName = sHostName;
    m_nPortNumber = nPortNumber;

    m_pSocket->connectToHost(m_sHostName, m_nPortNumber);
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void CallMonitor::disconnectFrom() noexcept {
  qDebug() << Q_FUNC_INFO;
  if (m_pSocket->state() != QTcpSocket::SocketState::ConnectedState)
    m_pSocket->abort();
  m_pSocket->disconnectFromHost();
  m_sHostName.clear();
  m_nPortNumber = 0;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void CallMonitor::reconnect() {
  qDebug() << Q_FUNC_INFO;
  m_pSocket->connectToHost(m_sHostName, m_nPortNumber);
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

inline bool isRetryableError(QTcpSocket::SocketError socketError) {
  return socketError == QTcpSocket::SocketError::ConnectionRefusedError ||
         socketError == QTcpSocket::SocketError::RemoteHostClosedError ||
         socketError == QTcpSocket::SocketError::HostNotFoundError ||
         socketError == QTcpSocket::SocketError::SocketTimeoutError ||
         socketError == QTcpSocket::SocketError::NetworkError;
  ;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void CallMonitor::onError(QAbstractSocket::SocketError socketError) {
  if (isRetryableError(socketError)) {
    emit errorOccured(
        socketError,
        m_pSocket->errorString() +
            tr(" (Retry in %1 seconds ...)").arg(m_nRetryInterval));
    QTimer::singleShot(m_nRetryInterval * 1000, this, [this] {
      if (m_pSocket->state() == QTcpSocket::SocketState::UnconnectedState)
        reconnect();
    });
  } else {
    emit errorOccured(socketError, m_pSocket->errorString());
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void CallMonitor::parseAndSignal(const QString &sLine) {
  QStringList parts = sLine.split(';');
  // QString dateTime = parts[0];
  QString command = parts[1];
  unsigned connectionId = parts[2].toUInt();

  if (command == QStringLiteral("RING")) {
    QString caller = parts[3];
    QString callee = parts[4];
    qDebug() << "Received string:" << sLine;
    emit incomingCall(connectionId, caller, callee);
  } else if (command == QStringLiteral("CALL")) {
    // QString extension = parts[3];
    QString caller = parts[4];
    QString callee = parts[5];
    emit outgoingCall(connectionId, caller, callee);
  } else if (command == QStringLiteral("CONNECT") ||
             command == QStringLiteral("DISCONNECT")) {
    // Features not used by FritzCallIndicator
  } else {
    emit errorOccured(QTcpSocket::SocketError::UnknownSocketError,
                      tr("Unknown command '%1'!").arg(sLine));
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void CallMonitor::onReadyRead() {
  qint64 length;
  char buffer[100];

  if ((length = m_pSocket->readLine(buffer, sizeof(buffer))) != -1) {
    QString line =
        QString::fromLatin1(buffer, static_cast<int>(length)).remove('\n');
    parseAndSignal(line);
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void CallMonitor::checkConnection() {
  qDebug() << Q_FUNC_INFO;

  auto *pProbe = new QTcpSocket(this);
  connect(pProbe, &QTcpSocket::connected, this, [this, pProbe] {
    pProbe->abort();
    pProbe->deleteLater();
    emit connectionChecked(true);
  });
  connect(pProbe, &QTcpSocket::errorOccurred, this, [this, pProbe] {
    pProbe->deleteLater();
    emit connectionChecked(false);
    // Kill existing but maybe broken connection and reconnect
    m_pSocket->abort();
    QTimer::singleShot(0, this, [this] { reconnect(); });
  });

  pProbe->connectToHost(m_sHostName, m_nPortNumber);
  QTimer::singleShot(3000, pProbe, [pProbe] { pProbe->abort(); });  // Timeout
}