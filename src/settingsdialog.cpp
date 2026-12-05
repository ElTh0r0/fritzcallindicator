// SPDX-FileCopyrightText: 2024-2026 Thorsten Roth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settingsdialog.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QDebug>
#include <QDomDocument>
#include <QFileDialog>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QStringListModel>
#include <QTimer>
#ifdef FRITZ_USE_NOTIFICATION_SOUND
#include <QMediaFormat>
#endif

#include "phonebooks/fritzphonebook.h"
#include "settings.h"
#include "ui_settingsdialog.h"

SettingsDialog::SettingsDialog(
    const QHash<QString, QString> &availableOnlineResolvers, QObject *pParent)
    : m_pUi(new Ui::SettingsDialog()) {
  Q_UNUSED(pParent)
  qDebug() << Q_FUNC_INFO;
  m_pUi->setupUi(this);
  m_pUi->tabWidget->setCurrentIndex(0);

  connect(m_pUi->buttonBox, &QDialogButtonBox::accepted, this,
          &SettingsDialog::accept);
  connect(m_pUi->buttonBox, &QDialogButtonBox::rejected, this,
          &QDialog::reject);

  m_pUi->tableOwnNumbers->horizontalHeader()->setSectionResizeMode(
      QHeaderView::Stretch);
  m_pUi->tableFritzPhonebooks->horizontalHeader()->setSectionResizeMode(
      QHeaderView::Stretch);

#ifdef FRITZ_USE_NOTIFICATION_SOUND
#if QT_VERSION < QT_VERSION_CHECK(6, 7, 0)
  connect(m_pUi->cbNotificationSound, &QCheckBox::stateChanged, [=](int state) {
    Q_UNUSED(state);
#else
  connect(m_pUi->cbNotificationSound, &QCheckBox::checkStateChanged, this,
          [=]() {
#endif
    if (m_pUi->cbNotificationSound->isChecked()) {
      m_pUi->lineEditNotification->setEnabled(true);
    } else {
      m_pUi->lineEditNotification->clear();
      m_pUi->lineEditNotification->setEnabled(false);
    }
  });
  m_pUi->lineEditNotification->installEventFilter(this);

  // Supported audio formats
  QMediaFormat format;
  const QList<QMediaFormat::FileFormat> supportedFormats =
      format.supportedFileFormats(QMediaFormat::Decode);
  for (const auto fileFormat : supportedFormats) {
    if (fileFormat == QMediaFormat::FileFormat::MP3)
      m_sListSupportedAudioFormats << QStringLiteral("*.mp3");
    else if (fileFormat == QMediaFormat::FileFormat::Wave)
      m_sListSupportedAudioFormats << QStringLiteral("*.wav");
    else if (fileFormat == QMediaFormat::FileFormat::Ogg)
      m_sListSupportedAudioFormats << QStringLiteral("*.ogg")
                                   << QStringLiteral("*.oga");
    else if (fileFormat == QMediaFormat::FileFormat::AAC)
      m_sListSupportedAudioFormats << QStringLiteral("*.aac");
    else if (fileFormat == QMediaFormat::FileFormat::FLAC)
      m_sListSupportedAudioFormats << QStringLiteral("*.flac");
    else if (fileFormat == QMediaFormat::FileFormat::Mpeg4Audio)
      m_sListSupportedAudioFormats << QStringLiteral("*.m4a");
    else if (fileFormat == QMediaFormat::FileFormat::WMA)
      m_sListSupportedAudioFormats << QStringLiteral("*.wma");
  }

#else
  m_pUi->lblNotificationSound->hide();
  m_pUi->cbNotificationSound->hide();
  m_pUi->lineEditNotification->hide();
#endif

#ifdef FRITZ_USE_THUNDERBIRD_ADDRESSBOOK
  m_sListModel_TbAddressbooks = new QStringListModel(this);
  m_pUi->listView_TbAddressbooks->setModel(m_sListModel_TbAddressbooks);
  m_pUi->toolButton_AddTbAddressbook->setIcon(
      QIcon::fromTheme(QStringLiteral("list-add")));
  m_pUi->toolButton_RemoveTbAddressbook->setIcon(
      QIcon::fromTheme(QStringLiteral("list-remove")));

  connect(m_pUi->toolButton_AddTbAddressbook, &QToolButton::clicked, this,
          [=]() {
            QString sFile = QFileDialog::getOpenFileName(
                this, tr("Select Thunderbird addressbook"),
                this->getThunderbirdProfilePath(),
                tr("SQLite abook files (abook*.sqlite)"));
            if (!sFile.isEmpty() &&
                !m_sListModel_TbAddressbooks->stringList().contains(sFile)) {
              if (m_sListModel_TbAddressbooks->insertRow(
                      m_sListModel_TbAddressbooks->rowCount())) {
                QModelIndex index = m_sListModel_TbAddressbooks->index(
                    m_sListModel_TbAddressbooks->rowCount() - 1, 0);
                m_sListModel_TbAddressbooks->setData(index, sFile);
              }
            }
          });
  connect(
      m_pUi->toolButton_RemoveTbAddressbook, &QToolButton::clicked, this,
      [=]() {
        QModelIndex index = m_pUi->listView_TbAddressbooks->currentIndex();
        if (index.isValid() &&
            index.row() < m_sListModel_TbAddressbooks->stringList().size()) {
          m_sListModel_TbAddressbooks->removeRows(index.row(), 1);
        }
      });
#else
  m_pUi->lblTbAddressbooks->hide();
  m_pUi->listView_TbAddressbooks->hide();
  m_pUi->toolButton_AddTbAddressbook->hide();
  m_pUi->toolButton_RemoveTbAddressbook->hide();
  delete m_pUi->horizontalLayoutThunderbird;
  m_pUi->lineCarddav->hide();
#endif

#ifdef FRITZ_USE_CARDDAV_ADDRESSBOOK
  m_pUi->tableCardDav->horizontalHeader()->setSectionResizeMode(
      QHeaderView::Stretch);
  m_pUi->toolButton_AddCardDavAddressbook->setIcon(
      QIcon::fromTheme(QStringLiteral("list-add")));
  m_pUi->toolButton_RemoveCardDavAddressbook->setIcon(
      QIcon::fromTheme(QStringLiteral("list-remove")));

  connect(m_pUi->toolButton_AddCardDavAddressbook, &QToolButton::clicked, this,
          [=]() {
            int row = m_pUi->tableCardDav->rowCount();
            m_pUi->tableCardDav->insertRow(row);
            for (int col = 0; col < m_pUi->tableCardDav->columnCount(); ++col)
              m_pUi->tableCardDav->setItem(row, col, new QTableWidgetItem(""));
            m_pUi->tableCardDav->setCurrentCell(
                row, 0);  // Focus first cell of new row
          });
  connect(
      m_pUi->toolButton_RemoveCardDavAddressbook, &QToolButton::clicked, this,
      [=]() {
        QModelIndex index = m_pUi->tableCardDav->currentIndex();
        if (index.isValid() && index.row() < m_pUi->tableCardDav->rowCount()) {
          m_pUi->tableCardDav->removeRow(index.row());
        }
      });
#else
  m_pUi->lineCarddav->hide();
  m_pUi->lblCarddav->hide();
  m_pUi->tableCardDav->hide();
  m_pUi->toolButton_AddCardDavAddressbook->hide();
  m_pUi->toolButton_RemoveCardDavAddressbook->hide();
  delete m_pUi->horizontalLayoutCardDav;
  m_pUi->lineOnlineResolvers->hide();
#endif

  this->readSettings();

  // Delay initFritzPhonebooks to allow the network to initialize.
  QTimer::singleShot(
      5000, this, &SettingsDialog::initFritzPhonebooks);  // After readSettings!
#ifdef FRITZ_USE_ONLINE_RESOLVERS
  m_pUi->tableOnlineResolvers->horizontalHeader()->setSectionResizeMode(
      QHeaderView::Stretch);
  this->initOnlineResolvers(availableOnlineResolvers);  // After readSettings!
#else
  Q_UNUSED(availableOnlineResolvers)
  m_pUi->lineOnlineResolvers->hide();
  m_pUi->lblOnlineResolvers->hide();
  m_pUi->tableOnlineResolvers->hide();
#endif

#if !defined(FRITZ_USE_ONLINE_RESOLVERS) &&        \
    !defined(FRITZ_USE_THUNDERBIRD_ADDRESSBOOK) && \
    !defined(FRITZ_USE_CARDDAV_ADDRESSBOOK)
  m_pUi->tabWidget->removeTab(m_pUi->tabWidget->indexOf(m_pUi->tab_resolver));
#endif

  bool bAutostart = Settings::instance()->getAutostart();
  if (bAutostart != Settings::instance()->isAutostartEnabled()) {
    Settings::instance()->setAutostart(bAutostart);
  }
}

SettingsDialog::~SettingsDialog() {
  delete m_pUi;
  m_pUi = nullptr;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

#ifdef FRITZ_USE_NOTIFICATION_SOUND
bool SettingsDialog::eventFilter(QObject *pObj, QEvent *pEvent) {
  if (m_pUi->cbNotificationSound->isChecked() &&
      pObj == m_pUi->lineEditNotification &&
      pEvent->type() == QEvent::MouseButtonPress) {
    QString sFilepath = m_pUi->lineEditNotification->text().trimmed();
    if (!sFilepath.isEmpty() && QFileInfo::exists(sFilepath)) {
      sFilepath = QFileInfo(sFilepath).absolutePath();
    }
    sFilepath = QFileDialog::getOpenFileName(
        this, tr("Select notification sound for incoming calls"), sFilepath,
        tr("Supported audio formats") + QStringLiteral(" (") +
            m_sListSupportedAudioFormats.join(' ') + QStringLiteral(");;") +
            tr("All files") + QStringLiteral(" (*.*)"));
    if (!sFilepath.isEmpty()) {
      m_pUi->lineEditNotification->setText(sFilepath);
    }
    return true;  // Event was processed
  }
  return QObject::eventFilter(pObj, pEvent);
}
#endif

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void SettingsDialog::showEvent(QShowEvent *pEvent) {
  this->readSettings();
  QDialog::showEvent(pEvent);
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

#ifdef FRITZ_USE_ONLINE_RESOLVERS
void SettingsDialog::initOnlineResolvers(
    const QHash<QString, QString> &availableOnlineResolvers) {
  qDebug() << Q_FUNC_INFO;

  for (auto it = availableOnlineResolvers.constBegin();
       it != availableOnlineResolvers.constEnd(); ++it) {
    QStringList sListValues = it.value().split("||");
    if (sListValues.size() != 2) {
      continue;
    }

    int row = m_pUi->tableOnlineResolvers->rowCount();
    m_pUi->tableOnlineResolvers->insertRow(row);

    QTableWidgetItem *itemEnabled = new QTableWidgetItem();
    itemEnabled->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
    if (m_sListEnabledOnlineResolvers.contains(it.key())) {
      itemEnabled->setCheckState(Qt::Checked);
    } else {
      itemEnabled->setCheckState(Qt::Unchecked);
    }

    QTableWidgetItem *itemService =
        new QTableWidgetItem(sListValues.at(0).trimmed());
    QTableWidgetItem *itemCountry =
        new QTableWidgetItem(sListValues.at(1).trimmed());
    m_pUi->tableOnlineResolvers->setItem(row, 0, itemEnabled);
    m_pUi->tableOnlineResolvers->setItem(row, 1, itemService);
    m_pUi->tableOnlineResolvers->setItem(row, 2, itemCountry);
    m_OnlineResolvers[sListValues.at(0).trimmed()] = it.key();
  }
}
#endif

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void SettingsDialog::initFritzPhonebooks() {
  qDebug() << Q_FUNC_INFO;

  for (const auto &sPhonebook :
       FritzPhonebook::instance()->getPhonebookList()) {
    int row = m_pUi->tableFritzPhonebooks->rowCount();
    m_pUi->tableFritzPhonebooks->insertRow(row);

    QTableWidgetItem *itemEnabled = new QTableWidgetItem();
    itemEnabled->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
    if (m_sListEnabledFritzPhoneBooks.contains(sPhonebook)) {
      itemEnabled->setCheckState(Qt::Checked);
    } else {
      itemEnabled->setCheckState(Qt::Unchecked);
    }

    QTableWidgetItem *itemName = new QTableWidgetItem(sPhonebook);
    m_pUi->tableFritzPhonebooks->setItem(row, 0, itemEnabled);
    m_pUi->tableFritzPhonebooks->setItem(row, 1, itemName);
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void SettingsDialog::readSettings() {
  qDebug() << Q_FUNC_INFO;
  Settings *pSettings = Settings::instance();

  // General
  m_pUi->cbAutostart->setChecked(pSettings->getAutostart());
  m_pUi->lineEditCountryCode->setText(pSettings->getCountryCode());
  m_pUi->lineEditAreaCode->setText(pSettings->getAreaCode());
  m_pUi->spinBoxMaxEntriesCallHistory->setValue(
      pSettings->getMaxEntriesCallHistory());
  m_pUi->spinBoxMaxDaysOfOldCalls->setValue(pSettings->getMaxDaysOfOldCalls());
  m_pUi->cbShowOutgoing->setChecked(pSettings->getShowOutgoingCallsInHistory());
  m_pUi->cbShowRejected->setChecked(pSettings->getShowRejectedCallsInHistory());
  m_pUi->spinBoxTimeout->setValue(pSettings->getPopupTimeout());
  m_pUi->lineEditIgnoredCallers->setText(
      pSettings->getIgnoredCallers().join(','));
#ifdef FRITZ_USE_NOTIFICATION_SOUND
  QString sSound(pSettings->getNotificationSound());
  if (sSound.isEmpty()) {
    m_pUi->cbNotificationSound->setChecked(false);
    m_pUi->lineEditNotification->clear();
    m_pUi->lineEditNotification->setEnabled(false);
  } else {
    m_pUi->cbNotificationSound->setChecked(true);
    m_pUi->lineEditNotification->setText(sSound);
    m_pUi->lineEditNotification->setEnabled(true);
  }
#endif

  // FritzBox
  m_pUi->lineEditHost->setText(pSettings->getHostName());
  m_pUi->spinBoxCallMonitorPort->setValue(pSettings->getCallMonitorPort());
  m_pUi->spinBoxTR064Port->setValue(pSettings->getTR064Port());
  m_pUi->lineEditUserName->setText(pSettings->getFritzUser());
  m_pUi->lineEditPassword->setText(pSettings->getFritzPassword());
  m_pUi->spinBoxRetryInterval->setValue(pSettings->getRetryInterval());
  m_sListEnabledFritzPhoneBooks = pSettings->getEnabledFritzPhonebooks();
  for (int row = 0; row < m_pUi->tableFritzPhonebooks->rowCount(); ++row) {
    if (m_sListEnabledFritzPhoneBooks.contains(
            m_pUi->tableFritzPhonebooks->item(row, 1)->text())) {
      m_pUi->tableFritzPhonebooks->item(row, 0)->setCheckState(Qt::Checked);
    } else {
      m_pUi->tableFritzPhonebooks->item(row, 0)->setCheckState(Qt::Unchecked);
    }
  }

// NumberResolvers
#ifdef FRITZ_USE_THUNDERBIRD_ADDRESSBOOK
  m_sListModel_TbAddressbooks->setStringList(pSettings->getTbAddressbooks());
#endif

#ifdef FRITZ_USE_CARDDAV_ADDRESSBOOK
  static const QStyle *style = QApplication::style();
  static const QChar maskChar = static_cast<QChar>(
      style->styleHint(QStyle::SH_LineEdit_PasswordCharacter));
  const QList<QHash<QString, QString>> &carddav =
      pSettings->getCardDavAddressbooks();
  m_pUi->tableCardDav->setRowCount(0);
  for (int i = 0; i < carddav.size(); ++i) {
    m_pUi->tableCardDav->insertRow(i);
    m_pUi->tableCardDav->setItem(
        i, 0, new QTableWidgetItem(carddav[i].value(QStringLiteral("URL"))));
    m_pUi->tableCardDav->setItem(
        i, 1, new QTableWidgetItem(carddav[i].value(QStringLiteral("User"))));
    QString sPassword = QString(maskChar).repeated(3);
    QTableWidgetItem *pwItem = new QTableWidgetItem(sPassword);
    pwItem->setData(Qt::UserRole, carddav[i].value(QStringLiteral("Password")));
    m_pUi->tableCardDav->setItem(i, 2, pwItem);
  }
#endif

#ifdef FRITZ_USE_ONLINE_RESOLVERS
  m_sListEnabledOnlineResolvers = pSettings->getEnabledOnlineResolvers();
  for (int row = 0; row < m_pUi->tableOnlineResolvers->rowCount(); ++row) {
    if (m_sListEnabledOnlineResolvers.contains(m_OnlineResolvers.value(
            m_pUi->tableOnlineResolvers->item(row, 1)->text()))) {
      m_pUi->tableOnlineResolvers->item(row, 0)->setCheckState(Qt::Checked);
    } else {
      m_pUi->tableOnlineResolvers->item(row, 0)->setCheckState(Qt::Unchecked);
    }
  }
#endif

  // PhoneNumbers
  uint nMaxOwnNumbers = pSettings->getMaxOwnNumbers();
  QMap<QString, QString> ownNumbers = pSettings->getOwnNumbers();

  // Fill table with own numbers
  uint row = 0;
  m_pUi->tableOwnNumbers->clearContents();
  m_pUi->tableOwnNumbers->model()->removeRows(
      0, m_pUi->tableOwnNumbers->rowCount());
  for (auto it = ownNumbers.constBegin(); it != ownNumbers.constEnd(); ++it) {
    if (row + 1 > nMaxOwnNumbers) break;

    if (!it.key().isEmpty()) {
      m_pUi->tableOwnNumbers->insertRow(row);
      QTableWidgetItem *itemNum = new QTableWidgetItem(it.key());
      QTableWidgetItem *itemDesc = new QTableWidgetItem(it.value());
      m_pUi->tableOwnNumbers->setItem(row, 0, itemNum);
      m_pUi->tableOwnNumbers->setItem(row, 1, itemDesc);
      row++;
    }
  }

  // Fill table with empty rows
  for (uint j = 0; j < nMaxOwnNumbers - ownNumbers.size(); j++) {
    row = m_pUi->tableOwnNumbers->rowCount();
    m_pUi->tableOwnNumbers->insertRow(row);
    QTableWidgetItem *itemNum = new QTableWidgetItem();
    QTableWidgetItem *itemDesc = new QTableWidgetItem();
    m_pUi->tableOwnNumbers->setItem(row, 0, itemNum);
    m_pUi->tableOwnNumbers->setItem(row, 1, itemDesc);
  }
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void SettingsDialog::accept() {
  qDebug() << Q_FUNC_INFO;
  Settings *pSettings = Settings::instance();
  bool bAddressbookChanged = false;
  bool bFritzUserPasswordChanged = false;
  bool bCallHistoryFilterChanged = false;

  // General
  pSettings->setCountryCode(m_pUi->lineEditCountryCode->text().trimmed());
  pSettings->setAreaCode(m_pUi->lineEditAreaCode->text().trimmed());
  pSettings->setPopupTimeout(m_pUi->spinBoxTimeout->value());
  pSettings->setMaxEntriesCallHistory(
      m_pUi->spinBoxMaxEntriesCallHistory->value());
  pSettings->setMaxDaysOfOldCalls(m_pUi->spinBoxMaxDaysOfOldCalls->value());
  bool bTmpCallHistoryFilter = m_pUi->cbShowOutgoing->isChecked();
  if (bTmpCallHistoryFilter != pSettings->getShowOutgoingCallsInHistory()) {
    pSettings->setShowOutgoingCallsInHistory(bTmpCallHistoryFilter);
    bCallHistoryFilterChanged = true;
  }
  bTmpCallHistoryFilter = m_pUi->cbShowRejected->isChecked();
  if (bTmpCallHistoryFilter != pSettings->getShowRejectedCallsInHistory()) {
    pSettings->setShowRejectedCallsInHistory(bTmpCallHistoryFilter);
    bCallHistoryFilterChanged = true;
  }
  pSettings->setAutostart(m_pUi->cbAutostart->isChecked());
  pSettings->setIgnoredCallers(
      m_pUi->lineEditIgnoredCallers->text().trimmed().split(','));
#ifdef FRITZ_USE_NOTIFICATION_SOUND
  QString sSound(m_pUi->lineEditNotification->text().trimmed());
  if (m_pUi->cbNotificationSound->isChecked() && !sSound.isEmpty()) {
    pSettings->setNotificationSound(sSound);
  } else {
    pSettings->setNotificationSound("");
  }
#endif

  // FritzBox
  pSettings->setHostName(m_pUi->lineEditHost->text().trimmed());
  pSettings->setCallMonitorPort(m_pUi->spinBoxCallMonitorPort->value());
  pSettings->setTR064Port(m_pUi->spinBoxTR064Port->value());
  QString sTmpUserPw = m_pUi->lineEditUserName->text().trimmed();
  if (sTmpUserPw != pSettings->getFritzUser()) {
    pSettings->setFritzUser(sTmpUserPw);
    bFritzUserPasswordChanged = true;
  }
  sTmpUserPw = m_pUi->lineEditPassword->text().trimmed();
  if (sTmpUserPw != pSettings->getFritzPassword()) {
    pSettings->setFritzPassword(sTmpUserPw);
    bFritzUserPasswordChanged = true;
  }
  pSettings->setRetryInterval(m_pUi->spinBoxRetryInterval->value());
  m_sListEnabledFritzPhoneBooks.clear();
  for (int row = 0; row < m_pUi->tableFritzPhonebooks->rowCount(); ++row) {
    if (Qt::Checked ==
        m_pUi->tableFritzPhonebooks->item(row, 0)->checkState()) {
      m_sListEnabledFritzPhoneBooks
          << m_pUi->tableFritzPhonebooks->item(row, 1)->text();
    }
  }
  if (pSettings->getEnabledFritzPhonebooks() != m_sListEnabledFritzPhoneBooks) {
    pSettings->setEnabledFritzPhonebooks(m_sListEnabledFritzPhoneBooks);
    bAddressbookChanged = true;
  }

// NumberResolvers
#ifdef FRITZ_USE_THUNDERBIRD_ADDRESSBOOK
  if (pSettings->getTbAddressbooks() !=
      m_sListModel_TbAddressbooks->stringList()) {
    pSettings->setTbAddressbooks(m_sListModel_TbAddressbooks->stringList());
    bAddressbookChanged = true;
  }
#endif

#ifdef FRITZ_USE_CARDDAV_ADDRESSBOOK
  static const QStyle *style = QApplication::style();
  static const QChar maskChar = static_cast<QChar>(
      style->styleHint(QStyle::SH_LineEdit_PasswordCharacter));
  QList<QHash<QString, QString>> carddav;
  for (int r = 0; r < m_pUi->tableCardDav->rowCount(); ++r) {
    QHash<QString, QString> entry;
    entry[QStringLiteral("URL")] = m_pUi->tableCardDav->item(r, 0)
                                       ? m_pUi->tableCardDav->item(r, 0)->text()
                                       : "";
    entry[QStringLiteral("User")] =
        m_pUi->tableCardDav->item(r, 1)
            ? m_pUi->tableCardDav->item(r, 1)->text()
            : "";
    QString sPassword = m_pUi->tableCardDav->item(r, 2)
                            ? m_pUi->tableCardDav->item(r, 2)->text()
                            : "";
    if (sPassword.contains(maskChar)) {
      sPassword =
          m_pUi->tableCardDav->item(r, 2)
              ? m_pUi->tableCardDav->item(r, 2)->data(Qt::UserRole).toString()
              : "";
    }
    entry[QStringLiteral("Password")] = sPassword;
    carddav.append(entry);
  }
  if (carddav != pSettings->getCardDavAddressbooks()) {
    pSettings->setCardDavAddressbooks(carddav);
    bAddressbookChanged = true;
  }
#endif

#ifdef FRITZ_USE_ONLINE_RESOLVERS
  m_sListEnabledOnlineResolvers.clear();
  for (int row = 0; row < m_pUi->tableOnlineResolvers->rowCount(); ++row) {
    if (Qt::Checked ==
        m_pUi->tableOnlineResolvers->item(row, 0)->checkState()) {
      m_sListEnabledOnlineResolvers << m_OnlineResolvers.value(
          m_pUi->tableOnlineResolvers->item(row, 1)->text());
    }
  }
  pSettings->setEnabledOnlineResolvers(m_sListEnabledOnlineResolvers);
#endif

  // PhoneNumbers
  pSettings->setMaxOwnNumbers(
      pSettings->getMaxOwnNumbers());  // TODO: Add to dialog
  QMap<QString, QString> ownNumbers;
  for (int row = 0; row < m_pUi->tableOwnNumbers->rowCount(); ++row) {
    QString sTmpNum = m_pUi->tableOwnNumbers->item(row, 0)->text().trimmed();
    if (!sTmpNum.isEmpty()) {
      ownNumbers[sTmpNum] =
          m_pUi->tableOwnNumbers->item(row, 1)->text().trimmed();
    }
  }
  pSettings->setOwnNumbers(ownNumbers);

  emit changedConnectionSettings(m_pUi->lineEditHost->text().trimmed(),
                                 m_pUi->spinBoxCallMonitorPort->value(),
                                 m_pUi->spinBoxRetryInterval->value());

  if (bAddressbookChanged) {
    emit changedPhonebooks();
  }

  if (bCallHistoryFilterChanged) {
    emit changedCallHistoryFilter();
  }

  if (bFritzUserPasswordChanged) {
    QMessageBox::information(
        this, QCoreApplication::applicationName(),
        tr("Please restart the application to apply the changes."));
  }

  QDialog::accept();
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

auto SettingsDialog::getThunderbirdProfilePath() -> const QString {
  QString sTbPath =
      QStandardPaths::locate(QStandardPaths::HomeLocation, ".thunderbird",
                             QStandardPaths::LocateDirectory);
#ifndef Q_OS_UNIX
  QDir dRoaming(
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
  // AppDataLocation returns ".../AppData/Roaming/FritzCallIndicator"
  if (dRoaming.cd("../Thunderbird")) {
    sTbPath = dRoaming.absolutePath();
  }
#endif

  if (!sTbPath.isEmpty()) {
    // Find current default profile sub folder
    QFileInfo fiProfilesIni(sTbPath + "/profiles.ini");

    if (fiProfilesIni.exists()) {
      QSettings profiles(fiProfilesIni.absoluteFilePath(),
                         QSettings::IniFormat);
      const QStringList sListGroups = profiles.childGroups();

      for (const auto &sGroup : sListGroups) {
        profiles.beginGroup(sGroup);
        if (profiles.contains("Default")) {
          QString sSubfolder = profiles.value("Path", "").toString();
          if (!sSubfolder.isEmpty()) {
            sTbPath += "/" + sSubfolder;
            break;
          }
        }
        profiles.endGroup();
      }
    }
  }

  return sTbPath;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void SettingsDialog::translateUi() { m_pUi->retranslateUi(this); }

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void SettingsDialog::closeEvent(QCloseEvent *pEvent) {
  QMessageBox::information(this, QStringLiteral(APP_NAME),
                           tr("The program will keep running in the "
                              "system tray. To terminate the program, "
                              "choose <b>Quit</b> in the context menu "
                              "of the system tray entry."));
  hide();
  pEvent->ignore();
}
