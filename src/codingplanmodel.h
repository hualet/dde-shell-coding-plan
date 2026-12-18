// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "direct_quota_provider.h"
#include "providerregistry.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>

#include <functional>

// QML-facing model. Tracks quota accounts ("entries") from two sources:
// auto-detected coding-agent CLI sign-ins (Codex/Kimi/ZCode credential
// files) and manually added API keys. Each entry holds one QuotaSnapshot,
// persisted across restarts; DirectQuotaProvider fills them from the
// vendors' official usage endpoints.
class CodingPlanModel : public QObject
{
  Q_OBJECT
  Q_PROPERTY (QVariantList providers READ providers NOTIFY providersChanged)
  Q_PROPERTY (QVariantList manualCapableProviders READ manualCapableProviders NOTIFY providersChanged)
  Q_PROPERTY (QVariantList snapshots READ snapshots NOTIFY snapshotsChanged)
  Q_PROPERTY (bool hasSubscriptions READ hasSubscriptions NOTIFY snapshotsChanged)
  Q_PROPERTY (QString tooltipText READ tooltipText NOTIFY snapshotsChanged)
  Q_PROPERTY (bool refreshing READ refreshing NOTIFY refreshingChanged)
  Q_PROPERTY (QDateTime lastRefreshAt READ lastRefreshAt NOTIFY refreshingChanged)

public:
  explicit CodingPlanModel (QObject *parent = nullptr);

  QVariantList providers () const;
  QVariantList manualCapableProviders () const;
  QVariantList snapshots () const;
  bool hasSubscriptions () const;
  QString tooltipText () const;
  // True while any entry has a request pending; lastRefreshAt is when the
  // last round finished, so a click that changes no number still shows.
  bool refreshing () const;
  QDateTime lastRefreshAt () const;
  // Per-entry taskbar visibility (settings dialog "显示 Plan" switches).
  // Hidden entry ids persist in the model's own QSettings; snapshots carry
  // a "visible" flag so the panel can filter its rings.
  Q_INVOKABLE void setEntryVisible (const QString &entryId, bool visible);

  Q_INVOKABLE void refreshAll ();
  Q_INVOKABLE void refreshProvider (const QString &providerId);
  Q_INVOKABLE void openConsole (const QString &providerId);
  // Manual accounts: provider must support key-based quota queries.
  Q_INVOKABLE void addAccount (const QString &providerId, const QString &label,
                               const QString &apiKey);
  Q_INVOKABLE void removeAccount (const QString &entryId);
  // Test seam: injects a parsed quota result for one entry.
  Q_INVOKABLE void applyQuotaResult (const QString &entryId,
                                     const QVariantMap &result);

  // Adaptive polling: 1 min while quotas change, +30 s per quiet round,
  // capped at 5 min.
  void startAutoRefresh ();
  int autoRefreshIntervalMs () const;

  // Test seam: decides which auto-detectable providers have credentials.
  void setCredentialProbe (const std::function<bool (const QString &)> &probe);

signals:
  void providersChanged ();
  void snapshotsChanged ();
  void refreshingChanged ();

private slots:
  void onAutoRefreshTick ();
  void onRefreshCompleted (const QString &entryId, const QuotaSnapshot &snapshot);
  void onRefreshFailed (const QString &entryId, const QString &message,
                        SnapshotStatus status);

private:
  struct Entry
  {
    QString entryId;
    QString providerId;
    QString label;
    bool manual = false;
  };

  bool rebuildEntries ();
  bool entriesChanged (const QList<Entry> &candidates) const;
  int entryIndex (const QString &entryId) const;
  QuotaSnapshot placeholderSnapshot (const Entry &entry) const;
  void ensureSnapshots ();
  void loadPersistedState ();
  void saveSnapshots () const;
  void saveManualAccounts () const;
  void saveHiddenEntries () const;
  QList<QuotaRequest> entryRequests () const;
  void startRequests (const QList<QuotaRequest> &requests);
  void finishRequest (const QString &entryId);
  void commitSnapshotUpdate (const QString &entryId);
  QuotaRequest requestForEntry (const Entry &entry,
                                const QHash<QString, QString> &apiKeys) const;

  static QString apiKeyFilePath ();
  QHash<QString, QString> loadApiKeys () const;
  void saveApiKeys (const QHash<QString, QString> &keys) const;
  void storeApiKey (const QString &entryId, const QString &apiKey) const;
  void removeApiKey (const QString &entryId) const;

  ProviderRegistry m_registry;
  QList<Entry> m_entries;
  QList<Entry> m_manualEntries;
  QHash<QString, QuotaSnapshot> m_snapshots;
  QSet<QString> m_hiddenEntryIds;
  QTimer m_autoRefreshTimer;
  QSet<QString> m_refreshing; // entryIds with a request pending
  QDateTime m_lastRefreshAt;
  bool m_quotaChangedSinceTick = false;
  bool m_showAllOnTaskbar = false;
  bool m_batchingRefresh = false;
  bool m_snapshotsDirty = false;
  bool m_snapshotsNeedSave = false;
  DirectQuotaProvider *m_provider = nullptr;
  std::function<bool (const QString &)> m_credentialProbe;
};
