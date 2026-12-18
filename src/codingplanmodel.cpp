// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "codingplanmodel.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace
{
constexpr auto kSettingsOrganization = "deepin";
constexpr auto kSettingsApplication = "dde-shell-coding-plan";
constexpr auto kSnapshotsKey = "snapshots";
constexpr auto kManualAccountsKey = "manualAccounts";
constexpr auto kHiddenEntriesKey = "hiddenEntries";
constexpr auto kProviderKeysFile = "provider-keys.json";
// Adaptive auto-refresh: poll every minute while quotas move, back off by
// 30 s per quiet round, never slower than every 5 minutes.
constexpr int kAutoRefreshMinIntervalMs = 60 * 1000;
constexpr int kAutoRefreshStepMs = 30 * 1000;
constexpr int kAutoRefreshMaxIntervalMs = 5 * 60 * 1000;
constexpr int kStaleKeepSeconds = 30 * 60; // keep a good snapshot this long on errors

// Providers whose quota an API key alone can read (manual accounts).
const QStringList &
manualCapableIds ()
{
  static const QStringList ids = { QStringLiteral ("kimi-code"),
                                   QStringLiteral ("glm-coding"),
                                   QStringLiteral ("minimax") };
  return ids;
}

SnapshotStatus
statusFromString (const QString &status)
{
  if (status == QStringLiteral ("ok"))
    {
      return SnapshotStatus::Ok;
    }
  if (status == QStringLiteral ("warning"))
    {
      return SnapshotStatus::Warning;
    }
  if (status == QStringLiteral ("exhausted"))
    {
      return SnapshotStatus::Exhausted;
    }
  if (status == QStringLiteral ("auth_error"))
    {
      return SnapshotStatus::AuthError;
    }
  if (status == QStringLiteral ("authenticated"))
    {
      return SnapshotStatus::Authenticated;
    }
  if (status == QStringLiteral ("rate_limited"))
    {
      return SnapshotStatus::RateLimited;
    }
  if (status == QStringLiteral ("parse_error"))
    {
      return SnapshotStatus::ParseError;
    }
  if (status == QStringLiteral ("network_error"))
    {
      return SnapshotStatus::NetworkError;
    }
  return SnapshotStatus::Unsupported;
}

// What the user sees of a quota; a change in any of it counts as activity.
bool
quotaChanged (const QuotaSnapshot &before, const QuotaSnapshot &after)
{
  const auto differs = [](double a, double b) { return std::abs (a - b) > 1e-6; };
  return before.status != after.status
      || differs (before.remainingRatio, after.remainingRatio)
      || differs (before.fiveHourRemainingRatio, after.fiveHourRemainingRatio)
      || before.balanceText != after.balanceText
      || before.fiveHourBalanceText != after.fiveHourBalanceText;
}

bool
hasGoodData (const QuotaSnapshot &snapshot)
{
  return snapshot.status == SnapshotStatus::Ok
      || snapshot.status == SnapshotStatus::Warning
      || snapshot.status == SnapshotStatus::Exhausted;
}
}

CodingPlanModel::CodingPlanModel (QObject *parent)
    : QObject (parent), m_registry (ProviderRegistry::createDefault ())
{
  m_credentialProbe = [](const QString &providerId) {
    return DirectQuotaProvider::credentialsPresent (providerId);
  };

  m_provider = new DirectQuotaProvider (this);
  connect (m_provider, &DirectQuotaProvider::refreshCompleted, this,
           &CodingPlanModel::onRefreshCompleted);
  connect (m_provider, &DirectQuotaProvider::refreshFailed, this,
           &CodingPlanModel::onRefreshFailed);

  loadPersistedState ();
  rebuildEntries ();
  ensureSnapshots ();

  m_autoRefreshTimer.setSingleShot (true);
  m_autoRefreshTimer.setInterval (kAutoRefreshMinIntervalMs);
  connect (&m_autoRefreshTimer, &QTimer::timeout, this,
           &CodingPlanModel::onAutoRefreshTick);
}

