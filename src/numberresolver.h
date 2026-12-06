// SPDX-FileCopyrightText: 2024-2025 Thorsten Roth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NUMBERRESOLVER_H_
#define NUMBERRESOLVER_H_

#include <QDir>
#include <QHash>
#include <QMultiHash>
#include <QObject>

#ifdef FRITZ_USE_ONLINE_RESOLVERS
#include "onlineresolvers.h"
#endif

class NumberResolver : public QObject {
  Q_OBJECT

 public:
  explicit NumberResolver(const QDir &sharePath, QObject *pParent = nullptr);
  const QString resolveNumber(const QString &sNumber,
                              const QStringList &sListEnabledResolvers) const;
  const QHash<QString, QString> getAvailableResolvers() const;

 public slots:
  void readPhonebooks();

 private:
  void initCountryCodes(const QDir &sharePath);
  void initAreaCodes(QDir sharePath);

  QString m_sLocalCountryCode;
  QString m_sAreaCode;
  QHash<QString, QString> m_CountryCodes;
  QHash<QString, QHash<QString, QString>> m_AreaCodes;
  QHash<QString, QString> m_KnownContacts;
  const QChar CSV_SEPARATOR;

#ifdef FRITZ_USE_ONLINE_RESOLVERS
  OnlineResolvers *m_pOnlineResolvers;
#endif
};

#endif  // NUMBERRESOLVER_H_
