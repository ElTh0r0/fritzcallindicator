// SPDX-FileCopyrightText: 2024-2025 Thorsten Roth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "numberresolver.h"

#include <QDebug>
#include <QDirIterator>
#include <QMessageBox>
#include <QStandardPaths>

#include "phonebooks/fritzphonebook.h"
#include "settings.h"
#ifdef FRITZ_USE_CARDDAV_ADDRESSBOOK
#include "phonebooks/carddav.h"
#endif
#ifdef FRITZ_USE_THUNDERBIRD_ADDRESSBOOK
#include "phonebooks/thunderbird.h"
#endif

NumberResolver::NumberResolver(const QDir &sharePath, QObject *pParent)
    : QObject(pParent),
      m_sLocalCountryCode(Settings::instance()->getCountryCode()),
      m_sAreaCode(Settings::instance()->getAreaCode()),
      CSV_SEPARATOR(';') {
  qDebug() << Q_FUNC_INFO;
  this->initCountryCodes(sharePath);
  this->initAreaCodes(sharePath);

#ifdef FRITZ_USE_ONLINE_RESOLVERS
  m_pOnlineResolvers = new OnlineResolvers(sharePath);
#endif
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void NumberResolver::initCountryCodes(const QDir &sharePath) {
  qDebug() << Q_FUNC_INFO;

  QFile fCountryCsv(sharePath.absolutePath() + "/country_codes.csv");
  if (!fCountryCsv.exists()) {
    qWarning() << "Country codes file not found:"
               << sharePath.absolutePath() + "/country_codes.csv";
    QMessageBox::warning(nullptr, tr("Missing country codes"),
                         tr("Country codes file not found!"));
    return;
  }

  if (fCountryCsv.open(QIODevice::ReadOnly)) {
    QString sLine;
    QStringList tmpSplit;

    while (!fCountryCsv.atEnd()) {
      sLine = fCountryCsv.readLine();
      tmpSplit = sLine.split(CSV_SEPARATOR, Qt::SkipEmptyParts);
      if (tmpSplit.size() == 2) {
        m_CountryCodes[tmpSplit[0].trimmed()] = tmpSplit[1].trimmed();
      }
    }

    fCountryCsv.close();
  } else {
    qWarning() << "Failed to open country code file:"
               << sharePath.absolutePath() + "/country_codes.csv";
  }

  // qDebug() << "Found country codes:" << m_CountryCodes.keys();
  // qDebug() << "Found:" << m_CountryCodes["1658"];
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void NumberResolver::initAreaCodes(QDir sharePath) {
  qDebug() << Q_FUNC_INFO;
  QList<QDir> areaPaths;

  if (sharePath.cd(QStringLiteral("area_codes"))) {
    areaPaths << sharePath;
  } else {
    qWarning() << "Area codes folder not found:"
               << sharePath.absolutePath() + "/area_codes";
    QMessageBox::warning(nullptr, tr("Missing area codes"),
                         tr("Area codes folder not found!"));
    return;
  }

  // User config directory
  QStringList sListPaths =
      QStandardPaths::standardLocations(QStandardPaths::AppConfigLocation);
  if (sListPaths.isEmpty()) {
    qWarning() << "Error while getting QStandardPaths::AppConfigLocation.";
  } else {
    QDir userConfigPath(sListPaths[0].toLower());
    if (userConfigPath.cd(QStringLiteral("area_codes"))) {
      areaPaths << userConfigPath;
    }
  }

  for (const auto &path : std::as_const(areaPaths)) {
    const QStringList areaFiles =
        path.entryList(QStringList() << QStringLiteral("*.csv"),
                       QDir::Files | QDir::NoDotAndDotDot, QDir::Name);

    for (const auto &areaFile : areaFiles) {
      QString sACode = areaFile.left(areaFile.indexOf(QStringLiteral(".csv")));
      if (sACode.contains('_')) {
        sACode.truncate(sACode.indexOf('_'));
      }

      QFile csv(path.absoluteFilePath(areaFile));
      qDebug() << path.absoluteFilePath(areaFile);
      if (csv.open(QIODevice::ReadOnly)) {
        QString sLine;
        QStringList tmpSplit;
        QHash<QString, QString> tmpCodes;

        while (!csv.atEnd()) {
          sLine = csv.readLine();
          tmpSplit = sLine.split(CSV_SEPARATOR, Qt::SkipEmptyParts);
          if (tmpSplit.size() == 2) {
            tmpCodes[tmpSplit[0].trimmed()] = tmpSplit[1].trimmed();
          }
        }

        csv.close();
        m_AreaCodes[sACode] = tmpCodes;
      } else {
        qWarning() << "Failed to open area code file:"
                   << path.absoluteFilePath(areaFile);
      }
    }
  }

  // qDebug() << "Found area codes:" << m_AreaCodes.keys();
  // qDebug() << "Found:" << m_AreaCodes["0049"]["32"];
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

void NumberResolver::readPhonebooks() {
  m_KnownContacts.clear();

  // Merge external addressbooks into contacts list
  m_KnownContacts.insert(FritzPhonebook::instance()->getContacts());
#ifdef FRITZ_USE_CARDDAV_ADDRESSBOOK
  m_KnownContacts.insert(CardDAV::instance()->getContacts());
#endif
#ifdef FRITZ_USE_THUNDERBIRD_ADDRESSBOOK
  m_KnownContacts.insert(Thunderbird::instance()->getContacts());
#endif
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

auto NumberResolver::resolveNumber(
    const QString &sNumber, const QStringList &sListEnabledResolvers) const
    -> QString {
  bool bLocalCall(false);
  QString sCountryCode;
  QString sCountryName(tr("Unknown country"));
  QString sCityCode;
  QString sCityName(tr("Unknown city"));
  QString sPhoneNumber(sNumber);
  QString sKnownCaller;

  if (sPhoneNumber.isEmpty()) {
    return tr("Number suppressed");
  }

  // Caller registered in my country calls from abroad
  if (sPhoneNumber.startsWith(m_sLocalCountryCode)) {
    sPhoneNumber = "0" + sPhoneNumber.remove(0, m_sLocalCountryCode.length());
  }

  // Search in contacts
  // Local country code is automatically removed from address book!
  sKnownCaller = m_KnownContacts.value(sPhoneNumber, QString());
  if (!sKnownCaller.isEmpty()) {
    return sKnownCaller;
  }

  // Consider any number without starting 0 as call in the home town
  // Only needed for outgoing calls, add area code & check known contacts again
  if (!sPhoneNumber.startsWith('0')) {
    sPhoneNumber = m_sAreaCode + sPhoneNumber;
    sKnownCaller = m_KnownContacts.value(sPhoneNumber, QString());
    if (!sKnownCaller.isEmpty()) {
      return sKnownCaller;
    }
  }

  // Resolve country code
  if (sPhoneNumber.startsWith(QStringLiteral("00"))) {
    for (auto i = m_CountryCodes.constBegin(), end = m_CountryCodes.constEnd();
         i != end; ++i) {
      if (sPhoneNumber.startsWith("00" + i.key())) {
        sCountryCode = "00" + i.key();
        sPhoneNumber.remove(0, sCountryCode.length());
        sCountryName = m_CountryCodes.value(i.key(), tr("Unknown country"));
        break;
      }
    }
  } else if (sPhoneNumber.startsWith('0')) {
    sPhoneNumber.remove(0, 1);
  }

  if (sCountryCode.isEmpty()) {
    sCountryCode = m_sLocalCountryCode;
    bLocalCall = true;
  }

  // Search online
#ifdef FRITZ_USE_ONLINE_RESOLVERS
  sKnownCaller = m_pOnlineResolvers->searchOnline(
      "0" + sPhoneNumber, sCountryCode, sListEnabledResolvers);
  if (!sKnownCaller.isEmpty()) {
    return sKnownCaller;
  }
#else
  Q_UNUSED(sListEnabledResolvers)
#endif

  // Resolve city code
  const auto &keys = m_AreaCodes.value(sCountryCode).keys();
  for (const auto &sCode : keys) {
    if (sPhoneNumber.startsWith(sCode)) {
      sCityCode = sCode;
      sCityName =
          m_AreaCodes.value(sCountryCode).value(sCityCode, tr("Unknown city"));
      sPhoneNumber.remove(0, sCityCode.length());
      break;
    }
  }

  if (bLocalCall) {
    return "0" + sCityCode + " " + sPhoneNumber + " (" + sCityName + ")";
  }
  sCountryCode.remove(0, 2);
  return "+" + sCountryCode + " " + sCityCode + " " + sPhoneNumber + " (" +
         sCountryName + ": " + sCityName + ")";
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

auto NumberResolver::getAvailableResolvers() const -> QHash<QString, QString> {
#ifdef FRITZ_USE_ONLINE_RESOLVERS
  return m_pOnlineResolvers->getAvailableResolvers();
#endif
  return QHash<QString, QString>();
}