QVariantList
CodingPlanModel::providers () const
{
  QVariantList result;
  for (const ProviderDefinition &provider : m_registry.providers ())
    {
      QVariantMap item;
      item.insert (QStringLiteral ("id"), provider.id);
      item.insert (QStringLiteral ("name"), provider.name);
      item.insert (QStringLiteral ("source"), sourceTypeToString (provider.sourceType));
      item.insert (QStringLiteral ("loginUrl"), provider.loginUrl);
      item.insert (QStringLiteral ("consoleUrl"), provider.consoleUrl);
      result.append (item);
    }
  return result;
}

QVariantList
CodingPlanModel::manualCapableProviders () const
{
  QVariantList result;
  for (const QString &id : manualCapableIds ())
    {
      const ProviderDefinition provider = m_registry.provider (id);
      if (provider.id.isEmpty ())
        {
          continue;
        }
      QVariantMap item;
      item.insert (QStringLiteral ("id"), provider.id);
      item.insert (QStringLiteral ("name"), provider.name);
      result.append (item);
    }
  return result;
}

QVariantList
CodingPlanModel::snapshots () const
{
  QVariantList result;
  for (const Entry &entry : m_entries)
    {
      QVariantMap item = m_snapshots.value (entry.entryId,
                                            placeholderSnapshot (entry)).toVariantMap ();
      item.insert (QStringLiteral ("refreshing"), m_refreshing.contains (entry.entryId));
      item.insert (QStringLiteral ("visible"),
                   !m_hiddenEntryIds.contains (entry.entryId));
      result.append (item);
    }
  return result;
}

bool
CodingPlanModel::hasSubscriptions () const
{
  return !m_entries.isEmpty ();
}

QString
CodingPlanModel::tooltipText () const
{
  QStringList lines;
  for (const Entry &entry : m_entries)
    {
      // Plans turned off in the settings dialog leave the taskbar entirely,
      // tooltip included.
      if (m_hiddenEntryIds.contains (entry.entryId))
        {
          continue;
        }
      const QuotaSnapshot snapshot = m_snapshots.value (
          entry.entryId, placeholderSnapshot (entry));
      QString value = snapshot.message;
      if (snapshot.fiveHourRemainingRatio >= 0)
        {
          value = QStringLiteral ("%1%").arg (
              qRound (snapshot.fiveHourRemainingRatio * 100));
        }
      else if (!snapshot.fiveHourBalanceText.isEmpty ())
        {
          value = snapshot.fiveHourBalanceText;
        }
      else if (snapshot.remainingRatio >= 0)
        {
          value = QStringLiteral ("%1%").arg (
              qRound (snapshot.remainingRatio * 100));
        }
      else if (!snapshot.balanceText.isEmpty ())
        {
          value = snapshot.balanceText;
        }
      const QString name = entry.label.isEmpty ()
          ? snapshot.providerName
          : QStringLiteral ("%1（%2）").arg (snapshot.providerName, entry.label);
      lines.append (QStringLiteral ("%1: %2").arg (name, value));
    }

  return lines.join (QLatin1Char ('\n'));
}

bool
CodingPlanModel::refreshing () const
{
  return !m_refreshing.isEmpty ();
}

QDateTime
CodingPlanModel::lastRefreshAt () const
{
  return m_lastRefreshAt;
}

void
CodingPlanModel::setEntryVisible (const QString &entryId, bool visible)
{
  const bool currentlyHidden = m_hiddenEntryIds.contains (entryId);
  if (currentlyHidden == !visible)
    {
      return;
    }
  if (visible)
    {
      m_hiddenEntryIds.remove (entryId);
    }
  else
    {
      m_hiddenEntryIds.insert (entryId);
    }
  saveHiddenEntries ();
  const int index = visible ? entryIndex (entryId) : -1;
  if (visible && m_autoRefreshTimer.isActive () && index >= 0)
    {
      // Hidden entries are skipped during auto-refresh; pull a fresh reading
      // as soon as the user switches the plan back on.
      startRequests ({ requestForEntry (m_entries.at (index), loadApiKeys ()) });
      return;
    }
  Q_EMIT snapshotsChanged ();
}

