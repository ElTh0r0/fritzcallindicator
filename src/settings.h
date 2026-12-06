// SPDX-FileCopyrightText: 2024-2026 Thorsten Roth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SETTINGS_H_
#define SETTINGS_H_

#include <QDir>
#include <QMap>
#include <QSettings>

class Settings : public QObject {
  Q_OBJECT

 public:
  static Settings* instance();

  // General
  QString getCountryCode() const;
  void setCountryCode(QString sCountryCode);
  QString getAreaCode() const;
  void setAreaCode(const QString& sAreaCode);
  uint getPopupTimeout() const;
  void setPopupTimeout(const uint nPopupTimeout);
  uint getMaxDaysOfOldCalls() const;
  void setMaxDaysOfOldCalls(const uint nMaxDays);
  uint getMaxEntriesCallHistory() const;
  void setMaxEntriesCallHistory(const uint nMaxEntries);
  bool getShowOutgoingCallsInHistory() const;
  void setShowOutgoingCallsInHistory(const bool bShowOutgoing);
  bool getShowRejectedCallsInHistory() const;
  void setShowRejectedCallsInHistory(const bool bShowRejected);
  bool getAutostart() const;
  void setAutostart(const bool bAutostart);
  bool isAutostartEnabled() const;
  QString getNotificationSound() const;
  void setNotificationSound(const QString& sNotificationSound);
  const QStringList getIgnoredCallers() const;
  void setIgnoredCallers(const QStringList& sListIgnoredCallers);
  uint getRequestTimeout() const;

  // FritzBox
  QString getHostName() const;
  void setHostName(const QString& sHostName);
  uint getCallMonitorPort() const;
  void setCallMonitorPort(const uint nCallMonitorPort);
  uint getTR064Port() const;
  void setTR064Port(const uint nTR064Port);
  QString getFritzUser() const;
  void setFritzUser(const QString& sUser);
  QString getFritzPassword() const;
  void setFritzPassword(const QString& sPassword);
  uint getRetryInterval() const;
  void setRetryInterval(const uint nRetryInterval);
  const QStringList getEnabledFritzPhonebooks() const;
  void setEnabledFritzPhonebooks(const QStringList& sListFritzPhonebooks);

  // NumberResolvers
  const QStringList getTbAddressbooks() const;
  void setTbAddressbooks(const QStringList& sListTbAddressbooks);
  const QList<QHash<QString, QString>> getCardDavAddressbooks();
  void setCardDavAddressbooks(
      const QList<QHash<QString, QString>>& addressbooks);
  const QStringList getEnabledOnlineResolvers() const;
  void setEnabledOnlineResolvers(const QStringList& sListOnlineResolvers);

  // PhoneNumbers
  uint getMaxOwnNumbers() const;
  void setMaxOwnNumbers(const uint nMaxOwnNumbers);
  const QMap<QString, QString> getOwnNumbers();
  void setOwnNumbers(const QMap<QString, QString>& ownNumbers);
  QString resolveOwnNumber(const QString& sNumber) const;

  static const QString getLanguage();
  static const QString getIconTheme();

 private:
  explicit Settings(QObject* pParent = nullptr);
  QSettings m_settings;
  QMap<QString, QString> m_OwnNumbers;

  // Ini groups
  static const QString GROUP_FRITZBOX;
  static const QString GROUP_NUMBER_RESOLVERS;
  static const QString GROUP_PHONE_NUMBERS;
  // General
  static const QString DEFAULT_COUNTRY_CODE;
  static const uint DEFAULT_POPUP_TIMEOUT_SEC;
  static const uint DEFAULT_MAX_DAYS_OLD_CALLS;
  static const uint DEFAULT_MAX_CALL_HISTORY;
  static const bool DEFAULT_SHOW_OUTGOING_IN_HISTORY;
  static const bool DEFAULT_SHOW_REJECTED_IN_HISTORY;
  static const bool DEFAULT_AUTOSTART;
  static const uint DEFAULT_REQUEST_TIMEOUT_MSEC;
  // FritzBox
  static const QString DEFAULT_HOST_NAME;
  static const uint DEFAULT_CALL_MONITOR_PORT;
  static const uint DEFAULT_TR064_PORT;
  static const uint DEFAULT_RETRY_INTERVAL_SEC;
  // PhoneNumbers
  static const uint DEFAULT_MAX_OWN_NUMBERS;
};

#endif  // SETTINGS_H_
