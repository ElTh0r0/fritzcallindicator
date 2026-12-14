// SPDX-FileCopyrightText: 2025 Thorsten Roth
// SPDX-FileCopyrightText: 2025 Agundur <info@agundur.de>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR
// LicenseRef-KDE-Accepted-GPL

#include "fritzsoap.h"

#include <QAuthenticator>
#include <QEventLoop>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include "settings.h"

const uint FritzSOAP::MAX_ATTEMPTS = 3;

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

FritzSOAP::FritzSOAP(QObject *pParent) : QObject(pParent) {}

FritzSOAP *FritzSOAP::instance() {
  static FritzSOAP _instance;
  return &_instance;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

QString FritzSOAP::sendRequest(const QString &service, const QString &action,
                               const QString &body, const QString &controlUrl) {
  const QUrl url = QUrl(
      QStringLiteral("http://") + Settings::instance()->getHostName() + ":" +
      QString::number(Settings::instance()->getTR064Port()) + controlUrl);

  QNetworkRequest request(url);

  // Called synchronously (see the nested QEventLoop below), some of it without
  // a timeout, an unreachable box (e.g. network not up yet at login) would hang
  // the whole call for the OS's TCP connect timeout (tens of seconds).
  request.setTransferTimeout(Settings::instance()->getRequestTimeout());

  // No preemptive Authorization header: FRITZ!Box's TR-064 endpoint expects
  // HTTP Digest, and setting the header manually would stop Qt from running
  // its own challenge-response negotiation (authenticationRequired below).
  request.setHeader(QNetworkRequest::ContentTypeHeader,
                    QStringLiteral("text/xml; charset=\"utf-8\""));

  request.setRawHeader("SOAPACTION",
                       "\"" + service.toUtf8() + "#" + action.toUtf8() + "\"");

  const QString envelope = QStringLiteral(
                               R"(<?xml version="1.0" encoding="utf-8"?>
<s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"
            s:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/">
  <s:Body>)") + body + QStringLiteral("</s:Body></s:Envelope>");

  QObject::connect(
      &m_nam, &QNetworkAccessManager::authenticationRequired, this,
      [](QNetworkReply * /*reply*/, QAuthenticator *authenticator) {
        authenticator->setUser(Settings::instance()->getFritzUser());
        authenticator->setPassword(Settings::instance()->getFritzPassword());
      });

  // Retry loop: At system startup the network may not be up yet
  // (Wifi/DHCP still negotiating). Retry a few times with increasing delay.
  for (uint attempt = 1; attempt <= MAX_ATTEMPTS; ++attempt) {
    QNetworkReply *reply = m_nam.post(request, envelope.toUtf8());

    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    if (reply->error() == QNetworkReply::NoError) {
      const QString result = QString::fromUtf8(reply->readAll());
      reply->deleteLater();
      return result;
    }

    // Only retry transient errors, not e.g. wrong credentials (401)
    const bool bRetryable =
        reply->error() == QNetworkReply::TimeoutError ||
        reply->error() == QNetworkReply::OperationCanceledError ||
        reply->error() == QNetworkReply::RemoteHostClosedError ||
        reply->error() == QNetworkReply::TemporaryNetworkFailureError ||
        reply->error() == QNetworkReply::NetworkSessionFailedError ||
        reply->error() == QNetworkReply::ConnectionRefusedError ||
        reply->error() == QNetworkReply::HostNotFoundError ||
        reply->error() == QNetworkReply::UnknownNetworkError;

    qWarning() << "SOAP request failed (attempt" << attempt << "/"
               << MAX_ATTEMPTS << "):" << reply->errorString();

    reply->deleteLater();

    if (!bRetryable || attempt == MAX_ATTEMPTS) {
      return {};
    }

    // Backoff: 2 s, 4 s, ... before the next attempt
    QEventLoop wait;
    QTimer::singleShot(2000 * attempt, &wait, &QEventLoop::quit);
    wait.exec();
  }

  return {};  // Not reached, keeps the compiler happy
}