void
CodingPlanModel::startRequests (const QList<QuotaRequest> &requests)
{
  if (requests.isEmpty ())
    {
      return;
    }
  const bool wasRefreshing = refreshing ();
  const bool outerBatch = !m_batchingRefresh;
  if (outerBatch)
    {
      m_batchingRefresh = true;
      m_snapshotsDirty = false;
      m_snapshotsNeedSave = false;
    }
  for (const QuotaRequest &request : requests)
    {
      m_refreshing.insert (request.entryId);
    }
  if (!wasRefreshing)
    {
      emit refreshingChanged ();
    }
  m_snapshotsDirty = true;
  // Some sources (Claude Desktop's file, expired local tokens) answer
  // synchronously inside this call; coalesce their snapshot writes and
  // notifications into a single emission after the batch.
  m_provider->refreshAll (requests);
  if (outerBatch)
    {
      m_batchingRefresh = false;
      if (m_snapshotsNeedSave)
        {
          m_snapshotsNeedSave = false;
          saveSnapshots ();
        }
      if (m_snapshotsDirty)
        {
          m_snapshotsDirty = false;
          emit snapshotsChanged ();
        }
    }
}

void
CodingPlanModel::finishRequest (const QString &entryId)
{
  if (!m_refreshing.remove (entryId) || refreshing ())
    {
      return;
    }
  m_lastRefreshAt = QDateTime::currentDateTime ();
  emit refreshingChanged ();
}

void
CodingPlanModel::commitSnapshotUpdate (const QString &entryId)
{
  if (m_batchingRefresh)
    {
      m_snapshotsNeedSave = true;
      if (!m_hiddenEntryIds.contains (entryId))
        {
          m_snapshotsDirty = true;
        }
      return;
    }
  saveSnapshots ();
  // Hidden plans are absent from taskbar, tooltip and popup; skip waking
  // the UI when an in-flight reply lands after the plan was turned off.
  if (!m_hiddenEntryIds.contains (entryId))
    {
      emit snapshotsChanged ();
    }
}

void
CodingPlanModel::refreshAll ()
{
  // Re-detect CLI credentials so a login/logout shows up without restart.
  const bool entriesUpdated = rebuildEntries ();
  ensureSnapshots ();
  if (entriesUpdated)
    {
      emit providersChanged ();
    }

  const QList<QuotaRequest> requests = entryRequests ();
  if (requests.isEmpty ())
    {
      if (entriesUpdated)
        {
          emit snapshotsChanged ();
        }
      return;
    }

  startRequests (requests);
}

void
CodingPlanModel::refreshProvider (const QString &providerId)
{
  const QHash<QString, QString> apiKeys = loadApiKeys ();
  QList<QuotaRequest> requests;
  for (const Entry &entry : m_entries)
    {
      if (entry.providerId == providerId
          && !m_hiddenEntryIds.contains (entry.entryId))
        {
          requests.append (requestForEntry (entry, apiKeys));
        }
    }
  startRequests (requests);
}

void
CodingPlanModel::openConsole (const QString &providerId)
{
  if (!m_registry.contains (providerId))
    {
      return;
    }

  QDesktopServices::openUrl (QUrl (m_registry.provider (providerId).consoleUrl));
}

void
CodingPlanModel::addAccount (const QString &providerId, const QString &label,
                             const QString &apiKey)
{
  if (!manualCapableIds ().contains (providerId))
    {
      return;
    }
  const QString key = apiKey.trimmed ();
  if (key.isEmpty ())
    {
      return;
    }

  Entry entry;
  entry.entryId = QStringLiteral ("manual:")
      + QUuid::createUuid ().toString (QUuid::Id128);
  entry.providerId = providerId;
  entry.label = label.trimmed ().isEmpty ()
      ? m_registry.provider (providerId).name
      : label.trimmed ();
  entry.manual = true;

  m_manualEntries.append (entry);
  saveManualAccounts ();
  storeApiKey (entry.entryId, key);

  rebuildEntries ();
  ensureSnapshots ();
  QuotaSnapshot snapshot = placeholderSnapshot (entry);
  snapshot.status = SnapshotStatus::Authenticated;
  snapshot.message = tr ("Added, waiting for the first reading");
  snapshot.updatedAt = QDateTime::currentDateTimeUtc ();
  m_snapshots.insert (entry.entryId, snapshot);
  saveSnapshots ();
  emit providersChanged ();

  startRequests ({ requestForEntry (entry, loadApiKeys ()) });
}

