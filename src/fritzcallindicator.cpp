// SPDX-FileCopyrightText: 2024-2026 Thorsten Roth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fritzcallindicator.h"

#include <QAction>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QLibraryInfo>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkReply>
#include <QTimer>
#include <QXmlStreamReader>

#include "fritzsoap.h"

FritzCallIndicator::FritzCallIndicator(const QDir &sharePath)
    : m_sSharePath(sharePath.absolutePath()),
      m_pSettings(Settings::instance()) {
  qDebug() << Q_FUNC_INFO;
  m_pNumberResolver = new NumberResolver(m_sSharePath, this);
  m_pSettingsDialog =
      new SettingsDialog(m_pNumberResolver->getAvailableResolvers());
  this->loadTranslation(m_pSettings->getLanguage());

  this->createActions();
  this->createTrayIcon();
  m_pTrayIcon->show();

  connect(m_pSettingsDialog, &SettingsDialog::changedPhonebooks,
          m_pNumberResolver, &NumberResolver::readPhonebooks);
  connect(m_pSettingsDialog, &SettingsDialog::changedCallHistoryFilter, this,
          [this]() { m_sListCallHistory = this->getCallHistory(); });

  m_pCallMonitor = new CallMonitor(this);
  connect(m_pCallMonitor, &CallMonitor::errorOccured, this,
          &FritzCallIndicator::onErrorOccured);
  connect(m_pCallMonitor, &CallMonitor::stateChanged, this,
          &FritzCallIndicator::onStateChanged);
  connect(m_pCallMonitor, &CallMonitor::incomingCall, this,
          &FritzCallIndicator::onIncomingCall);
  connect(m_pCallMonitor, &CallMonitor::outgoingCall, this,
          &FritzCallIndicator::onOutgoingCall);
  connect(m_pCallMonitor, &CallMonitor::connectionChecked, this,
          &FritzCallIndicator::onConnectionChecked);
  connect(m_pSettingsDialog, &SettingsDialog::changedConnectionSettings,
          m_pCallMonitor, &CallMonitor::connectTo);

  // Delay connection to allow the network to initialize
  QTimer::singleShot(5000, this, [this]() {
    m_pCallMonitor->connectTo(m_pSettings->getHostName(),
                              m_pSettings->getCallMonitorPort(),
                              m_pSettings->getRetryInterval());
  });

#ifdef FRITZ_USE_NOTIFICATION_SOUND
  m_pNotificationSound = new QMediaPlayer;
  m_pNotificationAudioOutput = new QAudioOutput;
  m_pNotificationSound->setAudioOutput(m_pNotificationAudioOutput);
  m_pNotificationAudioOutput->setVolume(100);
#endif

  // 03.11.16 13:17:08;RING;0;03023125222;06990009111;SIP0;
  // m_pCallMonitor->parseAndSignal(
  //    "03.11.16 13:17:08;RING;0;03023125222;06990009111;SIP0;");
  // Number suppressed: 03.11.16 13:17:08;RING;0;;06990009111;SIP0;
  // m_pCallMonitor->parseAndSignal("03.11.16
  // 13:17:08;RING;0;;06990009111;SIP0;");
  // Outgoing
  /*
  QTimer::singleShot(7000, this, [this]() {
    m_pCallMonitor->parseAndSignal(
        "21.11.26 14:32:10;CALL;0;SIP0;03023125222;SIP1");
  });
  */
}