void
CodingPlanModel::removeAccount (const QString &entryId)
{
  bool removed = false;
  for (int index = 0; index < m_manualEntries.size (); ++index)
    {
      if (m_manualEntries.at (index).entryId == entryId)
        {
          m_manualEntries.removeAt (index);
          removed = true;
          break;
        }
    }
  if (!removed)
    {
      return;
    }

  saveManualAccounts ();
  removeApiKey (entryId);
  m_snapshots.remove (entryId);

  rebuildEntries ();
  ensureSnapshots ();
  saveSnapshots ();
  emit providersChanged ();
  emit snapshotsChanged ();
}

void
CodingPlanModel::applyQuotaResult (const QString &entryId,
                                   const QVariantMap &result)
{
  const int index = entryIndex (entryId);
  if (index < 0)
    {
      return;
    }

  const Entry entry = m_entries.at (index);
  QuotaSnapshot snapshot = m_snapshots.value (entryId, placeholderSnapshot (entry));

  if (result.contains (QStringLiteral ("remainingRatio")))
    {
      bool ok = false;
      const double weeklyRatio = result.value (QStringLiteral ("remainingRatio")).toDouble (&ok);
      snapshot.remainingRatio = (ok && weeklyRatio >= 0)
          ? std::max (0.0, std::min (1.0, weeklyRatio))
          : -1.0;
    }
  else
    {
      snapshot.remainingRatio = -1.0;
    }
  snapshot.balanceText = result.value (QStringLiteral ("balanceText")).toString ();

  if (result.contains (QStringLiteral ("fiveHourRemainingRatio")))
    {
      bool ok = false;
      const double fiveHourRatio = result.value (
          QStringLiteral ("fiveHourRemainingRatio")).toDouble (&ok);
      snapshot.fiveHourRemainingRatio = (ok && fiveHourRatio >= 0)
          ? std::max (0.0, std::min (1.0, fiveHourRatio))
          : -1.0;
    }
  else
    {
      snapshot.fiveHourRemainingRatio = -1.0;
    }
  snapshot.fiveHourBalanceText = result.value (
      QStringLiteral ("fiveHourBalanceText")).toString ();

  snapshot.status = SnapshotStatus::Ok;
  snapshot.message = result.value (QStringLiteral ("message")).toString ();
  snapshot.updatedAt = QDateTime::currentDateTimeUtc ();
  if (quotaChanged (m_snapshots.value (entryId, placeholderSnapshot (entry)), snapshot))
    {
      m_quotaChangedSinceTick = true;
    }
  m_snapshots.insert (entryId, snapshot);
  commitSnapshotUpdate (entryId);
}

void
CodingPlanModel::startAutoRefresh ()
{
  m_quotaChangedSinceTick = false;
  refreshAll ();
  m_autoRefreshTimer.start (kAutoRefreshMinIntervalMs);
}

int
CodingPlanModel::autoRefreshIntervalMs () const
{
  return m_autoRefreshTimer.interval ();
}

void
CodingPlanModel::onAutoRefreshTick ()
{
  // The previous round's replies are in by now (request timeout < minimum
  // interval): any quota movement snaps back to the fast pace.
  const int interval = m_quotaChangedSinceTick
      ? kAutoRefreshMinIntervalMs
      : std::min (m_autoRefreshTimer.interval () + kAutoRefreshStepMs,
                  kAutoRefreshMaxIntervalMs);
  m_quotaChangedSinceTick = false;
  refreshAll ();
  m_autoRefreshTimer.start (interval);
}

void
CodingPlanModel::setCredentialProbe (const std::function<bool (const QString &)> &probe)
{
  m_credentialProbe = probe;
  const bool changed = rebuildEntries ();
  ensureSnapshots ();
  if (changed)
    {
      emit providersChanged ();
      emit snapshotsChanged ();
    }
}

bool
CodingPlanModel::rebuildEntries ()
{
  QList<Entry> entries;
  const QStringList detectable = DirectQuotaProvider::detectableProviderIds ();
  for (const QString &id : m_registry.providerIds ())
    {
      if (detectable.contains (id) && m_credentialProbe (id))
        {
          Entry entry;
          entry.entryId = id;
          entry.providerId = id;
          entry.manual = false;
          entries.append (entry);
        }
    }
  entries.append (m_manualEntries);

  if (!entriesChanged (entries))
    {
      return false;
    }

  m_entries = entries;
  // Drop snapshots of entries that no longer exist.
  QStringList activeIds;
  for (const Entry &entry : entries)
    {
      activeIds.append (entry.entryId);
    }
  for (const QString &key : m_snapshots.keys ())
    {
      if (!activeIds.contains (key))
        {
          m_snapshots.remove (key);
        }
    }
  // And their visibility switches.
  bool hiddenPruned = false;
  const QSet<QString> hiddenCopy = m_hiddenEntryIds;
  for (const QString &id : hiddenCopy)
    {
      if (!activeIds.contains (id))
        {
          m_hiddenEntryIds.remove (id);
          hiddenPruned = true;
        }
    }
  if (hiddenPruned)
    {
      saveHiddenEntries ();
    }
  return true;
}

bool
CodingPlanModel::entriesChanged (const QList<Entry> &candidates) const
{
  if (candidates.size () != m_entries.size ())
    {
      return true;
    }
  for (int index = 0; index < candidates.size (); ++index)
    {
      if (candidates.at (index).entryId != m_entries.at (index).entryId)
        {
          return true;
        }
    }
  return false;
}

QuotaSnapshot
CodingPlanModel::placeholderSnapshot (const Entry &entry) const
{
  QuotaSnapshot snapshot;
  const ProviderDefinition provider = m_registry.provider (entry.providerId);
  snapshot.entryId = entry.entryId;
  snapshot.label = entry.label;
  snapshot.providerId = entry.providerId;
  snapshot.providerName = provider.name;
  snapshot.source = entry.manual ? SourceType::Manual : SourceType::OfficialApi;
  snapshot.status = SnapshotStatus::Authenticated;
  snapshot.message = tr ("Waiting for the first reading");
  snapshot.updatedAt = QDateTime::currentDateTimeUtc ();
  snapshot.consoleUrl = provider.consoleUrl;
  return snapshot;
}

void
CodingPlanModel::ensureSnapshots ()
{
  for (const Entry &entry : m_entries)
    {
      if (!m_snapshots.contains (entry.entryId))
        {
          m_snapshots.insert (entry.entryId, placeholderSnapshot (entry));
        }
      else
        {
          QuotaSnapshot snapshot = m_snapshots.value (entry.entryId);
          const bool changed = snapshot.entryId != entry.entryId
              || snapshot.label != entry.label;
          if (changed)
            {
              snapshot.entryId = entry.entryId;
              snapshot.label = entry.label;
              m_snapshots.insert (entry.entryId, snapshot);
            }
        }
    }
}