FritzCallIndicator::~FritzCallIndicator() {
  m_pCallMonitor->disconnectFrom();
  delete m_pSettingsDialog;
  m_pSettingsDialog = nullptr;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::createActions() {
  QIcon::setThemeName(m_pSettings->getIconTheme());
  m_pShowCallHistory =
      new QAction(QIcon::fromTheme(QStringLiteral("view-history")),
                  tr("Call history"), this);
  connect(m_pShowCallHistory, &QAction::triggered, this,
          &FritzCallIndicator::showCallHistory);

  m_pCheckConnection =
      new QAction(QIcon::fromTheme(QStringLiteral("network-connect")),
                  tr("Test connection"), this);
  connect(m_pCheckConnection, &QAction::triggered, this,
          [this] { m_pCallMonitor->checkConnection(); });

  m_pShowSettingsDialog = new QAction(
      QIcon::fromTheme(QStringLiteral("configure")), tr("Settings"), this);
  connect(m_pShowSettingsDialog, &QAction::triggered, m_pSettingsDialog,
          &QDialog::showNormal);

  m_pShowInfoBox = new QAction(QIcon::fromTheme(QStringLiteral("help-about")),
                               tr("About"), this);
  connect(m_pShowInfoBox, &QAction::triggered, this,
          &FritzCallIndicator::showInfoBox);

  m_pQuit = new QAction(QIcon::fromTheme(QStringLiteral("application-exit")),
                        tr("Quit"), this);
  connect(m_pQuit, &QAction::triggered, this, &QCoreApplication::quit);
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::createTrayIcon() {
  qDebug() << Q_FUNC_INFO;
  m_pTrayIconMenu = new QMenu();
  m_pTrayIconMenu->addAction(m_pShowCallHistory);
  m_pTrayIconMenu->addAction(m_pCheckConnection);
  m_pTrayIconMenu->addAction(m_pShowSettingsDialog);
  m_pTrayIconMenu->addAction(m_pShowInfoBox);
  m_pTrayIconMenu->addSeparator();
  m_pTrayIconMenu->addAction(m_pQuit);

  m_pTrayIcon = new QSystemTrayIcon(this);
  m_pTrayIcon->setToolTip(APP_NAME);
  m_pTrayIcon->setContextMenu(m_pTrayIconMenu);  // Right click on tray

  QString sTray(QStringLiteral(":/icons/tray/call-start_22_dark.png"));
  if (QStringLiteral("light") == m_pSettings->getIconTheme()) {
    sTray = sTray.replace(QStringLiteral("dark"), QStringLiteral("light"));
  }
#if defined(Q_OS_WIN)
  sTray = sTray.replace(QStringLiteral("22"), QStringLiteral("16"));
#endif
  m_pTrayIcon->setIcon(QIcon(sTray));

  connect(m_pTrayIcon, &QSystemTrayIcon::activated, this,
          &FritzCallIndicator::onTrayIconActivated);
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::onTrayIconActivated(
    QSystemTrayIcon::ActivationReason reason) {
  // Filter any action apart trigger (single mouse click)
  // Single mouse click will open the call history
  if (reason != QSystemTrayIcon::Trigger) {
    return;
  }
  m_pShowCallHistory->trigger();
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::showMessage(const QString &sTitle,
                                     const QString &sMessage, uint nTimeout,
                                     const QSystemTrayIcon::MessageIcon icon) {
  if (0 == nTimeout) {
    nTimeout = m_pSettings->getPopupTimeout();
  }
  m_pTrayIcon->showMessage(sTitle, sMessage, icon, nTimeout * 1000);
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::onErrorOccured(QTcpSocket::SocketError,
                                        const QString &errorMessage) {
  this->showMessage(QStringLiteral(APP_NAME),
                    tr("Connecting to '%1:%2' failed, because: '%3'")
                        .arg(m_pSettings->getHostName())
                        .arg(m_pSettings->getCallMonitorPort())
                        .arg(errorMessage),
                    m_pSettings->getPopupTimeout(), QSystemTrayIcon::Warning);
  /*
  QMessageBox::critical(nullptr, QString::fromLatin1(APP_NAME),
                        tr("Connecting to '%1:%2' failed, because: '%3'")
                            .arg(m_pSettings->getHostName())
                            .arg(m_pSettings->getCallMonitorPort())
                            .arg(errorMessage));
  */
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::onStateChanged(QTcpSocket::SocketState state) {
  if (state == QTcpSocket::SocketState::ConnectedState) {
    qDebug() << "Connected to" << m_pSettings->getHostName()
             << "- Port:" << m_pSettings->getCallMonitorPort();

    // Read call history and phone books after connection was re-/established
    m_pNumberResolver->readPhonebooks();  // Initialize contacts before history!
    m_sListCallHistory = this->getCallHistory();

    /*
    this->showMessage(QStringLiteral(APP_NAME),
                      tr("Connected to '%1:%2'")
                          .arg(m_pSettings->getHostName())
                          .arg(m_pSettings->getPortNumber()),
                      3);
    */
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::onIncomingCall(unsigned /* connectionId */,
                                        const QString &sCaller,
                                        const QString &sCallee) {
#ifdef FRITZ_USE_ONLINE_RESOLVERS
  QString sResolvedCaller =
      m_pNumberResolver
          ->resolveNumber(sCaller.trimmed(),
                          m_pSettings->getEnabledOnlineResolvers())
          .trimmed();
#else
  QString sResolvedCaller =
      m_pNumberResolver->resolveNumber(sCaller.trimmed(), QStringList())
          .trimmed();
#endif

  // Skip ignored callers
  for (const QString &sIgnore : m_pSettings->getIgnoredCallers()) {
    const QString sIgnoredCaller = sIgnore.trimmed();
    if (!sIgnoredCaller.isEmpty() &&
        sResolvedCaller.startsWith(sIgnoredCaller, Qt::CaseInsensitive)) {
      return;
    }
  }

  QString sResolvedCallee = m_pSettings->resolveOwnNumber(sCallee.trimmed());
  QString sTitle(tr("Incoming call"));
  if (!sResolvedCallee.isEmpty()) {
    sTitle = tr("Incoming call to '%1'").arg(sResolvedCallee);
  }

  // TODO: Configurable date format
  m_sListCallHistory.push_front(
      "1|" + QDateTime::currentDateTime().toString("dd.MM.yy|hh:mm|") +
      sResolvedCaller);
  // Limit the number of recent calls
  if (m_sListCallHistory.count() > m_pSettings->getMaxEntriesCallHistory()) {
    m_sListCallHistory =
        m_sListCallHistory.mid(0, m_pSettings->getMaxEntriesCallHistory());
  }

#ifdef FRITZ_USE_NOTIFICATION_SOUND
  QString sSound(m_pSettings->getNotificationSound());
  if (!sSound.isEmpty()) {
    m_pNotificationSound->setSource(QUrl::fromLocalFile(sSound));
    m_pNotificationSound->play();
  }
#endif
  this->showMessage(sTitle, tr("Caller: '%1'").arg(sResolvedCaller));
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::onOutgoingCall(unsigned /* connectionId */,
                                        const QString &sCaller,
                                        const QString &sCallee) {
  Q_UNUSED(sCallee)
  if (m_pSettings->getShowOutgoingCallsInHistory()) {
#ifdef FRITZ_USE_ONLINE_RESOLVERS
    QString sResolvedCaller =
        m_pNumberResolver
            ->resolveNumber(sCaller.trimmed(),
                            m_pSettings->getEnabledOnlineResolvers())
            .trimmed();
#else
    QString sResolvedCaller =
        m_pNumberResolver->resolveNumber(sCaller.trimmed(), QStringList())
            .trimmed();
#endif

    /*
    this->showMessage(
        tr("Outgoing call"),
        tr("Caller: '%1', Callee: '%2'.").arg(sResolvedCaller, sCallee));
    */

    // TODO: Configurable date format
    m_sListCallHistory.push_front(
        "3|" + QDateTime::currentDateTime().toString("dd.MM.yy|hh:mm|") +
        sResolvedCaller);
    // Limit the number of recent calls
    if (m_sListCallHistory.count() > m_pSettings->getMaxEntriesCallHistory()) {
      m_sListCallHistory =
          m_sListCallHistory.mid(0, m_pSettings->getMaxEntriesCallHistory());
    }
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

QStringList FritzCallIndicator::getCallHistory() {
  qDebug() << Q_FUNC_INFO;
  QStringList sListCalls;

  const QString body = QStringLiteral(
      "<u:GetCallList xmlns:u=\"urn:dslforum-org:service:X_AVM-DE_OnTel:1\"/>");

  const QString response = FritzSOAP::instance()->sendRequest(
      QStringLiteral("urn:dslforum-org:service:X_AVM-DE_OnTel:1"),
      QStringLiteral("GetCallList"), body,
      QStringLiteral("/upnp/control/x_contact"));

  QString sCallListUrl;
  QXmlStreamReader xml(response);
  while (!xml.atEnd()) {
    xml.readNext();
    if (xml.isStartElement() &&
        xml.name() == QStringLiteral("NewCallListURL")) {
      sCallListUrl = xml.readElementText();
    }
  }

  if (xml.hasError() || sCallListUrl.isEmpty()) {
    qWarning() << "XML Parse Error:" << xml.errorString();
    return sListCalls;
  }

  sCallListUrl +=
      "&days=" + QString::number(m_pSettings->getMaxDaysOfOldCalls());
  // qDebug() << "Downloading call list from" << sCallListUrl;

  QNetworkAccessManager nam;
  QUrl url(sCallListUrl);
  QNetworkRequest request(url);
  request.setTransferTimeout(m_pSettings->getRequestTimeout());
  QNetworkReply *reply = nam.get(request);

  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec();

  if (reply->error() != QNetworkReply::NoError) {
    qWarning() << "Download failed:" << reply->errorString();
    reply->deleteLater();
    return sListCalls;
  }

  QByteArray data = reply->readAll();
  reply->deleteLater();
  // qDebug() << data;
  xml.clear();
  xml.addData(data);

  bool bInCall = false;
  // 1 = Incoming call; 2 = Missed call; 3 = Outgoing call; 10 = Rejected call
  ushort nType = 0;
  QString sName;
  QString sNumber;
  QString sDate;
  QString sTime;
  const bool bListOutgoing = m_pSettings->getShowOutgoingCallsInHistory();
  const bool bListRejected = m_pSettings->getShowRejectedCallsInHistory();
  while (!xml.atEnd() && !xml.hasError()) {
    xml.readNext();

    if (xml.isStartElement()) {
      if (xml.name() == QStringLiteral("Call")) {
        bInCall = true;
        nType = 0;
        sName.clear();
        sNumber.clear();
        sDate.clear();
        sTime.clear();
      } else if (bInCall) {
        if (xml.name() == QStringLiteral("Type")) {
          nType = xml.readElementText().toUShort();
        } else if (xml.name() == QStringLiteral("Caller")) {
          if (nType == 1 || nType == 2 || (nType == 10 && bListRejected))
            sNumber = xml.readElementText();
          else
            xml.skipCurrentElement();
        } else if (xml.name() == QStringLiteral("Called")) {
          if (nType == 3 && bListOutgoing)
            sNumber = xml.readElementText();
          else
            xml.skipCurrentElement();
        } else if (xml.name() == QStringLiteral("Name")) {
          if (nType == 1 || nType == 2 || (nType == 3 && bListOutgoing) ||
              (nType == 10 && bListRejected))
            sName = xml.readElementText();
          else
            xml.skipCurrentElement();
        } else if (xml.name() == QStringLiteral("Date")) {
          if (nType == 1 || nType == 2 || (nType == 3 && bListOutgoing) ||
              (nType == 10 && bListRejected)) {
            sDate = xml.readElementText();
            // TODO: Configurable date format
            // Date format from XML: dd.MM.yy HH:mm
            QStringList sListDateTime = sDate.split(' ');
            if (sListDateTime.size() == 2) {
              sDate = sListDateTime.at(0);
              sTime = sListDateTime.at(1);
            }
          } else {
            xml.skipCurrentElement();
          }
        } else {
          // Skip all other elements
          xml.skipCurrentElement();
        }
      }
    } else if (xml.isEndElement() && xml.name() == QStringLiteral("Call")) {
      if (nType == 1 || nType == 2 || (nType == 3 && bListOutgoing) ||
          (nType == 10 && bListRejected)) {
        if (sName.isEmpty()) {
#if defined(QT_DEBUG) || !defined(FRITZ_USE_ONLINE_RESOLVERS)
          // Don't use online resolvers during debugging to prevent rate limits
          sName = m_pNumberResolver->resolveNumber(sNumber, QStringList());
#else
          sName = m_pNumberResolver->resolveNumber(
              sNumber, m_pSettings->getEnabledOnlineResolvers());
#endif
        }
        sListCalls.push_back(QString::number(nType) + "|" + sDate + "|" +
                             sTime + "|" + sName);
        if (sListCalls.size() >= m_pSettings->getMaxEntriesCallHistory()) break;
      }
      bInCall = false;
      nType = 0;
    }
  }

  if (xml.hasError()) {
    qWarning() << "XML Parse Error:" << xml.errorString();
    return sListCalls;
  }

  return sListCalls;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::showCallHistory() {
  if (!m_pCallHistoryDialog) {
    QString sIconIncomming(
        QStringLiteral(":/icons/dark/png/call-incoming-symbolic.png"));
    QString sIconMissed(
        QStringLiteral(":/icons/dark/png/call-missed-symbolic.png"));
    QString sIconOutgoing(
        QStringLiteral(":/icons/dark/png/call-outgoing-symbolic.png"));
    QString sIconRejected(
        QStringLiteral(":/icons/dark/png/call-rejected-symbolic.png"));
    if (QStringLiteral("light") == m_pSettings->getIconTheme()) {
      sIconIncomming = sIconIncomming.replace(QStringLiteral("dark"),
                                              QStringLiteral("light"));
      sIconMissed =
          sIconMissed.replace(QStringLiteral("dark"), QStringLiteral("light"));
      sIconOutgoing = sIconOutgoing.replace(QStringLiteral("dark"),
                                            QStringLiteral("light"));
      sIconRejected = sIconRejected.replace(QStringLiteral("dark"),
                                            QStringLiteral("light"));
    }

    Qt::AlignmentFlag Align;

    m_pCallHistoryDialog = new QDialog;
    m_pCallHistoryDialog->setAttribute(Qt::WA_DeleteOnClose);
    m_pCallHistoryDialog->setWindowTitle(tr("Call history"));
    m_pCallHistoryDialog->setWindowFlags(
        m_pCallHistoryDialog->window()->windowFlags() &
        ~Qt::WindowContextHelpButtonHint);

    auto *layout = new QGridLayout(m_pCallHistoryDialog);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(10);

    layout->addWidget(
        new QLabel("<b>" + tr("Date") + "</b>", m_pCallHistoryDialog), 0, 1,
        Qt::AlignCenter | Qt::AlignVCenter);
    layout->addWidget(
        new QLabel("<b>" + tr("Time") + "</b>", m_pCallHistoryDialog), 0, 2,
        Qt::AlignCenter | Qt::AlignVCenter);
    layout->addWidget(new QLabel("<b>" + tr("Name / Phone number") + "</b>",
                                 m_pCallHistoryDialog),
                      0, 3, Qt::AlignCenter | Qt::AlignVCenter);

    for (int nRow = 0; nRow < m_sListCallHistory.count(); nRow++) {
      QStringList sCall(m_sListCallHistory.at(nRow).split('|'));
      if (sCall.count() > 2) {
        for (int nCol = 0; nCol < 4; nCol++) {
          if (3 == nCol) {
            Align = Qt::AlignLeft;
          } else {
            Align = Qt::AlignCenter;
          }
          if (0 != nCol) {
            layout->addWidget(new QLabel(sCall.at(nCol), m_pCallHistoryDialog),
                              nRow + 1, nCol, Align | Qt::AlignVCenter);
          } else {
            QLabel *iconLabel = new QLabel(m_pCallHistoryDialog);
            if (sCall.at(nCol) == "1")
              iconLabel->setPixmap(QPixmap(sIconIncomming));
            else if (sCall.at(nCol) == "2")
              iconLabel->setPixmap(QPixmap(sIconMissed));
            else if (sCall.at(nCol) == "3")
              iconLabel->setPixmap(QPixmap(sIconOutgoing));
            else if (sCall.at(nCol) == "10")
              iconLabel->setPixmap(QPixmap(sIconRejected));
            layout->addWidget(iconLabel, nRow + 1, nCol,
                              Align | Qt::AlignVCenter);
          }
        }
      }
    }

    auto *button = new QDialogButtonBox(QDialogButtonBox::Close, Qt::Horizontal,
                                        m_pCallHistoryDialog);
    connect(button, &QDialogButtonBox::rejected, m_pCallHistoryDialog,
            &QDialog::reject);
    layout->addWidget(button, m_sListCallHistory.count() + 1, 0, 1, 4,
                      Qt::AlignCenter);
  }

  m_pCallHistoryDialog->show();
  m_pCallHistoryDialog->raise();
  m_pCallHistoryDialog->activateWindow();
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::onConnectionChecked(const bool bAlive) {
  if (bAlive) {
    this->showMessage(tr("Connection test"),
                      tr("Connection to '%1:%2' is alive.")
                          .arg(m_pSettings->getHostName())
                          .arg(m_pSettings->getCallMonitorPort()),
                      m_pSettings->getPopupTimeout(),
                      QSystemTrayIcon::Information);
  } else {
    this->showMessage(tr("Connection test"),
                      tr("Connection to '%1:%2' failed – reconnecting ...")
                          .arg(m_pSettings->getHostName())
                          .arg(m_pSettings->getCallMonitorPort()),
                      m_pSettings->getPopupTimeout(), QSystemTrayIcon::Warning);
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::loadTranslation(const QString &sLang) {
  if (!FritzCallIndicator::switchTranslator(
          &m_translatorQt, "qt_" + sLang,
          QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
    FritzCallIndicator::switchTranslator(&m_translatorQt, "qt_" + sLang,
                                         qApp->applicationDirPath() + "/lang");
  }

  FritzCallIndicator::switchTranslator(
      &m_translator,
      ":/" + qApp->applicationName().toLower() + "_" + sLang + ".qm");

  if (!FritzCallIndicator::switchTranslator(
          &m_translator,
          ":/" + qApp->applicationName().toLower() + "_" + sLang + ".qm")) {
    FritzCallIndicator::switchTranslator(
        &m_translator, qApp->applicationName().toLower() + "_" + sLang,
        qApp->applicationDirPath() + "/lang");
  }
  m_pSettingsDialog->translateUi();
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------

bool FritzCallIndicator::switchTranslator(QTranslator *translator,
                                          const QString &sFile,
                                          const QString &sPath) {
  qApp->removeTranslator(translator);
  if (translator->load(sFile, sPath)) {
    qApp->installTranslator(translator);
  } else {
    if (!sFile.contains(QStringLiteral("_en"))) {
      qWarning() << "Could not find translation" << sFile << "in" << sPath;
      return false;
    }
  }
  return true;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void FritzCallIndicator::showInfoBox() {
  QMessageBox::about(
      nullptr, tr("About"),
      QString::fromLatin1("<center>"
                          "<big><b>%1 %2</b></big><br />"
                          "%3<br />"
                          "<small>%4</small><br /><br />"
                          "%5<br />"
                          "%6<br />"
                          "<small>%7</small>"
                          "</center><br />"
                          "%8")
          .arg(APP_NAME, APP_VERSION, APP_DESC, APP_COPY,
               "URL: <a "
               "href=\"https://github.com/ElTh0r0/fritzcallindicator\">"
               "https://github.com/ElTh0r0/fritzcallindicator</a>",
               tr("License") +
                   ": <a href=\"https://www.gnu.org/licenses/gpl-3.0.html\">"
                   "GNU General Public License Version 3</a>",
               tr("This application uses "
                  "<a "
                  "href=\"https://invent.kde.org/frameworks/breeze-icons\">"
                  "Breeze icons from KDE</a>."),
               "<i>" + tr("Translations") +
                   "</i><br />"
                   "&nbsp;&nbsp;- German: ElThoro"));
}