void
CodingPlanModel::loadPersistedState ()
{
  QSettings settings (QString::fromLatin1 (kSettingsOrganization),
                      QString::fromLatin1 (kSettingsApplication));

  // Manual accounts.
  m_manualEntries.clear ();
  const QStringList ids = settings.value (QString::fromLatin1 (kManualAccountsKey)
                                              + "/entries")
                              .toStringList ();
  const QStringList providers = settings.value (
      QString::fromLatin1 (kManualAccountsKey) + "/providers").toStringList ();
  const QStringList labels = settings.value (
      QString::fromLatin1 (kManualAccountsKey) + "/labels").toStringList ();
  const QHash<QString, QString> apiKeys = loadApiKeys ();
  for (int index = 0; index < ids.size () && index < providers.size (); ++index)
    {
      if (!manualCapableIds ().contains (providers.at (index))
          || !apiKeys.contains (ids.at (index)))
        {
          continue;
        }
      Entry entry;
      entry.entryId = ids.at (index);
      entry.providerId = providers.at (index);
      entry.label = index < labels.size () ? labels.at (index) : QString ();
      entry.manual = true;
      m_manualEntries.append (entry);
    }

  // Snapshots; legacy items without entryId fall back to providerId, which
  // is the entryId of an auto-detected account.
  m_snapshots.clear ();
  const QByteArray raw = settings.value (QString::fromLatin1 (kSnapshotsKey)).toByteArray ();
  const QJsonDocument document = QJsonDocument::fromJson (raw);
  const QJsonArray storedSnapshots = document.array ();
  for (const QJsonValue &value : storedSnapshots)
    {
      const QJsonObject object = value.toObject ();
      QuotaSnapshot snapshot;
      snapshot.entryId = object.value (QStringLiteral ("entryId")).toString ();
      if (snapshot.entryId.isEmpty ())
        {
          snapshot.entryId = object.value (QStringLiteral ("providerId")).toString ();
        }
      snapshot.label = object.value (QStringLiteral ("label")).toString ();
      snapshot.providerId = object.value (QStringLiteral ("providerId")).toString ();
      if (snapshot.entryId.isEmpty () || snapshot.providerId.isEmpty ()
          || !m_registry.contains (snapshot.providerId))
        {
          continue;
        }
      snapshot.providerName = m_registry.provider (snapshot.providerId).name;
      const QString sourceStr = object.value (QStringLiteral ("source")).toString ();
      snapshot.source = sourceStr == QStringLiteral ("manual")
          ? SourceType::Manual
          : SourceType::OfficialApi;
      snapshot.status = statusFromString (object.value (QStringLiteral ("status")).toString ());
      snapshot.remainingRatio = object.value (QStringLiteral ("remainingRatio")).toDouble (-1.0);
      snapshot.used = object.value (QStringLiteral ("used")).toDouble (snapshot.used);
      snapshot.total = object.value (QStringLiteral ("total")).toDouble (snapshot.total);
      snapshot.unit = object.value (QStringLiteral ("unit")).toString ();
      snapshot.resetAt = QDateTime::fromString (
          object.value (QStringLiteral ("resetAt")).toString (), Qt::ISODate);
      snapshot.fiveHourResetAt = QDateTime::fromString (
          object.value (QStringLiteral ("fiveHourResetAt")).toString (), Qt::ISODate);
      snapshot.weeklyResetAt = QDateTime::fromString (
          object.value (QStringLiteral ("weeklyResetAt")).toString (), Qt::ISODate);
      snapshot.balanceText = object.value (QStringLiteral ("balanceText")).toString ();
      snapshot.fiveHourRemainingRatio = object.value (
          QStringLiteral ("fiveHourRemainingRatio")).toDouble (-1.0);
      snapshot.fiveHourBalanceText = object.value (
          QStringLiteral ("fiveHourBalanceText")).toString ();
      snapshot.message = object.value (QStringLiteral ("message")).toString ();
      snapshot.updatedAt = QDateTime::fromString (
          object.value (QStringLiteral ("updatedAt")).toString (), Qt::ISODate);
      snapshot.consoleUrl = m_registry.provider (snapshot.providerId).consoleUrl;
      m_snapshots.insert (snapshot.entryId, snapshot);
    }

  // Taskbar visibility per entry ("显示 Plan" switches).
  m_hiddenEntryIds.clear ();
  const QStringList hidden = settings.value (
      QString::fromLatin1 (kHiddenEntriesKey)).toStringList ();
  for (const QString &id : hidden)
    {
      m_hiddenEntryIds.insert (id);
    }
}

void
CodingPlanModel::saveHiddenEntries () const
{
  QSettings settings (QString::fromLatin1 (kSettingsOrganization),
                      QString::fromLatin1 (kSettingsApplication));
  settings.setValue (QString::fromLatin1 (kHiddenEntriesKey),
                     QStringList (m_hiddenEntryIds.values ()));
}

void
CodingPlanModel::saveSnapshots () const
{
  QJsonArray array;
  for (const Entry &entry : m_entries)
    {
      const QuotaSnapshot snapshot = m_snapshots.value (entry.entryId);
      QJsonObject object;
      object.insert (QStringLiteral ("entryId"), snapshot.entryId);
      object.insert (QStringLiteral ("label"), snapshot.label);
      object.insert (QStringLiteral ("providerId"), snapshot.providerId);
      object.insert (QStringLiteral ("source"), sourceTypeToString (snapshot.source));
      object.insert (QStringLiteral ("status"), snapshotStatusToString (snapshot.status));
      object.insert (QStringLiteral ("remainingRatio"), snapshot.remainingRatio);
      object.insert (QStringLiteral ("used"), snapshot.used);
      object.insert (QStringLiteral ("total"), snapshot.total);
      object.insert (QStringLiteral ("unit"), snapshot.unit);
      object.insert (QStringLiteral ("resetAt"), snapshot.resetAt.toString (Qt::ISODate));
      object.insert (QStringLiteral ("fiveHourResetAt"),
                     snapshot.fiveHourResetAt.toString (Qt::ISODate));
      object.insert (QStringLiteral ("weeklyResetAt"),
                     snapshot.weeklyResetAt.toString (Qt::ISODate));
      object.insert (QStringLiteral ("balanceText"), snapshot.balanceText);
      object.insert (QStringLiteral ("fiveHourRemainingRatio"), snapshot.fiveHourRemainingRatio);
      object.insert (QStringLiteral ("fiveHourBalanceText"), snapshot.fiveHourBalanceText);
      object.insert (QStringLiteral ("message"), snapshot.message);
      object.insert (QStringLiteral ("updatedAt"), snapshot.updatedAt.toString (Qt::ISODate));
      array.append (object);
    }

  QSettings settings (QString::fromLatin1 (kSettingsOrganization),
                      QString::fromLatin1 (kSettingsApplication));
  settings.setValue (QString::fromLatin1 (kSnapshotsKey),
                     QJsonDocument (array).toJson (QJsonDocument::Compact));
  settings.sync ();
}

void
CodingPlanModel::saveManualAccounts () const
{
  QStringList ids;
  QStringList providers;
  QStringList labels;
  for (const Entry &entry : m_manualEntries)
    {
      ids.append (entry.entryId);
      providers.append (entry.providerId);
      labels.append (entry.label);
    }

  QSettings settings (QString::fromLatin1 (kSettingsOrganization),
                      QString::fromLatin1 (kSettingsApplication));
  settings.setValue (QString::fromLatin1 (kManualAccountsKey) + "/entries", ids);
  settings.setValue (QString::fromLatin1 (kManualAccountsKey) + "/providers", providers);
  settings.setValue (QString::fromLatin1 (kManualAccountsKey) + "/labels", labels);
  settings.sync ();
}

QList<QuotaRequest>
CodingPlanModel::entryRequests () const
{
  QList<QuotaRequest> requests;
  const QHash<QString, QString> apiKeys = loadApiKeys ();
  for (const Entry &entry : m_entries)
    {
      // Skip plans switched off in Settings; they are not shown anywhere on
      // the taskbar or popup, so polling them would only cause noise.
      if (m_hiddenEntryIds.contains (entry.entryId))
        {
          continue;
        }
      requests.append (requestForEntry (entry, apiKeys));
    }
  return requests;
}

QuotaRequest
CodingPlanModel::requestForEntry (const Entry &entry,
                                  const QHash<QString, QString> &apiKeys) const
{
  QuotaRequest request;
  request.entryId = entry.entryId;
  request.providerId = entry.providerId;
  request.manual = entry.manual;
  request.label = entry.label;
  if (entry.manual)
    {
      request.apiKey = apiKeys.value (entry.entryId);
    }
  return request;
}

int
CodingPlanModel::entryIndex (const QString &entryId) const
{
  for (int index = 0; index < m_entries.size (); ++index)
    {
      if (m_entries.at (index).entryId == entryId)
        {
          return index;
        }
    }

  return -1;
}

QString
CodingPlanModel::apiKeyFilePath ()
{
  const QString configDir = QStandardPaths::writableLocation (
      QStandardPaths::GenericConfigLocation)
      + QStringLiteral ("/dde-shell-coding-plan");
  return configDir + QStringLiteral ("/") + QString::fromLatin1 (kProviderKeysFile);
}

QHash<QString, QString>
CodingPlanModel::loadApiKeys () const
{
  QHash<QString, QString> keys;
  QFile file (apiKeyFilePath ());
  if (!file.open (QIODevice::ReadOnly))
    {
      return keys;
    }
  const QJsonDocument document = QJsonDocument::fromJson (file.readAll ());
  const QJsonObject object = document.object ();
  for (const QString &entryId : object.keys ())
    {
      keys.insert (entryId, object.value (entryId).toString ());
    }
  return keys;
}

void
CodingPlanModel::storeApiKey (const QString &entryId, const QString &apiKey) const
{
  QHash<QString, QString> keys = loadApiKeys ();
  keys.insert (entryId, apiKey);
  saveApiKeys (keys);
}

void
CodingPlanModel::removeApiKey (const QString &entryId) const
{
  QHash<QString, QString> keys = loadApiKeys ();
  if (keys.remove (entryId) == 0)
    {
      return;
    }
  saveApiKeys (keys);
}

void
CodingPlanModel::saveApiKeys (const QHash<QString, QString> &keys) const
{
  QJsonObject object;
  for (auto it = keys.constBegin (); it != keys.constEnd (); ++it)
    {
      object.insert (it.key (), it.value ());
    }

  const QString path = apiKeyFilePath ();
  QDir ().mkpath (QFileInfo (path).absolutePath ());
  QSaveFile file (path);
  if (!file.open (QIODevice::WriteOnly))
    {
      qWarning () << "[coding-plan] cannot open provider key store" << path;
      return;
    }
  file.write (QJsonDocument (object).toJson (QJsonDocument::Indented));
  // QSaveFile ignores setPermissions; enforce owner-only after the commit.
  if (file.commit ())
    {
      QFile::setPermissions (path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
  else
    {
      qWarning () << "[coding-plan] cannot write provider key store" << path;
    }
}

void
CodingPlanModel::onRefreshCompleted (const QString &entryId,
                                     const QuotaSnapshot &snapshot)
{
  finishRequest (entryId);
  if (entryIndex (entryId) < 0)
    {
      return;
    }

  const Entry entry = m_entries.at (entryIndex (entryId));
  QuotaSnapshot stored = snapshot;
  stored.entryId = entryId;
  stored.label = entry.label;
  // Only successful reads count as quota movement: failures back off too,
  // so a failing endpoint is not hammered every minute.
  if (quotaChanged (m_snapshots.value (entryId, placeholderSnapshot (entry)), stored))
    {
      m_quotaChangedSinceTick = true;
    }
  m_snapshots.insert (entryId, stored);
  commitSnapshotUpdate (entryId);
}

void
CodingPlanModel::onRefreshFailed (const QString &entryId, const QString &message,
                                  SnapshotStatus status)
{
  finishRequest (entryId);
  const int index = entryIndex (entryId);
  if (index < 0)
    {
      return;
    }

  const Entry entry = m_entries.at (index);
  const QuotaSnapshot existing = m_snapshots.value (entryId, placeholderSnapshot (entry));

  // A recent good snapshot beats a transient error (orca's stale policy).
  // updatedAt stays at the last success so the keep window really expires;
  // a rejected credential is never transient and shows at once.
  if (status != SnapshotStatus::AuthError && hasGoodData (existing)
      && existing.updatedAt.isValid ()
      && existing.updatedAt.secsTo (QDateTime::currentDateTimeUtc ()) < kStaleKeepSeconds)
    {
      QuotaSnapshot kept = existing;
      kept.message = message;
      m_snapshots.insert (entryId, kept);
      commitSnapshotUpdate (entryId);
      return;
    }

  QuotaSnapshot snapshot = placeholderSnapshot (entry);
  snapshot.status = status;
  snapshot.message = message.trimmed ().isEmpty ()
      ? tr ("Failed to read, please retry later.")
      : message.trimmed ();
  snapshot.updatedAt = QDateTime::currentDateTimeUtc ();
  m_snapshots.insert (entryId, snapshot);
  commitSnapshotUpdate (entryId);
}
