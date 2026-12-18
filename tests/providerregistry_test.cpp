// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "credential_store.h"
#include "codingplanmodel.h"
#include "direct_quota_provider.h"
#include "providerregistry.h"
#include "quota_parsers.h"
#include "system_proxy.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

#include <functional>

class ProviderRegistryTest : public QObject
{
  Q_OBJECT

private slots:
  void initTestCase ();
  void cleanupTestCase ();

  // Registry / data model contracts
  void builtInProvidersCoverMvpPlatforms ();
  void snapshotStatusMapsToPanelSeverity ();
  void snapshotVariantMapCarriesEntryIdentity ();
  void snapshotVariantMapCarriesBothResets ();
  void dualQuotaDefaultsAreUnknown ();
  void providerUrlsMatchOfficialConsoles ();

  // Credential readers
  void codexCredentialsReaderHandlesModes ();
  void kimiCredentialsReaderCoercesSeconds ();
  void claudeCredentialsReaderReadsOAuthBlock ();
  void zcodeReaderPicksActiveCodingPlanKey ();
  void zcodeReaderFallsBackToAnyCodingPlanKey ();
  void grokCredentialsReaderPicksFreshestSignIn ();
  void antigravityCliDiscoveryHonorsEnvOverride ();

  // Parsers (fixtures shaped after the vendors' real replies)
  void codexParserMapsWindowsAndPlan ();
  void codexParserSwapsWindowRolesByDuration ();
  void codexParserRejectsEmptyRateLimit ();
  void codexParserClassifiesLoneWindowByLength ();
  void claudeParserMapsWindows ();
  void claudeParserRejectsEmptyReply ();
  void claudeDesktopHistoryUsesLatestSample ();
  void claudeDesktopHistoryFlagsStaleSample ();
  void kimiParserMapsWeeklyAndSession ();
  void kimiParserHandlesStringNumbers ();
  void grokParserMapsWeeklyCredits ();
  void grokParserRejectsEmptyReply ();
  void antigravityParserMapsPoolsAndWindows ();
  void antigravityParserToleratesPoolsWithoutResetTime ();
  void antigravityParserRejectsFailureAndEmptyResponse ();
  void glmParserMapsUnitWindows ();
  void glmParserRejectsFailedReply ();
  void glmParserClassifiesLoneWindowByLength ();
  void minimaxParserMapsGeneralBucket ();
  void minimaxParserTreats1004AsAuthError ();
  void minimaxParserRejectsMissingPercentages ();
  void epochHelperAdaptsSecondsAndMilliseconds ();
  void usedPercentHelperClamps ();
  void jwtExpiryDecodesPayload ();

  // Codex token write-back
  void codexTokenWriteBackPreservesFieldsAndPermissions ();

  // Model: entries, manual accounts, persistence
  void autoEntriesFollowCredentialProbe ();
  void manualAccountRoundTrip ();
  void manualAccountsSupportDuplicatesPerVendor ();
  void providerKeyStoreIsOwnerOnly ();
  void legacySnapshotsMigrateToAutoEntries ();
  void modelTooltipUsesFiveHourQuota ();
  void modelTooltipFallsBackToWeeklyQuota ();
  void refreshFailureKeepsRecentGoodSnapshot ();
  void refreshFailureReplacesStaleSnapshot ();
  void refreshFailureKeepWindowDoesNotSlide ();
  void authFailureIsNeverMaskedByStaleSnapshot ();
  void snapshotsPersistResetAndCounts ();
  void modelAutoRefreshIsCppSide ();
  void autoRefreshBacksOffUntilQuotaChanges ();
  void refreshExposesBusyStateAndCompletionTime ();
  void syncRefreshBatchEmitsSnapshotsOnce ();
  void hiddenEntriesSkippedDuringRefreshAndNotify ();
  void entryVisibilityDefaultsOnAndPersists ();
  void entryVisibilityPrunedWhenEntryRemoved ();

  // Panel / build structure contracts
  void panelQmlLeftClickOpensStatusPopup ();
  void panelQmlHasContextMenuSettings ();
  void panelQmlHasAccountManagement ();
  void panelQmlRingCountFollowsPerPlanVisibility ();
  void settingsPanelUsesDtkSettings ();
  void settingsPanelOwnsAccountAdding ();
  void userFacingStringsAreTranslationReady ();
  void panelQmlHasNoExtensionPairingUi ();
  void panelQmlPopupStatusTextStaysLean ();
  void panelQmlShowsResetTimes ();
  void panelQmlPopupMatchesTaskbarTones ();
  void panelQmlPopupDrawsItsOwnLineIcons ();
  void panelQmlPopupScrollsWhenTooTall ();
  void panelQmlDockWidgetUsesOneFiveHourRingPerProvider ();
  void panelQmlUsesCircularProviderIcons ();
  void cmakeUsesQtNetworkWithoutWebSockets ();
  void directProviderUsesOfficialEndpoints ();
  void directProviderSendsCodexCliIdentity ();
  void kimiPolicyIsReadOnly ();
  void claudePolicyIsReadOnly ();
  void grokPolicyIsReadOnly ();
  void directProviderFailsOverToFullGlmUrl ();
  void directProviderAvoidsByteArrayLiteralOnPointers ();
  void directProviderGuardsCodexTokenRotation ();
  void directProviderClearsInFlightOnSyncFailure ();
  void systemProxyParsesGSettingsManualAndDeepinSchemas ();
  void systemProxyResolvesBySchemeAndIgnoreList ();
  void systemProxyFallbackRespectsEnvAndCachesLoader ();
  void systemProxyAppliesFallbackEnvVars ();
  void directProviderFetchesAntigravityViaCli ();
  void modelHasNoSelfTriggeredSettingsWatcher ();
  void appletStartsAutoRefresh ();

private:
  static QString readFile (const QString &path);
  static void writeFile (const QString &path, const QString &content);
  static QJsonObject parseJson (const QString &json);
  void resetPersistence ();

  std::unique_ptr<QTemporaryDir> m_sandbox;
};

void
ProviderRegistryTest::initTestCase ()
{
  m_sandbox.reset (new QTemporaryDir);
  QVERIFY (m_sandbox->isValid ());
  // Redirect everything the model persists (QSettings file, provider key
  // store) into a sandbox before the first QSettings/QStandardPaths use.
  qputenv ("XDG_CONFIG_HOME", m_sandbox->path ().toUtf8 ());
  // Keep a real Claude Code login out of the Claude refresh tests.
  qputenv ("CLAUDE_CONFIG_DIR", m_sandbox->filePath (QStringLiteral ("claude")).toUtf8 ());
  QSettings::setPath (QSettings::NativeFormat, QSettings::UserScope,
                      m_sandbox->path ());
  qRegisterMetaType<SnapshotStatus> ();
}

void
ProviderRegistryTest::cleanupTestCase ()
{
  m_sandbox.reset ();
}

QString
ProviderRegistryTest::readFile (const QString &path)
{
  QFile file (path);
  if (!file.open (QIODevice::ReadOnly))
    {
      QTest::qFail (qPrintable (QStringLiteral ("cannot open %1: %2")
                                    .arg (path, file.errorString ())),
                    __FILE__, __LINE__);
      return QString ();
    }
  return QString::fromUtf8 (file.readAll ());
}

void
ProviderRegistryTest::writeFile (const QString &path, const QString &content)
{
  QFile file (path);
  QVERIFY2 (file.open (QIODevice::WriteOnly), qPrintable (file.errorString ()));
  file.write (content.toUtf8 ());
  file.close ();
}

// Tests share one sandboxed QSettings; wipe the persisted model state so a
// test starts from a clean slate.
void
ProviderRegistryTest::resetPersistence ()
{
  QSettings settings (QStringLiteral ("deepin"),
                      QStringLiteral ("dde-shell-coding-plan"));
  settings.remove (QStringLiteral ("snapshots"));
  settings.remove (QStringLiteral ("manualAccounts"));
  settings.sync ();
  QFile::remove (QStandardPaths::writableLocation (
                     QStandardPaths::GenericConfigLocation)
                 + QStringLiteral ("/dde-shell-coding-plan/provider-keys.json"));
}

QJsonObject
ProviderRegistryTest::parseJson (const QString &json)
{
  const QJsonDocument document = QJsonDocument::fromJson (json.toUtf8 ());
  Q_ASSERT (document.isObject ());
  return document.object ();
}

// ---------------------------------------------------------------------------
// Registry / data model contracts
// ---------------------------------------------------------------------------

void
ProviderRegistryTest::builtInProvidersCoverMvpPlatforms ()
{
  const ProviderRegistry registry = ProviderRegistry::createDefault ();

  const QStringList providerIds = registry.providerIds ();
  QCOMPARE (providerIds.size (), 7);
  QVERIFY (providerIds.contains (QStringLiteral ("codex")));
  QVERIFY (providerIds.contains (QStringLiteral ("claude")));
  QVERIFY (providerIds.contains (QStringLiteral ("kimi-code")));
  QVERIFY (providerIds.contains (QStringLiteral ("glm-coding")));
  QVERIFY (providerIds.contains (QStringLiteral ("minimax")));
  QVERIFY (providerIds.contains (QStringLiteral ("grok")));
  QVERIFY (providerIds.contains (QStringLiteral ("antigravity")));

  for (const QString &providerId : providerIds)
    {
      const ProviderDefinition provider = registry.provider (providerId);
      QCOMPARE (provider.sourceType, SourceType::OfficialApi);
      QVERIFY (!provider.loginUrl.isEmpty ());
      QVERIFY (!provider.consoleUrl.isEmpty ());
    }
}

void
ProviderRegistryTest::snapshotStatusMapsToPanelSeverity ()
{
  QuotaSnapshot snapshot;
  snapshot.status = SnapshotStatus::Ok;
  snapshot.remainingRatio = 0.31;
  QCOMPARE (snapshot.severity (), PanelSeverity::Normal);

  snapshot.remainingRatio = 0.3;
  QCOMPARE (snapshot.severity (), PanelSeverity::Warning);

  snapshot.remainingRatio = 0.09;
  QCOMPARE (snapshot.severity (), PanelSeverity::Critical);

  snapshot.status = SnapshotStatus::ParseError;
  snapshot.remainingRatio = 0.9;
  QCOMPARE (snapshot.severity (), PanelSeverity::Error);
}

void
ProviderRegistryTest::snapshotVariantMapCarriesEntryIdentity ()
{
  QuotaSnapshot snapshot;
  snapshot.entryId = QStringLiteral ("manual:abc");
  snapshot.label = QStringLiteral ("工作号");
  snapshot.providerId = QStringLiteral ("minimax");
  snapshot.providerName = QStringLiteral ("MiniMax Coding");
  snapshot.source = SourceType::Manual;
  snapshot.status = SnapshotStatus::Ok;
  snapshot.remainingRatio = 0.5;

  const QVariantMap map = snapshot.toVariantMap ();
  QCOMPARE (map.value (QStringLiteral ("entryId")).toString (),
            QStringLiteral ("manual:abc"));
  QCOMPARE (map.value (QStringLiteral ("label")).toString (),
            QStringLiteral ("工作号"));
  QCOMPARE (map.value (QStringLiteral ("providerId")).toString (),
            QStringLiteral ("minimax"));
  QCOMPARE (map.value (QStringLiteral ("source")).toString (),
            QStringLiteral ("manual"));
  QCOMPARE (map.value (QStringLiteral ("severity")).toString (),
            QStringLiteral ("normal"));
}

void
ProviderRegistryTest::snapshotVariantMapCarriesBothResets ()
{
  QuotaSnapshot snapshot;
  snapshot.fiveHourResetAt = QDateTime::fromSecsSinceEpoch (1790000000, QTimeZone::UTC);
  snapshot.weeklyResetAt = QDateTime::fromSecsSinceEpoch (1790500000, QTimeZone::UTC);

  // QML reads the resets back with new Date(); they survive the ISO round trip.
  const QVariantMap map = snapshot.toVariantMap ();
  QCOMPARE (QDateTime::fromString (
                map.value (QStringLiteral ("fiveHourResetAt")).toString (),
                Qt::ISODate),
            snapshot.fiveHourResetAt);
  QCOMPARE (QDateTime::fromString (
                map.value (QStringLiteral ("weeklyResetAt")).toString (), Qt::ISODate),
            snapshot.weeklyResetAt);

  // A reset the vendor did not report is an empty string, not a date.
  const QVariantMap unknown = QuotaSnapshot ().toVariantMap ();
  QVERIFY (unknown.value (QStringLiteral ("fiveHourResetAt")).toString ().isEmpty ());
  QVERIFY (unknown.value (QStringLiteral ("weeklyResetAt")).toString ().isEmpty ());
}

void
ProviderRegistryTest::dualQuotaDefaultsAreUnknown ()
{
  QuotaSnapshot snapshot;
  QCOMPARE (snapshot.remainingRatio, -1.0);
  QCOMPARE (snapshot.fiveHourRemainingRatio, -1.0);
  QVERIFY (!snapshot.fiveHourResetAt.isValid ());
  QVERIFY (!snapshot.weeklyResetAt.isValid ());
  QCOMPARE (snapshot.status, SnapshotStatus::Unsupported);
}

void
ProviderRegistryTest::providerUrlsMatchOfficialConsoles ()
{
  const ProviderRegistry registry = ProviderRegistry::createDefault ();
  QCOMPARE (registry.provider (QStringLiteral ("codex")).consoleUrl,
            QStringLiteral ("https://chatgpt.com/settings/usage?tab=overview"));
  QCOMPARE (registry.provider (QStringLiteral ("kimi-code")).consoleUrl,
            QStringLiteral ("https://www.kimi.com/code/console"));
  QCOMPARE (registry.provider (QStringLiteral ("glm-coding")).consoleUrl,
            QStringLiteral ("https://bigmodel.cn/coding-plan/personal/usage"));
  QCOMPARE (registry.provider (QStringLiteral ("minimax")).consoleUrl,
            QStringLiteral ("https://platform.minimaxi.com/user-center/billing"));
  QCOMPARE (registry.provider (QStringLiteral ("grok")).consoleUrl,
            QStringLiteral ("https://grok.com/supergrok"));
  QCOMPARE (registry.provider (QStringLiteral ("antigravity")).consoleUrl,
            QStringLiteral ("https://antigravity.google/"));
}

// ---------------------------------------------------------------------------
// Credential readers
// ---------------------------------------------------------------------------

void
ProviderRegistryTest::codexCredentialsReaderHandlesModes ()
{
  QTemporaryDir dir;
  const QString chatgpt = dir.filePath (QStringLiteral ("chatgpt.json"));
  writeFile (chatgpt, R"({
    "OPENAI_API_KEY": null,
    "auth_mode": "chatgpt",
    "tokens": {
      "access_token": "at", "refresh_token": "rt",
      "id_token": "it", "account_id": "acc-1"
    }
  })");
  const CodexCredentials good = CredentialStore::readCodexCredentials (chatgpt);
  QVERIFY (good.present);
  QVERIFY (!good.apiKeyMode);
  QCOMPARE (good.accessToken, QStringLiteral ("at"));
  QCOMPARE (good.refreshToken, QStringLiteral ("rt"));
  QCOMPARE (good.accountId, QStringLiteral ("acc-1"));

  const QString apikey = dir.filePath (QStringLiteral ("apikey.json"));
  writeFile (apikey, R"({"auth_mode": "apikey", "tokens": {"access_token": "x"}})");
  const CodexCredentials api = CredentialStore::readCodexCredentials (apikey);
  QVERIFY (api.present);
  QVERIFY (api.apiKeyMode);

  const CodexCredentials missing = CredentialStore::readCodexCredentials (
      dir.filePath (QStringLiteral ("none.json")));
  QVERIFY (!missing.present);
}

void
ProviderRegistryTest::kimiCredentialsReaderCoercesSeconds ()
{
  QTemporaryDir dir;
  const QString path = dir.filePath (QStringLiteral ("kimi.json"));
  writeFile (path, R"({
    "access_token": "kt",
    "expires_at": 1790782108,
    "refresh_token": "rt"
  })");
  const KimiCredentials credentials = CredentialStore::readKimiCredentials (path);
  QVERIFY (credentials.present);
  QCOMPARE (credentials.accessToken, QStringLiteral ("kt"));
  // Seconds become milliseconds.
  QCOMPARE (credentials.expiresAtMs, qint64 (1790782108000));

  writeFile (path, R"({"expires_at": 1790782108123})");
  QCOMPARE (CredentialStore::readKimiCredentials (path).expiresAtMs,
            qint64 (1790782108123));
}

void
ProviderRegistryTest::claudeCredentialsReaderReadsOAuthBlock ()
{
  QTemporaryDir dir;
  const QString path = dir.filePath (QStringLiteral (".credentials.json"));
  writeFile (path, R"({"claudeAiOauth": {"accessToken": "ct", "refreshToken": "rt", "expiresAt": 1790782108123, "scopes": ["user:inference"], "subscriptionType": "max"}})");
  const ClaudeCredentials credentials = CredentialStore::readClaudeCredentials (path);
  QVERIFY (credentials.present);
  QCOMPARE (credentials.accessToken, QStringLiteral ("ct"));
  QCOMPARE (credentials.subscriptionType, QStringLiteral ("max"));
  QCOMPARE (credentials.expiresAtMs, qint64 (1790782108123));

  writeFile (path, R"({"claudeAiOauth": {"expiresAt": 1790782108}})");
  const ClaudeCredentials empty = CredentialStore::readClaudeCredentials (path);
  QVERIFY (!empty.present);
  QCOMPARE (empty.expiresAtMs, qint64 (1790782108000));
}

void
ProviderRegistryTest::zcodeReaderPicksActiveCodingPlanKey ()
{
  QTemporaryDir dir;
  const QString config = dir.filePath (QStringLiteral ("config.json"));
  writeFile (config, R"({
    "provider": {
      "builtin:bigmodel": {"options": {"apiKey": "", "baseURL": "https://open.bigmodel.cn/api/anthropic"}},
      "builtin:bigmodel-coding-plan": {"options": {"apiKey": "bm-key", "baseURL": "https://open.bigmodel.cn/api/anthropic"}},
      "builtin:zai-coding-plan": {"options": {"apiKey": "zai-key", "baseURL": "https://api.z.ai/api/anthropic"}}
    }
  })");
  const QString setting = dir.filePath (QStringLiteral ("setting.json"));
  writeFile (setting, R"({
    "providerFamilyDomain": "bigmodel",
    "modelProviderFamilySelectedKeys": {
      "zai": "coding-plan:builtin:zai-coding-plan",
      "bigmodel": "coding-plan:builtin:bigmodel-coding-plan"
    }
  })");

  const GlmPlanCredentials credentials = CredentialStore::readGlmPlanFromZCode (
      config, setting);
  QVERIFY (credentials.present);
  QCOMPARE (credentials.apiKey, QStringLiteral ("bm-key"));
  QCOMPARE (credentials.rootUrl, QStringLiteral ("https://open.bigmodel.cn"));
}

void
ProviderRegistryTest::zcodeReaderFallsBackToAnyCodingPlanKey ()
{
  QTemporaryDir dir;
  const QString config = dir.filePath (QStringLiteral ("config.json"));
  writeFile (config, R"({
    "provider": {
      "builtin:zai": {"options": {"apiKey": "", "baseURL": "https://api.z.ai/api/anthropic"}},
      "builtin:zai-coding-plan": {"options": {"apiKey": "zai-key", "baseURL": "https://api.z.ai/api/anthropic"}}
    }
  })");

  const GlmPlanCredentials credentials = CredentialStore::readGlmPlanFromZCode (
      config);
  QVERIFY (credentials.present);
  QCOMPARE (credentials.apiKey, QStringLiteral ("zai-key"));
  QCOMPARE (credentials.rootUrl, QStringLiteral ("https://api.z.ai"));

  writeFile (config, R"({"provider": {"builtin:zai-coding-plan": {"options": {"apiKey": "", "baseURL": "https://api.z.ai"}}}})");
  QVERIFY (!CredentialStore::readGlmPlanFromZCode (config).present);
}

void
ProviderRegistryTest::grokCredentialsReaderPicksFreshestSignIn ()
{
  QTemporaryDir dir;
  const QString path = dir.filePath (QStringLiteral ("auth.json"));
  writeFile (path, R"({
    "https://auth.x.ai::old-client": {
      "key": "stale-key", "auth_mode": "oidc", "user_id": "u-old",
      "expires_at": "2026-10-22T11:06:53.490850318Z"
    },
    "https://auth.x.ai::active-client": {
      "key": "fresh-key", "auth_mode": "oidc", "user_id": "u-fresh",
      "email": "a@b.c", "refresh_token": "rt",
      "expires_at": "2026-10-22T17:06:53.490850318Z"
    },
    "https://auth.x.ai::signed-out": {
      "auth_mode": "oidc", "expires_at": "2026-11-01T00:00:00Z"
    }
  })");

  const GrokCredentials credentials = CredentialStore::readGrokCredentials (path);
  QVERIFY (credentials.present);
  // The entry refreshed most recently wins; entries without a key never do.
  QCOMPARE (credentials.accessToken, QStringLiteral ("fresh-key"));
  QCOMPARE (credentials.userId, QStringLiteral ("u-fresh"));
  // Nanosecond precision is trimmed to what Qt's ISO parser accepts.
  QCOMPARE (credentials.expiresAtMs,
            QDateTime::fromString (QStringLiteral ("2026-10-22T17:06:53.490Z"),
                                   Qt::ISODateWithMs).toMSecsSinceEpoch ());

  const GrokCredentials missing = CredentialStore::readGrokCredentials (
      dir.filePath (QStringLiteral ("none.json")));
  QVERIFY (!missing.present);
}

void
ProviderRegistryTest::antigravityCliDiscoveryHonorsEnvOverride ()
{
  const bool hadAgyBin = qEnvironmentVariableIsSet ("AGY_BIN");
  const QByteArray savedAgyBin = qgetenv ("AGY_BIN");
  auto restore = qScopeGuard ([&]() {
    if (hadAgyBin)
      {
        qputenv ("AGY_BIN", savedAgyBin);
      }
    else
      {
        qunsetenv ("AGY_BIN");
      }
  });

  QTemporaryDir dir;
  const QString script = dir.filePath (QStringLiteral ("agy"));
  writeFile (script, QStringLiteral ("#!/bin/sh\necho ok\n"));

  // Non-executable file is ignored.
  QVERIFY (QFile::setPermissions (script, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
  qputenv ("AGY_BIN", script.toUtf8 ());
  QVERIFY (CredentialStore::antigravityCliPath ().isEmpty ());
  QVERIFY (!DirectQuotaProvider::credentialsPresent (QStringLiteral ("antigravity")));

  // Executable override is detected.
  QVERIFY (QFile::setPermissions (
      script, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
  QCOMPARE (CredentialStore::antigravityCliPath (), script);
  QVERIFY (DirectQuotaProvider::credentialsPresent (QStringLiteral ("antigravity")));

  // Missing path disables detection.
  qputenv ("AGY_BIN", dir.filePath (QStringLiteral ("missing-agy")).toUtf8 ());
  QVERIFY (CredentialStore::antigravityCliPath ().isEmpty ());
}

// ---------------------------------------------------------------------------
// Parsers
// ---------------------------------------------------------------------------

void
ProviderRegistryTest::codexParserMapsWindowsAndPlan ()
{
  const QJsonObject root = parseJson (R"({
    "plan_type": "plus",
    "credits": {"has_credits": true, "unlimited": false, "balance": "12.5"},
    "rate_limit": {
      "primary_window": {"used_percent": 42.0, "limit_window_seconds": 18000,
                         "reset_at": 1790000000, "reset_after_seconds": 3600},
      "secondary_window": {"used_percent": 71.0, "limit_window_seconds": 604800,
                           "reset_at": 1790500000, "reset_after_seconds": 86400}
    }
  })");

  QuotaSnapshot templateSnapshot;
  templateSnapshot.providerId = QStringLiteral ("codex");
  templateSnapshot.providerName = QStringLiteral ("Codex / ChatGPT");

  const QuotaSnapshot snapshot = QuotaParsers::parseCodexUsage (root, templateSnapshot);
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  QCOMPARE (snapshot.fiveHourRemainingRatio, 0.58); // 1 - 42%
  QCOMPARE (snapshot.remainingRatio, 0.29);         // 1 - 71%
  QVERIFY (snapshot.message.contains (QStringLiteral ("plus")));
  QVERIFY (snapshot.message.contains (QStringLiteral ("12.5")));
  // Each window keeps its own reset time.
  QCOMPARE (snapshot.fiveHourResetAt.toSecsSinceEpoch (), qint64 (1790000000));
  QCOMPARE (snapshot.weeklyResetAt.toSecsSinceEpoch (), qint64 (1790500000));
  QCOMPARE (snapshot.resetAt.toSecsSinceEpoch (), qint64 (1790000000));
}

void
ProviderRegistryTest::codexParserSwapsWindowRolesByDuration ()
{
  // Weekly reported first, session second — roles must follow the durations.
  const QJsonObject root = parseJson (R"({
    "plan_type": "pro",
    "rate_limit": {
      "primary_window": {"used_percent": 60.0, "limit_window_seconds": 604800, "reset_at": 1790500000},
      "secondary_window": {"used_percent": 10.0, "limit_window_seconds": 18000, "reset_at": 1790000000}
    }
  })");

  QuotaSnapshot templateSnapshot;
  const QuotaSnapshot snapshot = QuotaParsers::parseCodexUsage (root, templateSnapshot);
  QCOMPARE (snapshot.remainingRatio, 0.4);
  QCOMPARE (snapshot.fiveHourRemainingRatio, 0.9);
  QCOMPARE (snapshot.fiveHourResetAt.toSecsSinceEpoch (), qint64 (1790000000));
  QCOMPARE (snapshot.weeklyResetAt.toSecsSinceEpoch (), qint64 (1790500000));
}

void
ProviderRegistryTest::codexParserRejectsEmptyRateLimit ()
{
  const QuotaSnapshot snapshot = QuotaParsers::parseCodexUsage (
      QJsonObject (), QuotaSnapshot ());
  QCOMPARE (snapshot.status, SnapshotStatus::ParseError);
}

void
ProviderRegistryTest::codexParserClassifiesLoneWindowByLength ()
{
  // A free plan reports only its weekly limit, as the primary window.
  const QuotaSnapshot weeklyOnly = QuotaParsers::parseCodexUsage (
      parseJson (R"({"rate_limit": {"primary_window": {"used_percent": 60.0, "limit_window_seconds": 604800, "reset_at": 1790500000}}})"),
      QuotaSnapshot ());
  QCOMPARE (weeklyOnly.status, SnapshotStatus::Ok);
  QCOMPARE (weeklyOnly.remainingRatio, 0.40);
  QVERIFY (weeklyOnly.fiveHourRemainingRatio < 0);
  QVERIFY (!weeklyOnly.fiveHourResetAt.isValid ());
  QCOMPARE (weeklyOnly.weeklyResetAt.toSecsSinceEpoch (), qint64 (1790500000));

  // A lone 5-hour window in the secondary slot is still the session ring.
  const QuotaSnapshot sessionOnly = QuotaParsers::parseCodexUsage (
      parseJson (R"({"rate_limit": {"secondary_window": {"used_percent": 25.0, "limit_window_seconds": 18000}}})"),
      QuotaSnapshot ());
  QCOMPARE (sessionOnly.fiveHourRemainingRatio, 0.75);
  QVERIFY (sessionOnly.remainingRatio < 0);
}

void
ProviderRegistryTest::claudeParserMapsWindows ()
{
  const QJsonObject root = parseJson (R"({
    "five_hour": {"utilization": 13.0, "resets_at": "2026-10-08T12:00:00.517301+00:00"},
    "seven_day": {"utilization": 6.0, "resets_at": "2026-10-13T03:00:00.517322+00:00"},
    "seven_day_opus": null
  })");
  const QuotaSnapshot snapshot = QuotaParsers::parseClaudeUsage (root, QuotaSnapshot ());
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  QCOMPARE (snapshot.fiveHourRemainingRatio, 0.87);
  QCOMPARE (snapshot.remainingRatio, 0.94);
  QCOMPARE (snapshot.fiveHourBalanceText, QStringLiteral ("87%"));
  // The 5-hour reset wins; microsecond fractions still parse.
  QCOMPARE (snapshot.resetAt.toUTC (),
            QDateTime (QDate (2026, 10, 8), QTime (12, 0, 0, 517), QTimeZone::utc ()));
  QCOMPARE (snapshot.fiveHourResetAt.toUTC (), snapshot.resetAt);
  QCOMPARE (snapshot.weeklyResetAt.toUTC (),
            QDateTime (QDate (2026, 10, 13), QTime (3, 0, 0, 517), QTimeZone::utc ()));

  // A window that has not started yet is null.
  const QuotaSnapshot weeklyOnly = QuotaParsers::parseClaudeUsage (
      parseJson (R"({"five_hour": null, "seven_day": {"utilization": 50, "resets_at": null}})"),
      QuotaSnapshot ());
  QCOMPARE (weeklyOnly.status, SnapshotStatus::Ok);
  QCOMPARE (weeklyOnly.remainingRatio, 0.5);
  QVERIFY (weeklyOnly.fiveHourRemainingRatio < 0);
  // Quota without a reset time is still a reading.
  QVERIFY (!weeklyOnly.fiveHourResetAt.isValid ());
  QVERIFY (!weeklyOnly.weeklyResetAt.isValid ());
}

void
ProviderRegistryTest::claudeParserRejectsEmptyReply ()
{
  const QuotaSnapshot snapshot = QuotaParsers::parseClaudeUsage (
      parseJson (R"({"five_hour": null, "seven_day": null})"), QuotaSnapshot ());
  QCOMPARE (snapshot.status, SnapshotStatus::ParseError);
}

void
ProviderRegistryTest::claudeDesktopHistoryUsesLatestSample ()
{
  const QJsonObject root = parseJson (R"({"version": 2, "samples": [
    {"t": 1791447489472, "org": "o", "u": {"fh": 40, "sd": 20}},
    {"t": 1791448388886, "org": "o", "u": {"fh": 13, "sd": 6}},
    {"t": 1791448400000, "org": "o", "u": {}}
  ]})");
  const QDateTime now = QDateTime::fromMSecsSinceEpoch (1791448500000, QTimeZone::utc ());
  const QuotaSnapshot snapshot = QuotaParsers::parseClaudeDesktopHistory (
      root, QuotaSnapshot (), now);
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  QCOMPARE (snapshot.fiveHourRemainingRatio, 0.87);
  QCOMPARE (snapshot.remainingRatio, 0.94);
  // updatedAt is when Desktop sampled, not when we read the file.
  QCOMPARE (snapshot.updatedAt.toMSecsSinceEpoch (), qint64 (1791448388886));
  QVERIFY (!snapshot.message.contains (QStringLiteral ("out of date")));

  const QuotaSnapshot empty = QuotaParsers::parseClaudeDesktopHistory (
      parseJson (R"({"version": 2, "samples": [{"t": 1, "u": {}}]})"),
      QuotaSnapshot (), now);
  QCOMPARE (empty.status, SnapshotStatus::ParseError);
}

void
ProviderRegistryTest::claudeDesktopHistoryFlagsStaleSample ()
{
  const QJsonObject root = parseJson (R"({"samples": [{"t": 1791448388886, "u": {"fh": 13}}]})");
  const QDateTime now = QDateTime::fromMSecsSinceEpoch (1791448388886 + 2 * 3600 * 1000,
                                                        QTimeZone::utc ());
  const QuotaSnapshot snapshot = QuotaParsers::parseClaudeDesktopHistory (
      root, QuotaSnapshot (), now);
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  QVERIFY (snapshot.message.contains (QStringLiteral ("out of date")));
  QVERIFY (snapshot.remainingRatio < 0);
}

void
ProviderRegistryTest::kimiParserMapsWeeklyAndSession ()
{
  const QJsonObject root = parseJson (R"({
    "usage": {"limit": "100", "used": "12", "resetTime": "2026-09-30T05:24:18.44Z"},
    "limits": [
      {"window": {"duration": 300, "timeUnit": "TIME_UNIT_MINUTE"},
       "detail": {"limit": "100", "remaining": "88", "resetTime": "2026-09-29T05:24:18.44Z"}}
    ]
  })");

  QuotaSnapshot templateSnapshot;
  const QuotaSnapshot snapshot = QuotaParsers::parseKimiUsages (root, templateSnapshot);
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  // Weekly: 12/100 used.
  QCOMPARE (snapshot.remainingRatio, 0.88);
  QCOMPARE (snapshot.used, 12.0);
  QCOMPARE (snapshot.total, 100.0);
  // Session window: 88 remaining of 100.
  QCOMPARE (snapshot.fiveHourRemainingRatio, 0.88);
  // Kimi dates both windows: usage is the weekly one, limits[] the session.
  QCOMPARE (snapshot.weeklyResetAt.toUTC (),
            QDateTime (QDate (2026, 9, 30), QTime (5, 24, 18, 440), QTimeZone::utc ()));
  QCOMPARE (snapshot.fiveHourResetAt.toUTC (),
            QDateTime (QDate (2026, 9, 29), QTime (5, 24, 18, 440), QTimeZone::utc ()));
}

void
ProviderRegistryTest::kimiParserHandlesStringNumbers ()
{
  const QJsonObject root = parseJson (R"({
    "usage": {"limit": 200, "remaining": 50}
  })");

  const QuotaSnapshot snapshot = QuotaParsers::parseKimiUsages (root, QuotaSnapshot ());
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  QCOMPARE (snapshot.remainingRatio, 0.25); // (200-50)/200 used
}

void
ProviderRegistryTest::grokParserMapsWeeklyCredits ()
{
  const QJsonObject root = parseJson (R"({
    "config": {
      "currentPeriod": {"type": "USAGE_PERIOD_TYPE_WEEKLY",
        "start": "2026-10-19T13:05:37.401+00:00",
        "end": "2026-10-26T13:05:37.401+00:00"},
      "creditUsagePercent": 26.0,
      "productUsage": [{"product": "GrokBot", "usagePercent": 23.0}],
      "isUnifiedBillingUser": true,
      "prepaidBalance": {"val": 0}
    }
  })");

  QuotaSnapshot templateSnapshot;
  templateSnapshot.providerId = QStringLiteral ("grok");
  const QuotaSnapshot snapshot = QuotaParsers::parseGrokBilling (root, templateSnapshot);
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  // Grok reports one weekly usage period; there is no 5-hour window.
  QCOMPARE (snapshot.remainingRatio, 0.74);
  QVERIFY (snapshot.fiveHourRemainingRatio < 0);
  QVERIFY (!snapshot.fiveHourResetAt.isValid ());
  QCOMPARE (snapshot.balanceText, QStringLiteral ("74%"));
  QCOMPARE (snapshot.resetAt.toUTC (),
            QDateTime::fromString (QStringLiteral ("2026-10-26T13:05:37.401+00:00"),
                                   Qt::ISODateWithMs).toUTC ());
  QCOMPARE (snapshot.weeklyResetAt.toUTC (), snapshot.resetAt);

  // A saturated reading clamps instead of going negative.
  const QuotaSnapshot capped = QuotaParsers::parseGrokBilling (
      parseJson (R"({"config": {"creditUsagePercent": 130}})"), QuotaSnapshot ());
  QCOMPARE (capped.status, SnapshotStatus::Ok);
  QCOMPARE (capped.remainingRatio, 0.0);
}

void
ProviderRegistryTest::grokParserRejectsEmptyReply ()
{
  const QuotaSnapshot snapshot = QuotaParsers::parseGrokBilling (
      parseJson (R"({"config": {"currentPeriod": {"type": "USAGE_PERIOD_TYPE_WEEKLY"}}})"),
      QuotaSnapshot ());
  QCOMPARE (snapshot.status, SnapshotStatus::ParseError);
  QVERIFY (!snapshot.message.isEmpty ());
}

void
ProviderRegistryTest::antigravityParserMapsPoolsAndWindows ()
{
  const QJsonObject root = parseJson (R"({
    "conversation_id": "",
    "status": "SUCCESS",
    "response": "Gemini Models\tWeekly Limit Remaining\t96%\t2026-11-14T02:40:30Z\nGemini Models\tFive Hour Limit Remaining\t95%\t2026-11-07T15:00:09Z\nClaude and GPT models\tWeekly Limit Remaining\t100%\t2026-11-14T11:01:57Z\nClaude and GPT models\tFive Hour Limit Remaining\t100%\t2026-11-07T16:01:57Z\n",
    "duration_seconds": 5.612,
    "num_turns": 0
  })");

  QuotaSnapshot templateSnapshot;
  templateSnapshot.providerId = QStringLiteral ("antigravity");
  const QuotaSnapshot snapshot
      = QuotaParsers::parseAntigravityUsage (root, templateSnapshot);
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  // Tightest pool across Gemini and Claude/GPT wins per window.
  QCOMPARE (snapshot.fiveHourRemainingRatio, 0.95);
  QCOMPARE (snapshot.fiveHourBalanceText, QStringLiteral ("95%"));
  QCOMPARE (snapshot.remainingRatio, 0.96);
  QCOMPARE (snapshot.balanceText, QStringLiteral ("96%"));
  QCOMPARE (snapshot.message, QStringLiteral ("Gemini Models"));
  // 5-hour reset wins over weekly reset.
  QCOMPARE (snapshot.resetAt.toUTC (),
            QDateTime::fromString (QStringLiteral ("2026-11-07T15:00:09Z"),
                                   Qt::ISODateWithMs).toUTC ());
  // The weekly reset is kept apart, from the tightest pool as well.
  QCOMPARE (snapshot.fiveHourResetAt.toUTC (), snapshot.resetAt);
  QCOMPARE (snapshot.weeklyResetAt.toUTC (),
            QDateTime::fromString (QStringLiteral ("2026-11-14T02:40:30Z"),
                                   Qt::ISODateWithMs).toUTC ());

  // If Claude/GPT pool is lower (including 0% exhausted), it takes precedence.
  const QJsonObject exhausted = parseJson (R"({
    "status": "SUCCESS",
    "response": "Gemini Models\tWeekly Limit Remaining\t80%\t2026-11-14T02:40:30Z\nGemini Models\tFive Hour Limit Remaining\t70%\t2026-11-07T15:00:09Z\nClaude and GPT models\tWeekly Limit Remaining\t40%\t2026-11-14T11:01:57Z\nClaude and GPT models\tFive Hour Limit Remaining\t0%\t2026-11-07T16:01:57Z\n"
  })");
  const QuotaSnapshot low = QuotaParsers::parseAntigravityUsage (exhausted, templateSnapshot);
  QCOMPARE (low.status, SnapshotStatus::Ok);
  QCOMPARE (low.fiveHourRemainingRatio, 0.0);
  QCOMPARE (low.fiveHourBalanceText, QStringLiteral ("0%"));
  QCOMPARE (low.remainingRatio, 0.40);
  QCOMPARE (low.balanceText, QStringLiteral ("40%"));
  QCOMPARE (low.message, QStringLiteral ("Claude and GPT models"));

  // Structured command.data.groups payload (real agy -p /usage output) is
  // preferred over the TSV response string.
  const QJsonObject structured = parseJson (R"({
    "status": "SUCCESS",
    "response": "",
    "command": {
      "name": "usage",
      "data": {
        "groups": [
          {
            "name": "Gemini Models",
            "buckets": [
              {"id": "gemini-weekly", "name": "Weekly Limit Remaining", "window": "weekly",
               "remaining_fraction": 0.90986, "reset_time": "2026-11-26T03:59:53Z"},
              {"id": "gemini-5h", "name": "Five Hour Limit Remaining", "window": "5h",
               "remaining_fraction": 0.74123, "reset_time": "2026-11-19T18:55:48Z"}
            ]
          },
          {
            "name": "Claude and GPT models",
            "buckets": [
              {"id": "3p-weekly", "name": "Weekly Limit Remaining", "window": "weekly",
               "remaining_fraction": 1.0, "reset_time": "2026-11-26T15:31:51Z"},
              {"id": "3p-5h", "name": "Five Hour Limit Remaining", "window": "5h",
               "remaining_fraction": 1.0, "reset_time": "2026-11-19T20:31:51Z"}
            ]
          }
        ]
      }
    }
  })");
  const QuotaSnapshot fromGroups
      = QuotaParsers::parseAntigravityUsage (structured, templateSnapshot);
  QCOMPARE (fromGroups.status, SnapshotStatus::Ok);
  QVERIFY (std::abs (fromGroups.fiveHourRemainingRatio - 0.74123) < 1e-4);
  QCOMPARE (fromGroups.fiveHourBalanceText, QStringLiteral ("74%"));
  QVERIFY (std::abs (fromGroups.remainingRatio - 0.90986) < 1e-4);
  QCOMPARE (fromGroups.balanceText, QStringLiteral ("91%"));
  QCOMPARE (fromGroups.message, QStringLiteral ("Gemini Models"));
  QCOMPARE (fromGroups.resetAt.toUTC (),
            QDateTime::fromString (QStringLiteral ("2026-11-19T18:55:48Z"),
                                   Qt::ISODateWithMs).toUTC ());
  QCOMPARE (fromGroups.weeklyResetAt.toUTC (),
            QDateTime::fromString (QStringLiteral ("2026-11-26T03:59:53Z"),
                                   Qt::ISODateWithMs).toUTC ());
}

void
ProviderRegistryTest::antigravityParserToleratesPoolsWithoutResetTime ()
{
  // A pool that has not been touched yet reports no reset_time (live agy
  // output); the dated pool still supplies both resets.
  const QJsonObject mixed = parseJson (R"({
    "status": "SUCCESS",
    "command": {"data": {"groups": [
      {"name": "Gemini Models", "buckets": [
        {"id": "gemini-weekly", "window": "weekly", "remaining_fraction": 0.306,
         "reset_time": "2026-12-13T00:00:10Z"},
        {"id": "gemini-5h", "window": "5h", "remaining_fraction": 0.859,
         "reset_time": "2026-12-10T11:34:10Z"}]},
      {"name": "Claude and GPT models", "buckets": [
        {"id": "3p-weekly", "window": "weekly", "remaining_fraction": 1},
        {"id": "3p-5h", "window": "5h", "remaining_fraction": 1}]}
    ]}}
  })");
  const QuotaSnapshot snapshot = QuotaParsers::parseAntigravityUsage (
      mixed, QuotaSnapshot ());
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  QCOMPARE (snapshot.fiveHourResetAt.toUTC (),
            QDateTime::fromString (QStringLiteral ("2026-12-10T11:34:10Z"),
                                   Qt::ISODateWithMs).toUTC ());
  QCOMPARE (snapshot.weeklyResetAt.toUTC (),
            QDateTime::fromString (QStringLiteral ("2026-12-13T00:00:10Z"),
                                   Qt::ISODateWithMs).toUTC ());

  // Only untouched pools: the quota reads fine, the resets stay unknown.
  const QJsonObject fresh = parseJson (R"({
    "status": "SUCCESS",
    "command": {"data": {"groups": [
      {"name": "Claude and GPT models", "buckets": [
        {"id": "3p-weekly", "window": "weekly", "remaining_fraction": 1},
        {"id": "3p-5h", "window": "5h", "remaining_fraction": 1}]}
    ]}}
  })");
  const QuotaSnapshot untouched = QuotaParsers::parseAntigravityUsage (
      fresh, QuotaSnapshot ());
  QCOMPARE (untouched.status, SnapshotStatus::Ok);
  QCOMPARE (untouched.fiveHourRemainingRatio, 1.0);
  QCOMPARE (untouched.remainingRatio, 1.0);
  QVERIFY (!untouched.fiveHourResetAt.isValid ());
  QVERIFY (!untouched.weeklyResetAt.isValid ());
  QVERIFY (!untouched.resetAt.isValid ());
}

void
ProviderRegistryTest::antigravityParserRejectsFailureAndEmptyResponse ()
{
  const QuotaSnapshot authFail = QuotaParsers::parseAntigravityUsage (
      parseJson (R"({"status": "ERROR", "error": "Please sign in to Antigravity first."})"),
      QuotaSnapshot ());
  QCOMPARE (authFail.status, SnapshotStatus::AuthError);
  QVERIFY (authFail.message.contains (QStringLiteral ("agy")));

  const QuotaSnapshot genericFail = QuotaParsers::parseAntigravityUsage (
      parseJson (R"({"status": "ERROR", "error": "backend unavailable"})"),
      QuotaSnapshot ());
  QCOMPARE (genericFail.status, SnapshotStatus::ParseError);
  QVERIFY (genericFail.message.contains (QStringLiteral ("backend unavailable")));

  const QuotaSnapshot empty = QuotaParsers::parseAntigravityUsage (
      parseJson (R"({"status": "SUCCESS", "response": ""})"),
      QuotaSnapshot ());
  QCOMPARE (empty.status, SnapshotStatus::ParseError);
  QVERIFY (!empty.message.isEmpty ());
}

void
ProviderRegistryTest::glmParserMapsUnitWindows ()
{
  const QJsonObject root = parseJson (R"({
    "success": true,
    "data": {
      "level": "pro",
      "limits": [
        {"type": "TOKENS_LIMIT", "unit": 3, "number": 5, "percentage": 12,
         "usage": 100, "currentValue": 12, "nextResetTime": 1758800000000},
        {"type": "TOKENS_LIMIT", "unit": 6, "number": 1, "percentage": 40,
         "usage": 100, "currentValue": 40, "nextResetTime": 1759400000000},
        {"type": "TIME_LIMIT", "unit": 5, "number": 1, "percentage": 3}
      ]
    }
  })");

  QuotaSnapshot templateSnapshot;
  const QuotaSnapshot snapshot = QuotaParsers::parseGlmQuotaLimit (root, templateSnapshot);
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  // 5-hour window (unit 3 × 5 hours = 300 min): 12% used.
  QCOMPARE (snapshot.fiveHourRemainingRatio, 0.88);
  // Weekly window (unit 6): 40% used.
  QCOMPARE (snapshot.remainingRatio, 0.60);
  QCOMPARE (snapshot.used, 40.0);
  QCOMPARE (snapshot.total, 100.0);
  QCOMPARE (snapshot.unit, QStringLiteral ("requests"));
  QVERIFY (snapshot.message.contains (QStringLiteral ("pro")));
  QCOMPARE (snapshot.resetAt.toMSecsSinceEpoch (), qint64 (1758800000000));
  QCOMPARE (snapshot.fiveHourResetAt.toMSecsSinceEpoch (), qint64 (1758800000000));
  QCOMPARE (snapshot.weeklyResetAt.toMSecsSinceEpoch (), qint64 (1759400000000));
}

void
ProviderRegistryTest::glmParserRejectsFailedReply ()
{
  // Zhipu answers 200 with success:false for a bad key — that is an auth
  // failure, not a parse problem.
  const QJsonObject authRoot = parseJson (
      R"({"success": false, "code": 401, "msg": "token expired or incorrect"})");
  const QuotaSnapshot authSnapshot = QuotaParsers::parseGlmQuotaLimit (
      authRoot, QuotaSnapshot ());
  QCOMPARE (authSnapshot.status, SnapshotStatus::AuthError);

  const QJsonObject otherRoot = parseJson (
      R"({"success": false, "code": 500, "msg": "server busy"})");
  const QuotaSnapshot otherSnapshot = QuotaParsers::parseGlmQuotaLimit (
      otherRoot, QuotaSnapshot ());
  QCOMPARE (otherSnapshot.status, SnapshotStatus::ParseError);
  QVERIFY (otherSnapshot.message.contains (QStringLiteral ("server busy")));
}

void
ProviderRegistryTest::glmParserClassifiesLoneWindowByLength ()
{
  const QuotaSnapshot sessionOnly = QuotaParsers::parseGlmQuotaLimit (
      parseJson (R"({"success": true, "data": {"limits": [{"type": "TOKENS_LIMIT", "unit": 3, "number": 5, "percentage": 30}]}})"),
      QuotaSnapshot ());
  QCOMPARE (sessionOnly.status, SnapshotStatus::Ok);
  QCOMPARE (sessionOnly.fiveHourRemainingRatio, 0.70);
  QVERIFY (sessionOnly.remainingRatio < 0);

  const QuotaSnapshot weeklyOnly = QuotaParsers::parseGlmQuotaLimit (
      parseJson (R"({"success": true, "data": {"limits": [{"type": "TOKENS_LIMIT", "unit": 6, "number": 1, "percentage": 20}]}})"),
      QuotaSnapshot ());
  QCOMPARE (weeklyOnly.remainingRatio, 0.80);
  QVERIFY (weeklyOnly.fiveHourRemainingRatio < 0);
}

void
ProviderRegistryTest::minimaxParserMapsGeneralBucket ()
{
  const QJsonObject root = parseJson (R"({
    "model_remains": [
      {"model_name": "general",
       "start_time": 1790000000, "end_time": 1790018000,
       "current_interval_remaining_percent": 25, "current_interval_status": 1,
       "current_interval_total_count": 0,
       "weekly_start_time": 1789900000, "weekly_end_time": 1790500000,
       "current_weekly_remaining_percent": 60, "current_weekly_status": 1},
      {"model_name": "video",
       "current_interval_remaining_percent": 90, "current_interval_status": 1,
       "current_weekly_remaining_percent": 95, "current_weekly_status": 1}
    ],
    "base_resp": {"status_code": 0, "status_msg": "success"}
  })");

  QuotaSnapshot templateSnapshot;
  const QuotaSnapshot snapshot = QuotaParsers::parseMinimaxRemains (root, templateSnapshot);
  QCOMPARE (snapshot.status, SnapshotStatus::Ok);
  // Session: 25% remaining; weekly: 60% remaining — read from "general".
  QCOMPARE (snapshot.fiveHourRemainingRatio, 0.25);
  QCOMPARE (snapshot.remainingRatio, 0.60);
  QCOMPARE (snapshot.resetAt.toSecsSinceEpoch (), qint64 (1790018000));
  QCOMPARE (snapshot.fiveHourResetAt.toSecsSinceEpoch (), qint64 (1790018000));
  QCOMPARE (snapshot.weeklyResetAt.toSecsSinceEpoch (), qint64 (1790500000));
}

void
ProviderRegistryTest::minimaxParserTreats1004AsAuthError ()
{
  const QJsonObject root = parseJson (R"({
    "model_remains": [],
    "base_resp": {"status_code": 1004, "status_msg": "invalid api key"}
  })");
  const QuotaSnapshot snapshot = QuotaParsers::parseMinimaxRemains (root, QuotaSnapshot ());
  QCOMPARE (snapshot.status, SnapshotStatus::AuthError);
  QVERIFY (!snapshot.message.isEmpty ());
}

void
ProviderRegistryTest::minimaxParserRejectsMissingPercentages ()
{
  // Metered windows without their percentage are unknown, not "100% left".
  const QuotaSnapshot countsOnly = QuotaParsers::parseMinimaxRemains (
      parseJson (R"({"model_remains": [{"model_name": "general", "current_interval_total_count": 1500, "current_interval_usage_count": 300}], "base_resp": {"status_code": 0}})"),
      QuotaSnapshot ());
  QCOMPARE (countsOnly.status, SnapshotStatus::ParseError);
  QVERIFY (countsOnly.remainingRatio < 0);
  QVERIFY (countsOnly.fiveHourRemainingRatio < 0);

  const QuotaSnapshot unlimited = QuotaParsers::parseMinimaxRemains (
      parseJson (R"({"model_remains": [{"model_name": "general", "current_interval_status": 3, "current_weekly_status": 3}], "base_resp": {"status_code": 0}})"),
      QuotaSnapshot ());
  QCOMPARE (unlimited.status, SnapshotStatus::Ok);
  QCOMPARE (unlimited.message, QStringLiteral ("Unlimited"));
}

void
ProviderRegistryTest::epochHelperAdaptsSecondsAndMilliseconds ()
{
  QCOMPARE (QuotaParsers::epochToDateTime (1790000000).toSecsSinceEpoch (),
            qint64 (1790000000));
  QCOMPARE (QuotaParsers::epochToDateTime (1758800000000).toMSecsSinceEpoch (),
            qint64 (1758800000000));
  QVERIFY (!QuotaParsers::epochToDateTime (0).isValid ());
}

void
ProviderRegistryTest::usedPercentHelperClamps ()
{
  QCOMPARE (QuotaParsers::usedPercentToRemainingRatio (0.0), 1.0);
  QCOMPARE (QuotaParsers::usedPercentToRemainingRatio (100.0), 0.0);
  QCOMPARE (QuotaParsers::usedPercentToRemainingRatio (150.0), 0.0);
  QCOMPARE (QuotaParsers::usedPercentToRemainingRatio (-5.0), -1.0);
  QCOMPARE (QuotaParsers::usedPercentToRemainingRatio (42.0), 0.58);
}

void
ProviderRegistryTest::jwtExpiryDecodesPayload ()
{
  const QByteArray payload = QByteArrayLiteral ("{\"exp\":1893456000}");
  const QString jwt = QStringLiteral ("header.")
      + QString::fromLatin1 (payload.toBase64 (QByteArray::Base64UrlEncoding))
      + QStringLiteral (".signature");
  QCOMPARE (QuotaParsers::jwtExpirySeconds (jwt), qint64 (1893456000));
  QCOMPARE (QuotaParsers::jwtExpirySeconds (QStringLiteral ("junk")), qint64 (0));
}

// ---------------------------------------------------------------------------
// Codex token write-back
// ---------------------------------------------------------------------------

void
ProviderRegistryTest::codexTokenWriteBackPreservesFieldsAndPermissions ()
{
  QTemporaryDir dir;
  const QString path = dir.filePath (QStringLiteral ("auth.json"));
  writeFile (path, R"({
    "OPENAI_API_KEY": null,
    "auth_mode": "chatgpt",
    "last_refresh": "2026-09-01T00:00:00Z",
    "tokens": {
      "access_token": "old-at", "refresh_token": "old-rt",
      "id_token": "old-it", "account_id": "acc"
    }
  })");

  QVERIFY (DirectQuotaProvider::writeCodexTokensBack (
      path, QStringLiteral ("new-at"), QString (),
      QStringLiteral ("new-rt")));

  QFile authFile (path);
  QVERIFY (authFile.open (QIODevice::ReadOnly));
  const QJsonObject root = QJsonDocument::fromJson (authFile.readAll ()).object ();
  const QJsonObject tokens = root.value (QStringLiteral ("tokens")).toObject ();
  QCOMPARE (tokens.value (QStringLiteral ("access_token")).toString (),
            QStringLiteral ("new-at"));
  QCOMPARE (tokens.value (QStringLiteral ("refresh_token")).toString (),
            QStringLiteral ("new-rt"));
  // An empty id_token keeps the previous one; other fields survive untouched.
  QCOMPARE (tokens.value (QStringLiteral ("id_token")).toString (),
            QStringLiteral ("old-it"));
  QCOMPARE (tokens.value (QStringLiteral ("account_id")).toString (),
            QStringLiteral ("acc"));
  QCOMPARE (root.value (QStringLiteral ("auth_mode")).toString (),
            QStringLiteral ("chatgpt"));
  QVERIFY (!root.value (QStringLiteral ("last_refresh")).toString ().isEmpty ());

  const QFileDevice::Permissions permissions = QFileInfo (path).permissions ();
  // On Linux the owner bits are mirrored as user bits; group/other stay empty.
  QCOMPARE (permissions, QFileDevice::Permissions (
      QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser
      | QFileDevice::WriteUser));
}

// ---------------------------------------------------------------------------
// Model: entries, manual accounts, persistence
// ---------------------------------------------------------------------------

void
ProviderRegistryTest::refreshExposesBusyStateAndCompletionTime ()
{
  resetPersistence ();
  // Claude Desktop's sample file answers synchronously, without network.
  QVERIFY (QDir (m_sandbox->path ()).mkpath (QStringLiteral ("Claude")));
  writeFile (CredentialStore::claudeDesktopUsagePath (),
             QStringLiteral (R"({"samples": [{"t": %1, "u": {"fh": 20, "sd": 10}}]})")
                 .arg (QDateTime::currentMSecsSinceEpoch ()));

  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) { return id == QStringLiteral ("claude"); });
  QVERIFY (!model.refreshing ());
  QVERIFY (!model.lastRefreshAt ().isValid ());
  QCOMPARE (model.snapshots ().first ().toMap ().value (QStringLiteral ("refreshing")).toBool (),
            false);

  QList<bool> seen;
  connect (&model, &CodingPlanModel::refreshingChanged, &model,
           [&model, &seen]() { seen.append (model.refreshing ()); });
  model.refreshAll ();

  // It went busy, then idle, and stamped the completion time.
  QCOMPARE (seen, (QList<bool>{ true, false }));
  QVERIFY (!model.refreshing ());
  QVERIFY (model.lastRefreshAt ().isValid ());
  const QVariantMap snapshot = model.snapshots ().first ().toMap ();
  QCOMPARE (snapshot.value (QStringLiteral ("refreshing")).toBool (), false);
  QCOMPARE (snapshot.value (QStringLiteral ("status")).toString (), QStringLiteral ("ok"));
  QCOMPARE (snapshot.value (QStringLiteral ("fiveHourRemainingRatio")).toDouble (), 0.8);

  QFile::remove (CredentialStore::claudeDesktopUsagePath ());
}

void
ProviderRegistryTest::syncRefreshBatchEmitsSnapshotsOnce ()
{
  resetPersistence ();
  // Set up two visible entries that both settle synchronously during
  // startRequests(): Claude Desktop's sample file (ok) and an expired Kimi
  // CLI credential (auth_error).
  QVERIFY (QDir (m_sandbox->path ()).mkpath (QStringLiteral ("Claude")));
  writeFile (CredentialStore::claudeDesktopUsagePath (),
             QStringLiteral (R"({"samples": [{"t": %1, "u": {"fh": 20, "sd": 10}}]})")
                 .arg (QDateTime::currentMSecsSinceEpoch ()));

  const bool hadKimiHome = qEnvironmentVariableIsSet ("KIMI_CODE_HOME");
  const QByteArray savedKimiHome = qgetenv ("KIMI_CODE_HOME");
  const QString kimiDir = m_sandbox->filePath (QStringLiteral ("kimi-sync"));
  QVERIFY (QDir (kimiDir).mkpath (QStringLiteral ("credentials")));
  writeFile (kimiDir + QStringLiteral ("/credentials/kimi-code.json"),
             QStringLiteral (R"({"access_token": "expired-token", "expires_at": 1000})"));
  qputenv ("KIMI_CODE_HOME", kimiDir.toUtf8 ());
  auto restore = qScopeGuard ([&]() {
    QFile::remove (CredentialStore::claudeDesktopUsagePath ());
    if (hadKimiHome)
      {
        qputenv ("KIMI_CODE_HOME", savedKimiHome);
      }
    else
      {
        qunsetenv ("KIMI_CODE_HOME");
      }
  });

  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("claude") || id == QStringLiteral ("kimi-code");
  });

  QSignalSpy snapshotsSpy (&model, &CodingPlanModel::snapshotsChanged);
  model.refreshAll ();

  // Start + two synchronous replies coalesce into one notification instead
  // of three consecutive UI refreshes.
  QCOMPARE (snapshotsSpy.count (), 1);
  QVERIFY (!model.refreshing ());
  QCOMPARE (model.snapshots ().size (), 2);
  QCOMPARE (model.snapshots ().at (0).toMap ().value (QStringLiteral ("status")).toString (),
            QStringLiteral ("ok"));
  QCOMPARE (model.snapshots ().at (1).toMap ().value (QStringLiteral ("status")).toString (),
            QStringLiteral ("auth_error"));
}

void
ProviderRegistryTest::hiddenEntriesSkippedDuringRefreshAndNotify ()
{
  resetPersistence ();
  QVERIFY (QDir (m_sandbox->path ()).mkpath (QStringLiteral ("Claude")));
  writeFile (CredentialStore::claudeDesktopUsagePath (),
             QStringLiteral (R"({"samples": [{"t": %1, "u": {"fh": 25, "sd": 15}}]})")
                 .arg (QDateTime::currentMSecsSinceEpoch ()));
  auto cleanup = qScopeGuard ([]() {
    QFile::remove (CredentialStore::claudeDesktopUsagePath ());
  });

  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("claude");
  });
  model.setEntryVisible (QStringLiteral ("claude"), false);

  QSignalSpy snapshotsSpy (&model, &CodingPlanModel::snapshotsChanged);
  QSignalSpy refreshingSpy (&model, &CodingPlanModel::refreshingChanged);
  model.refreshAll ();

  // A hidden plan is not polled (by refreshAll or refreshProvider) and does
  // not wake the UI.
  QCOMPARE (snapshotsSpy.count (), 0);
  QCOMPARE (refreshingSpy.count (), 0);
  QVERIFY (!model.lastRefreshAt ().isValid ());

  model.refreshProvider (QStringLiteral ("claude"));
  QCOMPARE (snapshotsSpy.count (), 0);
  QCOMPARE (refreshingSpy.count (), 0);
  QVERIFY (!model.lastRefreshAt ().isValid ());

  // Direct test-seam updates and late in-flight replies stay quiet for hidden
  // plans as well, while still updating persisted state.
  QVariantMap injected;
  injected.insert (QStringLiteral ("remainingRatio"), 0.5);
  model.applyQuotaResult (QStringLiteral ("claude"), injected);
  QCOMPARE (snapshotsSpy.count (), 0);
  QCOMPARE (model.snapshots ().at (0).toMap ()
                .value (QStringLiteral ("remainingRatio")).toDouble (),
            0.5);

  QVERIFY (QMetaObject::invokeMethod (&model, "onRefreshFailed", Qt::DirectConnection,
                                      Q_ARG (QString, QStringLiteral ("claude")),
                                      Q_ARG (QString, QStringLiteral ("transient")),
                                      Q_ARG (SnapshotStatus, SnapshotStatus::NetworkError)));
  QCOMPARE (snapshotsSpy.count (), 0);

  // Switching the plan back on while auto-refresh is active pulls a fresh
  // reading immediately in one coalesced notification.
  model.startAutoRefresh ();
  snapshotsSpy.clear ();
  model.setEntryVisible (QStringLiteral ("claude"), true);
  QCOMPARE (snapshotsSpy.count (), 1);
  QCOMPARE (model.snapshots ().at (0).toMap ().value (QStringLiteral ("status")).toString (),
            QStringLiteral ("ok"));
  QCOMPARE (model.snapshots ().at (0).toMap ()
                .value (QStringLiteral ("fiveHourRemainingRatio")).toDouble (),
            0.75);
}

void
ProviderRegistryTest::entryVisibilityDefaultsOnAndPersists ()
{
  resetPersistence ();
  {
    CodingPlanModel model;
    model.setCredentialProbe ([](const QString &id) {
      return id == QStringLiteral ("codex");
    });

    // Every plan is visible until switched off.
    QCOMPARE (model.snapshots ().at (0).toMap ()
                  .value (QStringLiteral ("visible")).toBool (),
              true);

    QSignalSpy spy (&model, &CodingPlanModel::snapshotsChanged);
    model.setEntryVisible (QStringLiteral ("codex"), false);
    QCOMPARE (model.snapshots ().at (0).toMap ()
                  .value (QStringLiteral ("visible")).toBool (),
              false);
    QVERIFY (spy.count () >= 1);

    // Same-value writes stay quiet.
    const int count = spy.count ();
    model.setEntryVisible (QStringLiteral ("codex"), false);
    QCOMPARE (spy.count (), count);
  }

  // The hidden state survives a model restart.
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });
  QCOMPARE (model.snapshots ().at (0).toMap ()
                .value (QStringLiteral ("visible")).toBool (),
            false);

  model.setEntryVisible (QStringLiteral ("codex"), true);
  QCOMPARE (model.snapshots ().at (0).toMap ()
                .value (QStringLiteral ("visible")).toBool (),
            true);
}

void
ProviderRegistryTest::entryVisibilityPrunedWhenEntryRemoved ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &) { return false; });
  model.addAccount (QStringLiteral ("glm-coding"), QString (),
                    QStringLiteral ("sk-test-key"));
  const QString entryId = model.snapshots ().at (0).toMap ()
      .value (QStringLiteral ("entryId")).toString ();
  model.setEntryVisible (entryId, false);

  QSettings settings (QStringLiteral ("deepin"),
                      QStringLiteral ("dde-shell-coding-plan"));
  QVERIFY (settings.value (QStringLiteral ("hiddenEntries")).toStringList ()
           .contains (entryId));

  model.removeAccount (entryId);
  QVERIFY (!settings.value (QStringLiteral ("hiddenEntries")).toStringList ()
           .contains (entryId));
}

void
ProviderRegistryTest::autoEntriesFollowCredentialProbe ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex") || id == QStringLiteral ("glm-coding");
  });

  const QVariantList snapshots = model.snapshots ();
  QCOMPARE (snapshots.size (), 2);
  QCOMPARE (snapshots.at (0).toMap ().value (QStringLiteral ("entryId")).toString (),
            QStringLiteral ("codex"));
  QCOMPARE (snapshots.at (1).toMap ().value (QStringLiteral ("entryId")).toString (),
            QStringLiteral ("glm-coding"));

  model.setCredentialProbe ([](const QString &) { return false; });
  QCOMPARE (model.snapshots ().size (), 0);
  QVERIFY (!model.hasSubscriptions ());
}

void
ProviderRegistryTest::manualAccountRoundTrip ()
{
  resetPersistence ();
  QString entryId;
  {
    CodingPlanModel model;
    model.setCredentialProbe ([](const QString &) { return false; });
    model.addAccount (QStringLiteral ("minimax"), QStringLiteral ("工作号"),
                      QStringLiteral ("sk-cp-test"));

    const QVariantList snapshots = model.snapshots ();
    QCOMPARE (snapshots.size (), 1);
    const QVariantMap snapshot = snapshots.at (0).toMap ();
    entryId = snapshot.value (QStringLiteral ("entryId")).toString ();
    QVERIFY (entryId.startsWith (QStringLiteral ("manual:")));
    QCOMPARE (snapshot.value (QStringLiteral ("label")).toString (),
              QStringLiteral ("工作号"));
    QCOMPARE (snapshot.value (QStringLiteral ("source")).toString (),
              QStringLiteral ("manual"));
  }

  // A fresh model restores the manual account from persistence.
  {
    CodingPlanModel model;
    model.setCredentialProbe ([](const QString &) { return false; });
    const QVariantList snapshots = model.snapshots ();
    QCOMPARE (snapshots.size (), 1);
    QCOMPARE (snapshots.at (0).toMap ().value (QStringLiteral ("entryId")).toString (),
              entryId);

    model.removeAccount (entryId);
    QCOMPARE (model.snapshots ().size (), 0);
  }

  {
    CodingPlanModel model;
    model.setCredentialProbe ([](const QString &) { return false; });
    QCOMPARE (model.snapshots ().size (), 0);
  }
}

void
ProviderRegistryTest::manualAccountsSupportDuplicatesPerVendor ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &) { return false; });
  model.addAccount (QStringLiteral ("minimax"), QStringLiteral ("号1"),
                    QStringLiteral ("sk-one"));
  model.addAccount (QStringLiteral ("minimax"), QStringLiteral ("号2"),
                    QStringLiteral ("sk-two"));
  model.addAccount (QStringLiteral ("kimi-code"), QString (),
                    QStringLiteral ("kimi-key"));

  QCOMPARE (model.snapshots ().size (), 3);
  QStringList labels;
  for (const QVariant &value : model.snapshots ())
    {
      labels.append (value.toMap ().value (QStringLiteral ("label")).toString ());
    }
  QVERIFY (labels.contains (QStringLiteral ("号1")));
  QVERIFY (labels.contains (QStringLiteral ("号2")));
  QVERIFY (labels.contains (QStringLiteral ("Kimi Code"))); // default label
}

void
ProviderRegistryTest::providerKeyStoreIsOwnerOnly ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &) { return false; });
  model.addAccount (QStringLiteral ("minimax"), QStringLiteral ("perm"),
                    QStringLiteral ("sk-perm"));

  const QString keyStore = QStandardPaths::writableLocation (
      QStandardPaths::GenericConfigLocation)
      + QStringLiteral ("/dde-shell-coding-plan/provider-keys.json");
  QVERIFY (QFile::exists (keyStore));
  QCOMPARE (QFileInfo (keyStore).permissions (),
            QFileDevice::Permissions (
                QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ReadUser | QFileDevice::WriteUser));
}

void
ProviderRegistryTest::legacySnapshotsMigrateToAutoEntries ()
{
  resetPersistence ();
  // Extension-era persistence: no entryId, providerId doubles as identity.
  const QJsonArray legacy = [&]() {
    QJsonObject object;
    object.insert (QStringLiteral ("providerId"), QStringLiteral ("codex"));
    object.insert (QStringLiteral ("source"), QStringLiteral ("browser_ext"));
    object.insert (QStringLiteral ("status"), QStringLiteral ("ok"));
    object.insert (QStringLiteral ("remainingRatio"), 0.5);
    object.insert (QStringLiteral ("fiveHourRemainingRatio"), 0.25);
    QJsonArray array;
    array.append (object);
    return array;
  }();
  QSettings settings (QStringLiteral ("deepin"),
                      QStringLiteral ("dde-shell-coding-plan"));
  settings.setValue (QStringLiteral ("snapshots"),
                     QJsonDocument (legacy).toJson (QJsonDocument::Compact));
  settings.sync ();

  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });
  const QVariantList snapshots = model.snapshots ();
  QCOMPARE (snapshots.size (), 1);
  const QVariantMap snapshot = snapshots.at (0).toMap ();
  QCOMPARE (snapshot.value (QStringLiteral ("entryId")).toString (),
            QStringLiteral ("codex"));
  QCOMPARE (snapshot.value (QStringLiteral ("remainingRatio")).toDouble (), 0.5);
  QCOMPARE (snapshot.value (QStringLiteral ("fiveHourRemainingRatio")).toDouble (), 0.25);
}

void
ProviderRegistryTest::modelTooltipUsesFiveHourQuota ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });

  QVariantMap result;
  result.insert (QStringLiteral ("remainingRatio"), 0.75);
  result.insert (QStringLiteral ("fiveHourRemainingRatio"), 0.40);
  model.applyQuotaResult (QStringLiteral ("codex"), result);

  const QString tooltip = model.tooltipText ();
  QVERIFY (tooltip.contains (QStringLiteral ("Codex / ChatGPT: 40%")));
  QVERIFY (!tooltip.contains (QStringLiteral ("Codex / ChatGPT: 75%")));
}

void
ProviderRegistryTest::modelTooltipFallsBackToWeeklyQuota ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });

  QVariantMap result;
  result.insert (QStringLiteral ("remainingRatio"), 0.75);
  model.applyQuotaResult (QStringLiteral ("codex"), result);

  const QString tooltip = model.tooltipText ();
  QVERIFY (tooltip.contains (QStringLiteral ("Codex / ChatGPT: 75%")));
}

void
ProviderRegistryTest::refreshFailureKeepsRecentGoodSnapshot ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });

  QVariantMap result;
  result.insert (QStringLiteral ("remainingRatio"), 0.75);
  model.applyQuotaResult (QStringLiteral ("codex"), result);

  QVERIFY (QMetaObject::invokeMethod (&model, "onRefreshFailed", Qt::DirectConnection,
                                      Q_ARG (QString, QStringLiteral ("codex")),
                                      Q_ARG (QString, QStringLiteral ("网络中断")),
                                      Q_ARG (SnapshotStatus, SnapshotStatus::NetworkError)));

  const QVariantMap snapshot = model.snapshots ().at (0).toMap ();
  QCOMPARE (snapshot.value (QStringLiteral ("remainingRatio")).toDouble (), 0.75);
  QCOMPARE (snapshot.value (QStringLiteral ("message")).toString (),
            QStringLiteral ("网络中断"));
}

void
ProviderRegistryTest::refreshFailureReplacesStaleSnapshot ()
{
  resetPersistence ();
  {
    CodingPlanModel model;
    model.setCredentialProbe ([](const QString &id) {
      return id == QStringLiteral ("codex");
    });

    QVariantMap result;
    result.insert (QStringLiteral ("remainingRatio"), 0.75);
    model.applyQuotaResult (QStringLiteral ("codex"), result);
  }

  // Age the persisted snapshot beyond the 30-minute keep window, then let a
  // fresh model load it before the failure arrives.
  QSettings settings (QStringLiteral ("deepin"),
                      QStringLiteral ("dde-shell-coding-plan"));
  const QByteArray raw = settings.value (QStringLiteral ("snapshots")).toByteArray ();
  QJsonArray array = QJsonDocument::fromJson (raw).array ();
  QJsonObject object = array.at (0).toObject ();
  object.insert (QStringLiteral ("updatedAt"),
                 QDateTime::currentDateTimeUtc ().addSecs (-3600).toString (Qt::ISODate));
  array.replace (0, object);
  settings.setValue (QStringLiteral ("snapshots"),
                     QJsonDocument (array).toJson (QJsonDocument::Compact));
  settings.sync ();

  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });

  QVERIFY (QMetaObject::invokeMethod (&model, "onRefreshFailed", Qt::DirectConnection,
                                      Q_ARG (QString, QStringLiteral ("codex")),
                                      Q_ARG (QString, QStringLiteral ("认证失效")),
                                      Q_ARG (SnapshotStatus, SnapshotStatus::AuthError)));

  const QVariantMap snapshot = model.snapshots ().at (0).toMap ();
  QCOMPARE (snapshot.value (QStringLiteral ("status")).toString (),
            QStringLiteral ("auth_error"));
  QCOMPARE (snapshot.value (QStringLiteral ("message")).toString (),
            QStringLiteral ("认证失效"));
  QVERIFY (snapshot.value (QStringLiteral ("remainingRatio")).toDouble () < 0);
}

void
ProviderRegistryTest::refreshFailureKeepWindowDoesNotSlide ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });

  QVariantMap result;
  result.insert (QStringLiteral ("remainingRatio"), 0.75);
  model.applyQuotaResult (QStringLiteral ("codex"), result);
  const QString goodAt = model.snapshots ().at (0).toMap ()
                             .value (QStringLiteral ("updatedAt")).toString ();

  QTest::qWait (1100);
  QVERIFY (QMetaObject::invokeMethod (&model, "onRefreshFailed", Qt::DirectConnection,
                                      Q_ARG (QString, QStringLiteral ("codex")),
                                      Q_ARG (QString, QStringLiteral ("网络中断")),
                                      Q_ARG (SnapshotStatus, SnapshotStatus::NetworkError)));

  // The kept snapshot still dates from the last success, so repeated
  // failures cannot extend the 30-minute keep window forever.
  const QVariantMap snapshot = model.snapshots ().at (0).toMap ();
  QCOMPARE (snapshot.value (QStringLiteral ("remainingRatio")).toDouble (), 0.75);
  QCOMPARE (snapshot.value (QStringLiteral ("updatedAt")).toString (), goodAt);
}

void
ProviderRegistryTest::authFailureIsNeverMaskedByStaleSnapshot ()
{
  resetPersistence ();
  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });

  QVariantMap result;
  result.insert (QStringLiteral ("remainingRatio"), 0.75);
  model.applyQuotaResult (QStringLiteral ("codex"), result);

  QVERIFY (QMetaObject::invokeMethod (&model, "onRefreshFailed", Qt::DirectConnection,
                                      Q_ARG (QString, QStringLiteral ("codex")),
                                      Q_ARG (QString, QStringLiteral ("认证失效")),
                                      Q_ARG (SnapshotStatus, SnapshotStatus::AuthError)));

  const QVariantMap snapshot = model.snapshots ().at (0).toMap ();
  QCOMPARE (snapshot.value (QStringLiteral ("status")).toString (),
            QStringLiteral ("auth_error"));
  QVERIFY (snapshot.value (QStringLiteral ("remainingRatio")).toDouble () < 0);
}

void
ProviderRegistryTest::snapshotsPersistResetAndCounts ()
{
  resetPersistence ();
  QuotaSnapshot parsed;
  parsed.providerId = QStringLiteral ("codex");
  parsed.status = SnapshotStatus::Ok;
  parsed.remainingRatio = 0.6;
  parsed.used = 40;
  parsed.total = 100;
  parsed.unit = QStringLiteral ("次");
  parsed.resetAt = QDateTime::fromSecsSinceEpoch (1790500000, QTimeZone::UTC);
  parsed.fiveHourResetAt = QDateTime::fromSecsSinceEpoch (1790000000, QTimeZone::UTC);
  parsed.weeklyResetAt = parsed.resetAt;
  parsed.updatedAt = QDateTime::currentDateTimeUtc ();
  {
    CodingPlanModel model;
    model.setCredentialProbe ([](const QString &id) {
      return id == QStringLiteral ("codex");
    });
    QVERIFY (QMetaObject::invokeMethod (&model, "onRefreshCompleted", Qt::DirectConnection,
                                        Q_ARG (QString, QStringLiteral ("codex")),
                                        Q_ARG (QuotaSnapshot, parsed)));
  }

  CodingPlanModel model;
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });
  const QVariantMap snapshot = model.snapshots ().at (0).toMap ();
  QCOMPARE (snapshot.value (QStringLiteral ("used")).toDouble (), 40.0);
  QCOMPARE (snapshot.value (QStringLiteral ("total")).toDouble (), 100.0);
  QCOMPARE (snapshot.value (QStringLiteral ("unit")).toString (), QStringLiteral ("次"));
  QCOMPARE (QDateTime::fromString (snapshot.value (QStringLiteral ("resetAt")).toString (),
                                   Qt::ISODate).toSecsSinceEpoch (),
            qint64 (1790500000));
  QCOMPARE (QDateTime::fromString (
                snapshot.value (QStringLiteral ("fiveHourResetAt")).toString (),
                Qt::ISODate).toSecsSinceEpoch (),
            qint64 (1790000000));
  QCOMPARE (QDateTime::fromString (
                snapshot.value (QStringLiteral ("weeklyResetAt")).toString (),
                Qt::ISODate).toSecsSinceEpoch (),
            qint64 (1790500000));
}

void
ProviderRegistryTest::modelAutoRefreshIsCppSide ()
{
  const QString header = readFile (QStringLiteral (SOURCE_DIR "/src/codingplanmodel.h"));
  QVERIFY (header.contains (QStringLiteral ("startAutoRefresh")));
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  QVERIFY (source.contains (QStringLiteral ("kRequestTimeoutMs = 30000")));
}

void
ProviderRegistryTest::autoRefreshBacksOffUntilQuotaChanges ()
{
  resetPersistence ();
  CodingPlanModel model;
  // No entries: ticks issue no network requests.
  model.setCredentialProbe ([](const QString &) { return false; });
  const auto tick = [&model]() {
    QVERIFY (QMetaObject::invokeMethod (&model, "onAutoRefreshTick",
                                        Qt::DirectConnection));
  };

  model.startAutoRefresh ();
  QCOMPARE (model.autoRefreshIntervalMs (), 60 * 1000);

  // Quiet rounds: 1.5, 2, 2.5 … minutes, capped at 5.
  const QList<int> expected = { 90, 120, 150, 180, 210, 240, 270, 300, 300 };
  for (const int seconds : expected)
    {
      tick ();
      QCOMPARE (model.autoRefreshIntervalMs (), seconds * 1000);
    }

  // A quota movement snaps back to one minute.
  model.setCredentialProbe ([](const QString &id) {
    return id == QStringLiteral ("codex");
  });
  QVariantMap result;
  result.insert (QStringLiteral ("remainingRatio"), 0.5);
  model.applyQuotaResult (QStringLiteral ("codex"), result);
  model.setCredentialProbe ([](const QString &) { return false; });
  tick ();
  QCOMPARE (model.autoRefreshIntervalMs (), 60 * 1000);

  // An unchanged reading counts as quiet again.
  tick ();
  QCOMPARE (model.autoRefreshIntervalMs (), 90 * 1000);
}

// ---------------------------------------------------------------------------
// Panel / build structure contracts
// ---------------------------------------------------------------------------

void
ProviderRegistryTest::panelQmlLeftClickOpensStatusPopup ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  QVERIFY (qml.contains (QStringLiteral ("TapHandler")));
  QVERIFY (qml.contains (QStringLiteral ("acceptedButtons: Qt.LeftButton")));
  QVERIFY (qml.contains (QStringLiteral ("popup.open()")));
  QVERIFY (!qml.contains (QStringLiteral ("import QtWebEngine")));
  QVERIFY (!qml.contains (QStringLiteral ("WebEngineView")));
}

void
ProviderRegistryTest::panelQmlHasAccountManagement ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  // Adding accounts moved to the settings dialog; removal stays per card and
  // targets that card's own entry.
  QVERIFY (qml.contains (QStringLiteral ("removeAccount(card.snapshot.entryId)")));
  QVERIFY (qml.contains (QStringLiteral ("Refresh All")));
  QVERIFY (qml.contains (QStringLiteral ("Applet.showSettings")));
  // Refreshing is visible: a spinning header action whose accessible name is
  // "Refresh All", a per-card status, and the last refresh time.
  QVERIFY (qml.contains (QStringLiteral ("Accessible.name: qsTr(\"Refresh All\")")));
  QVERIFY (qml.contains (QStringLiteral ("Applet.quota.refreshing")));
  QVERIFY (qml.contains (QStringLiteral ("snapshot.refreshing")));
  QVERIFY (qml.contains (QStringLiteral ("Refreshing…")));
  QVERIFY (qml.contains (QStringLiteral ("Applet.quota.lastRefreshAt")));
  QVERIFY (qml.contains (QStringLiteral ("cardStatusText(card.snapshot)")));
  QVERIFY (qml.contains (QStringLiteral ("No logged-in coding CLI detected")));
}

void
ProviderRegistryTest::panelQmlHasContextMenuSettings ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  // Right-click on the taskbar item is the main settings entry.
  QVERIFY (qml.contains (QStringLiteral ("import Qt.labs.platform 1.1 as LP")));
  QVERIFY (qml.contains (QStringLiteral ("acceptedButtons: Qt.RightButton")));
  QVERIFY (qml.contains (QStringLiteral ("LP.Menu")));
  // The popup keeps a secondary entry: an icon-only gear button.
  QVERIFY (qml.contains (QStringLiteral ("kind: \"settings\"")));
  QVERIFY (qml.contains (QStringLiteral ("Accessible.name: qsTr(\"Settings\")")));
  QVERIFY (qml.contains (QStringLiteral ("Applet.showSettings")));
}

void
ProviderRegistryTest::panelQmlRingCountFollowsPerPlanVisibility ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  QVERIFY (qml.contains (QStringLiteral ("taskbarSnapshots")));
  QVERIFY (qml.contains (QStringLiteral ("s.visible !== false")));
  QVERIFY (qml.contains (QStringLiteral ("root.taskbarSnapshots[index]")));
  // Both taskbar rings and popup cards use the count-driven model so a
  // snapshot update edits delegates in place instead of destroying and
  // rebuilding every card on each provider reply.
  QCOMPARE (qml.count (QStringLiteral ("model: root.visibleRingCount")), 2);
  QVERIFY (!qml.contains (QStringLiteral ("model: root.taskbarSnapshots")));
  QVERIFY (!qml.contains (QStringLiteral ("model: root.quotaSnapshots")));
}

void
ProviderRegistryTest::settingsPanelUsesDtkSettings ()
{
  // The dialog is a DTK DSettingsDialog with one group per feature; both
  // options are custom widgets over the model, so nothing is stored inside
  // DSettings itself (per-plan visibility persists in the model's
  // QSettings instead).
  const QString source =
      readFile (QStringLiteral (SOURCE_DIR "/src/codingplansettings.cpp"));
  QVERIFY (source.contains (QStringLiteral ("DSettingsDialog")));
  QVERIFY (source.contains (QStringLiteral ("Show Plans")));
  QVERIFY (source.contains (
      QStringLiteral ("Plans switched on are shown on the taskbar")));
  QVERIFY (source.contains (QStringLiteral ("Add Plan")));
  QVERIFY (source.contains (QStringLiteral ("codingplan-planlist")));
  QVERIFY (source.contains (QStringLiteral ("PlanVisibilityWidget")));
  QVERIFY (source.contains (QStringLiteral ("DSwitchButton")));
  QVERIFY (source.contains (QStringLiteral ("setEntryVisible")));
  QVERIFY (source.contains (QStringLiteral ("deleteLater ()")));
  QVERIFY (!source.contains (QStringLiteral ("delete item->widget ()")));
  QVERIFY (!source.contains (QStringLiteral ("QSettingBackend")));
  // The DTK-owned "Restore Defaults" button is hidden; setResetVisible only
  // works on the existing button, so it must follow updateSettings.
  QVERIFY (source.indexOf (QStringLiteral ("updateSettings (QByteArrayLiteral"))
           < source.indexOf (QStringLiteral ("setResetVisible (false)")));

  const QString applet =
      readFile (QStringLiteral (SOURCE_DIR "/src/codingplanapplet.cpp"));
  QVERIFY (applet.contains (QStringLiteral ("showSettings")));

  const QString header =
      readFile (QStringLiteral (SOURCE_DIR "/src/codingplanmodel.h"));
  QVERIFY (header.contains (QStringLiteral ("setEntryVisible")));

  const QString cmake = readFile (QStringLiteral (SOURCE_DIR "/CMakeLists.txt"));
  QVERIFY (cmake.contains (QStringLiteral ("Dtk6::Widget")));
}

void
ProviderRegistryTest::settingsPanelOwnsAccountAdding ()
{
  // Manual account adding lives in the settings dialog custom widget, not
  // in the taskbar popup.
  const QString source =
      readFile (QStringLiteral (SOURCE_DIR "/src/codingplansettings.cpp"));
  QVERIFY (source.contains (QStringLiteral ("ManualAccountsWidget")));
  QVERIFY (source.contains (QStringLiteral ("manualCapableProviders")));
  QVERIFY (source.contains (QStringLiteral ("addAccount")));
  QVERIFY (source.contains (QStringLiteral ("removeAccount")));
  QVERIFY (source.contains (QStringLiteral ("codingplan-accounts")));
  // The wordy hints were dropped.
  QVERIFY (!source.contains (QStringLiteral ("No need to add")));
  QVERIFY (!source.contains (QStringLiteral ("Manually added accounts")));

  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  QVERIFY (!qml.contains (QStringLiteral ("addAccountForm")));
  QVERIFY (!qml.contains (QStringLiteral ("vendorBox")));
}

void
ProviderRegistryTest::userFacingStringsAreTranslationReady ()
{
  // Sources carry English text wrapped in tr()/qsTr(); the Chinese lives in
  // the zh_CN catalog. Raw CJK inside string literals means a hardcoded
  // string snuck back in. Comments may legitimately mention the Chinese
  // group names, so strip them before matching.
  const QRegularExpression lineComment ("//[^\\n]*");
  const QRegularExpression cjkInLiteral ("\"[^\"]*[\\x{4e00}-\\x{9fff}][^\"]*\"");
  const QStringList sources = {
    QStringLiteral (SOURCE_DIR "/package/main.qml"),
    QStringLiteral (SOURCE_DIR "/src/codingplanapplet.cpp"),
    QStringLiteral (SOURCE_DIR "/src/codingplansettings.cpp"),
    QStringLiteral (SOURCE_DIR "/src/codingplanmodel.cpp"),
    QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"),
    QStringLiteral (SOURCE_DIR "/src/quota_parsers.cpp"),
  };
  for (const QString &path : sources)
    {
      const QString source =
          readFile (path).replace (lineComment, QString ());
      QVERIFY2 (!cjkInLiteral.match (source).hasMatch (),
                qPrintable (QStringLiteral ("hardcoded CJK string in %1").arg (path)));
    }

  // The zh_CN catalog carries the shipped Chinese UI text.
  const QString ts = readFile (
      QStringLiteral (SOURCE_DIR "/translations/org.deepin.ds.coding-plan_zh_CN.ts"));
  QVERIFY (ts.contains (QStringLiteral ("<source>Settings</source>")));
  QVERIFY (ts.contains (QStringLiteral ("<translation>设置</translation>")));
  QVERIFY (ts.contains (QStringLiteral ("<translation>显示 Plan</translation>")));
  QVERIFY (ts.contains (QStringLiteral ("<translation>添加 Plan</translation>")));
  QVERIFY (!ts.contains (QStringLiteral ("unfinished")));

  // And the build ships the catalogs the dde-shell loader expects.
  const QString cmake = readFile (QStringLiteral (SOURCE_DIR "/CMakeLists.txt"));
  QVERIFY (cmake.contains (QStringLiteral ("LinguistTools")));
  QVERIFY (cmake.contains (QStringLiteral ("ds_handle_package_translation")));
  QVERIFY (cmake.contains (QStringLiteral ("src/quota_parsers.cpp")));
}

void
ProviderRegistryTest::panelQmlHasNoExtensionPairingUi ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  QVERIFY (!qml.contains (QStringLiteral ("extensionConnected")));
  QVERIFY (!qml.contains (QStringLiteral ("extensionToken")));
  QVERIFY (!qml.contains (QStringLiteral ("配对")));
  QVERIFY (!qml.contains (QStringLiteral ("浏览器扩展")));

  const QString header = readFile (QStringLiteral (SOURCE_DIR "/src/codingplanmodel.h"));
  QVERIFY (!header.contains (QStringLiteral ("extensionConnected")));
  QVERIFY (!header.contains (QStringLiteral ("extensionToken")));
  QVERIFY (!header.contains (QStringLiteral ("setBrowserExtResult")));
  QVERIFY (!header.contains (QStringLiteral ("WebSocketServer")));
}

void
ProviderRegistryTest::panelQmlPopupStatusTextStaysLean ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  // Quota capacity stays in the card as one meter per window: a figure over
  // a pill bar. The text below is lean: update time, or for failed entries a
  // one-line reason.
  QVERIFY (qml.contains (QStringLiteral ("component PlanMeter: ColumnLayout")));
  QVERIFY (qml.contains (QStringLiteral ("component PillBar: Item")));
  QVERIFY (qml.contains (QStringLiteral ("qsTr(\"5-hour quota\")")));
  QVERIFY (qml.contains (QStringLiteral ("qsTr(\"Weekly quota\")")));
  QVERIFY (qml.contains (QStringLiteral ("fiveHourQuotaPercent")));
  QVERIFY (qml.contains (QStringLiteral ("Cannot update: %1")));
  QVERIFY (!qml.contains (QStringLiteral ("parts.join")));
  // The stock progress bar with text crammed inside is gone.
  QVERIFY (!qml.contains (QStringLiteral ("ProgressBar")));
}

void
ProviderRegistryTest::panelQmlShowsResetTimes ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  // Each meter ends with its reset time in local time, right-aligned on the
  // figure line; a vendor that reports none leaves that end empty.
  QVERIFY (qml.contains (
      QStringLiteral ("resetText: root.resetText(card.snapshot.fiveHourResetAt)")));
  QVERIFY (qml.contains (
      QStringLiteral ("resetText: root.resetText(card.snapshot.weeklyResetAt)")));
  QVERIFY (qml.contains (QStringLiteral ("resets at %1")));
  QVERIFY (qml.contains (QStringLiteral ("root.formatTime(resetAt, false)")));
}

void
ProviderRegistryTest::panelQmlPopupMatchesTaskbarTones ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  // A meter shares the ring's severity palette and thresholds, so a plan
  // reads the same on the taskbar and in the popup.
  QVERIFY (qml.contains (QStringLiteral ("function toneFor(ratio)")));
  QVERIFY (qml.contains (QStringLiteral ("ratio < 0.10")));
  QVERIFY (qml.contains (QStringLiteral ("ratio <= 0.30")));
  QVERIFY (qml.contains (QStringLiteral ("tone: root.severityColor(meter.tone)")));
  QVERIFY (qml.contains (QStringLiteral ("color: root.toneTextColor(meter.tone)")));

  // Neutrals follow the light/dark theme rather than hardcoded grey.
  const QStringList themed = { QStringLiteral ("textPrimary"),
                               QStringLiteral ("textSecondary"),
                               QStringLiteral ("textMuted"),
                               QStringLiteral ("cardColor"),
                               QStringLiteral ("trackColor") };
  for (const QString &name : themed)
    {
      QVERIFY2 (qml.contains (QStringLiteral ("readonly property color %1: "
                                              "root.isDarkTheme ?")
                                  .arg (name)),
                qPrintable (name));
    }

  // A window without a reading shows no meter instead of an empty bar.
  QVERIFY (qml.contains (QStringLiteral ("function hasReading(ratio, balanceText)")));
  QVERIFY (qml.contains (QStringLiteral (
      "visible: root.hasReading(card.snapshot.fiveHourRemainingRatio, "
      "card.snapshot.fiveHourBalanceText)")));
}

void
ProviderRegistryTest::panelQmlPopupDrawsItsOwnLineIcons ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  // Popup actions use one inlined line-icon set on the popup palette, not
  // theme icons whose look and color vary with the icon theme.
  QVERIFY (qml.contains (QStringLiteral ("component LineIcon: Image")));
  QVERIFY (qml.contains (QStringLiteral ("data:image/svg+xml;base64,")));
  const QStringList kinds = { QStringLiteral ("refresh"), QStringLiteral ("settings"),
                              QStringLiteral ("close"),   QStringLiteral ("console"),
                              QStringLiteral ("warning") };
  for (const QString &kind : kinds)
    {
      QVERIFY2 (qml.contains (QStringLiteral ("\"%1\": [").arg (kind)),
                qPrintable (kind));
    }
  // The icon data comes from lucide, whose notices travel with it.
  QVERIFY (qml.contains (QStringLiteral ("ISC License")));
  QVERIFY (qml.contains (QStringLiteral ("The MIT License (MIT)")));

  // Icon-only actions keep an accessible name.
  QVERIFY (qml.contains (QStringLiteral ("Accessible.role: Accessible.Button")));
  QVERIFY (qml.contains (
      QStringLiteral ("Accessible.name: qsTr(\"Open usage console\")")));
  QVERIFY (qml.contains (
      QStringLiteral ("Accessible.name: qsTr(\"Remove account\")")));
}

void
ProviderRegistryTest::panelQmlPopupScrollsWhenTooTall ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  // Many plans no longer run off the screen: the popup caps at the screen
  // height minus the taskbar and scrolls what does not fit.
  QVERIFY (qml.contains (
      QStringLiteral ("height: Math.min(popupContent.implicitHeight, maxHeight)")));
  QVERIFY (qml.contains (QStringLiteral ("Screen.height")));
  QVERIFY (qml.contains (QStringLiteral ("contentItem: Flickable")));
  QVERIFY (qml.contains (QStringLiteral ("policy: ScrollBar.AsNeeded")));
}

void
ProviderRegistryTest::panelQmlDockWidgetUsesOneFiveHourRingPerProvider ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  QVERIFY (qml.contains (QStringLiteral ("visibleRingCount")));
  QVERIFY (qml.contains (QStringLiteral ("root.providerInitial(parent.snapshot)")));
  // Claude and Codex would both be "C"; Claude shows "A".
  QVERIFY (qml.contains (QStringLiteral ("\"claude\": \"A\"")));
  // Grok and GLM Coding would both be "G"; Grok shows xAI's "X".
  QVERIFY (qml.contains (QStringLiteral ("\"grok\": \"X\"")));
  // Antigravity and Claude would both be "A"; Antigravity shows "Y" (from agy).
  QVERIFY (qml.contains (QStringLiteral ("\"antigravity\": \"Y\"")));
}

void
ProviderRegistryTest::panelQmlUsesCircularProviderIcons ()
{
  const QString qml = readFile (QStringLiteral (SOURCE_DIR "/package/main.qml"));
  QVERIFY (qml.contains (QStringLiteral ("providerIconUrl")));
  QVERIFY (qml.contains (QStringLiteral ("Qt.resolvedUrl(root.providerIcons[snapshot.providerId])")));
  QVERIFY (qml.contains (QStringLiteral ("id: providerIcon")));

  // Every built-in provider ships a circular transparent-corner PNG icon that
  // QML maps via providerIcons and falls back to providerInitial on failure.
  const ProviderRegistry registry = ProviderRegistry::createDefault ();
  for (const QString &id : registry.providerIds ())
    {
      const QString relPath = QStringLiteral ("icons/%1.png").arg (id);
      QVERIFY2 (qml.contains (relPath), qPrintable (relPath));

      const QString fullPath = QStringLiteral (SOURCE_DIR "/package/") + relPath;
      QVERIFY2 (QFile::exists (fullPath), qPrintable (fullPath));

      const QImage img (fullPath);
      QVERIFY2 (!img.isNull (), qPrintable (fullPath));
      QCOMPARE (img.width (), img.height ());
      QVERIFY (img.width () >= 64);
      QVERIFY (img.hasAlphaChannel ());
      // Corners sit outside the circular badge and must stay transparent.
      QCOMPARE (qAlpha (img.pixel (0, 0)), 0);
      QCOMPARE (qAlpha (img.pixel (img.width () - 1, 0)), 0);
      QCOMPARE (qAlpha (img.pixel (0, img.height () - 1)), 0);
      QCOMPARE (qAlpha (img.pixel (img.width () - 1, img.height () - 1)), 0);
      // Center of the circular badge must be opaque.
      QCOMPARE (qAlpha (img.pixel (img.width () / 2, img.height () / 2)), 255);
    }
}

void
ProviderRegistryTest::cmakeUsesQtNetworkWithoutWebSockets ()
{
  const QString cmake = readFile (QStringLiteral (SOURCE_DIR "/CMakeLists.txt"));
  QVERIFY (cmake.contains (QStringLiteral ("Qt6 REQUIRED COMPONENTS Core Gui Network")));
  QVERIFY (!cmake.contains (QStringLiteral ("WebSockets")));
  QVERIFY (!cmake.contains (QStringLiteral ("websocket_server")));
  QVERIFY (!cmake.contains (QStringLiteral ("browser_ext_provider")));
  QVERIFY (cmake.contains (QStringLiteral ("credential_store")));
  QVERIFY (cmake.contains (QStringLiteral ("quota_parsers")));
  QVERIFY (cmake.contains (QStringLiteral ("direct_quota_provider")));
  QVERIFY (!QFile::exists (QStringLiteral (SOURCE_DIR "/src/websocket_server.h")));
  QVERIFY (!QFile::exists (QStringLiteral (SOURCE_DIR "/src/browser_ext_provider.h")));
  QVERIFY (!QDir (QStringLiteral (SOURCE_DIR "/extension")).exists ());
}

void
ProviderRegistryTest::directProviderUsesOfficialEndpoints ()
{
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  QVERIFY (source.contains (QStringLiteral (
      "https://chatgpt.com/backend-api/wham/usage")));
  QVERIFY (source.contains (QStringLiteral ("https://auth.openai.com/oauth/token")));
  QVERIFY (source.contains (QStringLiteral ("app_EMoamEEZ73f0CkXaXp7hrann")));
  QVERIFY (source.contains (QStringLiteral ("https://api.kimi.com/coding/v1/usages")));
  QVERIFY (source.contains (QStringLiteral ("https://api.anthropic.com/api/oauth/usage")));
  QVERIFY (source.contains (QStringLiteral ("oauth-2025-04-20")));
  QVERIFY (source.contains (QStringLiteral ("/api/monitor/usage/quota/limit")));
  QVERIFY (source.contains (QStringLiteral (
      "https://api.minimaxi.com/v1/token_plan/remains")));
  QVERIFY (source.contains (QStringLiteral (
      "https://cli-chat-proxy.grok.com/v1/billing?format=credits")));
}

void
ProviderRegistryTest::directProviderSendsCodexCliIdentity ()
{
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  QVERIFY (source.contains (QStringLiteral ("codex_cli_rs")));
  QVERIFY (source.contains (QStringLiteral ("chatgpt-account-id")));
  QVERIFY (source.contains (QStringLiteral ("OpenAI-Beta")));
  QVERIFY (source.contains (QStringLiteral ("originator")));
}

void
ProviderRegistryTest::kimiPolicyIsReadOnly ()
{
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  // The Kimi CLI owns token refresh; the applet only asks the user to rerun it.
  QVERIFY (source.contains (QStringLiteral ("run the kimi CLI once to refresh")));
  const QString kimiFetch = source.mid (source.indexOf (QStringLiteral ("fetchKimi")),
                                        source.indexOf (QStringLiteral ("fetchGlm"))
                                            - source.indexOf (QStringLiteral ("fetchKimi")));
  QVERIFY (!kimiFetch.contains (QStringLiteral ("write")));
}

void
ProviderRegistryTest::claudePolicyIsReadOnly ()
{
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  // Claude Code owns its OAuth tokens; never refresh or write them.
  QVERIFY (source.contains (QStringLiteral ("run claude once to refresh")));
  const int start = source.indexOf (QStringLiteral ("DirectQuotaProvider::fetchClaude"));
  const int end = source.indexOf (QStringLiteral ("DirectQuotaProvider::fetchKimi"));
  QVERIFY (start > 0 && end > start);
  const QString claudeFetch = source.mid (start, end - start);
  QVERIFY (!claudeFetch.contains (QStringLiteral ("write")));
  QVERIFY (!claudeFetch.contains (QStringLiteral ("Verb::Post")));
  QVERIFY (!claudeFetch.contains (QStringLiteral ("refreshToken")));
}

void
ProviderRegistryTest::grokPolicyIsReadOnly ()
{
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  // The Grok CLI owns its OAuth refresh (the refresh token rotates); an
  // expired access token only asks the user to rerun the CLI.
  QVERIFY (source.contains (QStringLiteral ("run grok once to refresh")));
  const int start = source.indexOf (QStringLiteral ("DirectQuotaProvider::fetchGrok"));
  const int end = source.indexOf (QStringLiteral ("DirectQuotaProvider::fetchGlm"));
  QVERIFY (start > 0 && end > start);
  const QString grokFetch = source.mid (start, end - start);
  QVERIFY (!grokFetch.contains (QStringLiteral ("write")));
  QVERIFY (!grokFetch.contains (QStringLiteral ("Verb::Post")));
  QVERIFY (!grokFetch.contains (QStringLiteral ("refreshToken")));
}

void
ProviderRegistryTest::directProviderFailsOverToFullGlmUrl ()
{
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  QVERIFY (source.contains (QStringLiteral ("kGlmFailoverRoot = \"https://api.z.ai\"")));
  // The failover keeps the quota path instead of hitting the bare host.
  QVERIFY (source.contains (QStringLiteral ("failoverRoot + QString::fromLatin1 (kGlmQuotaPath)")));
  // Timeouts count as unreachable and may fail over too.
  QVERIFY (source.contains (QStringLiteral ("if (timedOut")));
}

void
ProviderRegistryTest::directProviderAvoidsByteArrayLiteralOnPointers ()
{
  // QByteArrayLiteral uses sizeof(arg) - 1; passing a const char* constant
  // silently truncates long values (like anthropic-beta) or appends NUL bytes
  // (triggering Qt's "HTTP header value contained illegal character(s)").
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  const QRegularExpression nonLiteral (
      QStringLiteral ("QByteArrayLiteral\\s*\\(\\s*[^\"]"));
  QVERIFY2 (!nonLiteral.match (source).hasMatch (),
            "QByteArrayLiteral must only wrap string literals, not pointer constants");
}

void
ProviderRegistryTest::directProviderGuardsCodexTokenRotation ()
{
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  QVERIFY (source.contains (QStringLiteral ("if (!writeCodexTokensBack (")));
  QVERIFY (source.contains (QStringLiteral ("authInfo.isWritable ()")));
  // A rejected refresh token (400 invalid_grant) is an auth failure.
  QVERIFY (source.contains (QStringLiteral ("oauthRefresh && httpStatus >= 400")));

  const QString header = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.h"));
  QVERIFY (header.contains (QStringLiteral ("m_inFlight")));
}

void
ProviderRegistryTest::directProviderClearsInFlightOnSyncFailure ()
{
  DirectQuotaProvider provider;
  QSignalSpy failed (&provider, &DirectQuotaProvider::refreshFailed);
  QuotaRequest request;
  request.entryId = QStringLiteral ("manual:test");
  request.providerId = QStringLiteral ("minimax");
  request.manual = true;
  // No key: fails synchronously, and must not leave the entry marked pending.
  provider.refreshEntry (request);
  provider.refreshEntry (request);
  QCOMPARE (failed.count (), 2);
}

void
ProviderRegistryTest::systemProxyParsesGSettingsManualAndDeepinSchemas ()
{
  const QString gnomeOutput = QString::fromUtf8 (R"(
org.gnome.system.proxy autoconfig-url ''
org.gnome.system.proxy ignore-hosts ['localhost', '127.0.0.1', '192.168.0.0/16', '::1', '*.local']
org.gnome.system.proxy mode 'manual'
org.gnome.system.proxy use-same-proxy true
org.gnome.system.proxy.http authentication-password 'p\'ass'
org.gnome.system.proxy.http authentication-user 'alice'
org.gnome.system.proxy.http enabled false
org.gnome.system.proxy.http host '127.0.0.1'
org.gnome.system.proxy.http port 7890
org.gnome.system.proxy.http use-authentication true
org.gnome.system.proxy.https host '127.0.0.1'
org.gnome.system.proxy.https port 7891
org.gnome.system.proxy.socks host '127.0.0.1'
org.gnome.system.proxy.socks port 7892
)");
  const SystemProxy::GSettingsProxyConfig cfg
      = SystemProxy::parseGSettingsOutput (gnomeOutput);
  QCOMPARE (cfg.mode, QStringLiteral ("manual"));
  QCOMPARE (cfg.useSameProxy, true);
  QCOMPARE (cfg.ignoreHosts,
            QStringList ({ QStringLiteral ("localhost"), QStringLiteral ("127.0.0.1"),
                           QStringLiteral ("192.168.0.0/16"), QStringLiteral ("::1"),
                           QStringLiteral ("*.local") }));
  QCOMPARE (cfg.http.host, QStringLiteral ("127.0.0.1"));
  QCOMPARE (cfg.http.port, quint16 (7890));
  QCOMPARE (cfg.http.useAuth, true);
  QCOMPARE (cfg.http.user, QStringLiteral ("alice"));
  QCOMPARE (cfg.http.password, QStringLiteral ("p'ass"));
  QCOMPARE (cfg.https.port, quint16 (7891));
  QCOMPARE (cfg.socks.port, quint16 (7892));

  // Deepin wrapper schema + empty typed GVariant array.
  const QString deepinOutput = QString::fromUtf8 (R"(
com.deepin.wrap.gnome.system.proxy ignore-hosts @as []
com.deepin.wrap.gnome.system.proxy mode 'manual'
com.deepin.wrap.gnome.system.proxy use-same-proxy false
com.deepin.wrap.gnome.system.proxy.socks host '127.0.0.1'
com.deepin.wrap.gnome.system.proxy.socks port 1080
)");
  const SystemProxy::GSettingsProxyConfig deepinCfg
      = SystemProxy::parseGSettingsOutput (deepinOutput);
  QCOMPARE (deepinCfg.mode, QStringLiteral ("manual"));
  QCOMPARE (deepinCfg.useSameProxy, false);
  QVERIFY (deepinCfg.ignoreHosts.isEmpty ());
  QVERIFY (!deepinCfg.http.isValid ());
  QVERIFY (!deepinCfg.https.isValid ());
  QCOMPARE (deepinCfg.socks.host, QStringLiteral ("127.0.0.1"));
  QCOMPARE (deepinCfg.socks.port, quint16 (1080));
}

void
ProviderRegistryTest::systemProxyResolvesBySchemeAndIgnoreList ()
{
  SystemProxy::GSettingsProxyConfig cfg;
  cfg.mode = QStringLiteral ("none");
  cfg.http.host = QStringLiteral ("127.0.0.1");
  cfg.http.port = 7890;

  const QNetworkProxyQuery httpsQuery (QUrl (QStringLiteral ("https://chatgpt.com/backend-api/wham/usage")));
  const QNetworkProxyQuery httpQuery (QUrl (QStringLiteral ("http://example.com/")));

  // Mode "none" always returns NoProxy.
  QCOMPARE (SystemProxy::resolveFromConfig (httpsQuery, cfg).first ().type (),
            QNetworkProxy::NoProxy);

  // Manual + use-same-proxy uses HTTP proxy (with auth) for HTTPS too.
  cfg.mode = QStringLiteral ("manual");
  cfg.useSameProxy = true;
  cfg.http.useAuth = true;
  cfg.http.user = QStringLiteral ("bob");
  cfg.http.password = QStringLiteral ("secret");
  cfg.https.host = QStringLiteral ("127.0.0.1");
  cfg.https.port = 8443;
  cfg.socks.host = QStringLiteral ("127.0.0.1");
  cfg.socks.port = 1080;
  cfg.ignoreHosts = { QStringLiteral ("localhost"), QStringLiteral ("127.0.0.1"),
                      QStringLiteral ("192.168.0.0/16"), QStringLiteral ("::1"),
                      QStringLiteral ("*.local"), QStringLiteral ("<local>") };

  const QList<QNetworkProxy> sameProxies
      = SystemProxy::resolveFromConfig (httpsQuery, cfg);
  QCOMPARE (sameProxies.size (), 1);
  QCOMPARE (sameProxies.first ().type (), QNetworkProxy::HttpProxy);
  QCOMPARE (sameProxies.first ().hostName (), QStringLiteral ("127.0.0.1"));
  QCOMPARE (sameProxies.first ().port (), quint16 (7890));
  QCOMPARE (sameProxies.first ().user (), QStringLiteral ("bob"));
  QCOMPARE (sameProxies.first ().password (), QStringLiteral ("secret"));

  // Separate proxies per scheme when use-same-proxy is false.
  cfg.useSameProxy = false;
  QCOMPARE (SystemProxy::resolveFromConfig (httpsQuery, cfg).first ().port (),
            quint16 (8443));
  QCOMPARE (SystemProxy::resolveFromConfig (httpQuery, cfg).first ().port (),
            quint16 (7890));

  // Falls back to SOCKS5 when HTTPS proxy is unset.
  cfg.https = {};
  const QNetworkProxy socksFallback
      = SystemProxy::resolveFromConfig (httpsQuery, cfg).first ();
  QCOMPARE (socksFallback.type (), QNetworkProxy::Socks5Proxy);
  QCOMPARE (socksFallback.port (), quint16 (1080));

  // Ignore-hosts matches exact, CIDR, IPv6, wildcard, and <local>, not external hosts.
  QVERIFY (SystemProxy::hostMatchesIgnoreList (QStringLiteral ("localhost"), cfg.ignoreHosts));
  QVERIFY (SystemProxy::hostMatchesIgnoreList (QStringLiteral ("127.0.0.1"), cfg.ignoreHosts));
  QVERIFY (SystemProxy::hostMatchesIgnoreList (QStringLiteral ("192.168.42.7"), cfg.ignoreHosts));
  QVERIFY (SystemProxy::hostMatchesIgnoreList (QStringLiteral ("[::1]"), cfg.ignoreHosts));
  QVERIFY (SystemProxy::hostMatchesIgnoreList (QStringLiteral ("printer.local"), cfg.ignoreHosts));
  QVERIFY (SystemProxy::hostMatchesIgnoreList (QStringLiteral ("intranet"), cfg.ignoreHosts));
  QVERIFY (!SystemProxy::hostMatchesIgnoreList (QStringLiteral ("chatgpt.com"), cfg.ignoreHosts));
  QVERIFY (!SystemProxy::hostMatchesIgnoreList (QStringLiteral ("notlocal.example.com"), cfg.ignoreHosts));

  const QNetworkProxyQuery localQuery (QUrl (QStringLiteral ("https://192.168.1.10/api")));
  QCOMPARE (SystemProxy::resolveFromConfig (localQuery, cfg).first ().type (),
            QNetworkProxy::NoProxy);
}

void
ProviderRegistryTest::systemProxyFallbackRespectsEnvAndCachesLoader ()
{
  const QStringList envNames = {
    QStringLiteral ("http_proxy"), QStringLiteral ("https_proxy"),
    QStringLiteral ("all_proxy"), QStringLiteral ("no_proxy"),
    QStringLiteral ("HTTP_PROXY"), QStringLiteral ("HTTPS_PROXY"),
    QStringLiteral ("ALL_PROXY"), QStringLiteral ("NO_PROXY"),
    QStringLiteral ("XDG_CURRENT_DESKTOP"),
  };
  QHash<QString, QByteArray> savedEnv;
  QSet<QString> wasSet;
  for (const QString &name : envNames)
    {
      const QByteArray key = name.toLatin1 ();
      if (qEnvironmentVariableIsSet (key.constData ()))
        {
          wasSet.insert (name);
          savedEnv.insert (name, qgetenv (key.constData ()));
        }
    }
  auto restore = qScopeGuard ([&]() {
    for (const QString &name : envNames)
      {
        const QByteArray key = name.toLatin1 ();
        if (wasSet.contains (name))
          {
            qputenv (key.constData (), savedEnv.value (name));
          }
        else
          {
            qunsetenv (key.constData ());
          }
      }
  });

  for (const QString &name : envNames)
    {
      qunsetenv (name.toLatin1 ().constData ());
    }
  qputenv ("XDG_CURRENT_DESKTOP", "DDE");

  int loadCalls = 0;
  SystemProxy::GSettingsProxyConfig fakeCfg;
  fakeCfg.mode = QStringLiteral ("manual");
  fakeCfg.useSameProxy = true;
  fakeCfg.http.host = QStringLiteral ("127.0.0.1");
  fakeCfg.http.port = 7890;

  SystemProxy::FallbackProxyFactory factory ([&]() {
    ++loadCalls;
    return fakeCfg;
  });

  const QNetworkProxyQuery query (QUrl (QStringLiteral ("https://chatgpt.com/backend-api/wham/usage")));
  const QList<QNetworkProxy> first = factory.queryProxy (query);
  QCOMPARE (first.first ().type (), QNetworkProxy::HttpProxy);
  QCOMPARE (first.first ().hostName (), QStringLiteral ("127.0.0.1"));
  QCOMPARE (first.first ().port (), quint16 (7890));
  QCOMPARE (loadCalls, 1);

  // Second query within TTL reuses cached GSettings snapshot.
  const QList<QNetworkProxy> second = factory.queryProxy (query);
  QCOMPARE (second.first ().port (), quint16 (7890));
  QCOMPARE (loadCalls, 1);

  // Explicit proxy env var takes precedence over the GSettings fallback.
  qputenv ("https_proxy", "http://127.0.0.1:9999");
  const QList<QNetworkProxy> fromEnv = factory.queryProxy (query);
  QCOMPARE (fromEnv.first ().type (), QNetworkProxy::HttpProxy);
  QCOMPARE (fromEnv.first ().port (), quint16 (9999));

  // DirectQuotaProvider wires the fallback factory on its QNetworkAccessManager.
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/direct_quota_provider.cpp"));
  QVERIFY (source.contains (QStringLiteral ("FallbackProxyFactory")));
}

void
ProviderRegistryTest::systemProxyAppliesFallbackEnvVars ()
{
  SystemProxy::GSettingsProxyConfig cfg;
  cfg.mode = QStringLiteral ("manual");
  cfg.useSameProxy = true;
  cfg.http.host = QStringLiteral ("127.0.0.1");
  cfg.http.port = 7890;
  cfg.socks.host = QStringLiteral ("127.0.0.1");
  cfg.socks.port = 7891;
  cfg.ignoreHosts = { QStringLiteral ("localhost"), QStringLiteral ("127.0.0.1"),
                      QStringLiteral ("<local>") };

  QProcessEnvironment emptyEnv;
  SystemProxy::applyProxyEnvFromConfig (emptyEnv, cfg);
  QCOMPARE (emptyEnv.value (QStringLiteral ("http_proxy")),
            QStringLiteral ("http://127.0.0.1:7890"));
  QCOMPARE (emptyEnv.value (QStringLiteral ("https_proxy")),
            QStringLiteral ("http://127.0.0.1:7890"));
  QCOMPARE (emptyEnv.value (QStringLiteral ("all_proxy")),
            QStringLiteral ("socks5://127.0.0.1:7891"));
  QCOMPARE (emptyEnv.value (QStringLiteral ("no_proxy")),
            QStringLiteral ("localhost,127.0.0.1"));

  // Existing proxy env vars are preserved untouched.
  QProcessEnvironment existingEnv;
  existingEnv.insert (QStringLiteral ("https_proxy"), QStringLiteral ("http://10.0.0.2:8080"));
  SystemProxy::applyProxyEnvFromConfig (existingEnv, cfg);
  QCOMPARE (existingEnv.value (QStringLiteral ("https_proxy")),
            QStringLiteral ("http://10.0.0.2:8080"));
  QVERIFY (!existingEnv.contains (QStringLiteral ("http_proxy")));
}

void
ProviderRegistryTest::directProviderFetchesAntigravityViaCli ()
{
  const bool hadAgyBin = qEnvironmentVariableIsSet ("AGY_BIN");
  const QByteArray savedAgyBin = qgetenv ("AGY_BIN");
  auto restore = qScopeGuard ([&]() {
    if (hadAgyBin)
      {
        qputenv ("AGY_BIN", savedAgyBin);
      }
    else
      {
        qunsetenv ("AGY_BIN");
      }
  });

  QTemporaryDir dir;
  const QString fakeAgy = dir.filePath (QStringLiteral ("agy"));
  writeFile (fakeAgy, QString::fromUtf8 (R"(#!/bin/sh
if [ "$1" = "-p" ] && [ "$2" = "/usage" ] && [ "$3" = "--output-format" ] && [ "$4" = "json" ]; then
  printf '%s\n' '{"status":"SUCCESS","response":"Gemini Models\tWeekly Limit Remaining\t92%\t2026-11-26T00:00:00Z\nGemini Models\tFive Hour Limit Remaining\t84%\t2026-11-19T19:00:00Z\n","num_turns":0}'
  exit 0
fi
echo "unexpected args: $*" >&2
exit 2
)"));
  QVERIFY (QFile::setPermissions (
      fakeAgy, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
  qputenv ("AGY_BIN", fakeAgy.toUtf8 ());

  DirectQuotaProvider provider;
  QSignalSpy completed (&provider, &DirectQuotaProvider::refreshCompleted);
  QSignalSpy failed (&provider, &DirectQuotaProvider::refreshFailed);

  QuotaRequest request;
  request.entryId = QStringLiteral ("antigravity");
  request.providerId = QStringLiteral ("antigravity");
  provider.refreshEntry (request);

  QVERIFY2 (completed.wait (5000),
            qPrintable (failed.isEmpty () ? QStringLiteral ("timed out")
                                          : failed.first ().at (1).toString ()));
  QCOMPARE (failed.count (), 0);
  QCOMPARE (completed.count (), 1);
  const QuotaSnapshot snap = completed.first ().at (1).value<QuotaSnapshot> ();
  QCOMPARE (snap.status, SnapshotStatus::Ok);
  QCOMPARE (snap.fiveHourRemainingRatio, 0.84);
  QCOMPARE (snap.remainingRatio, 0.92);
  QCOMPARE (snap.providerName, QStringLiteral ("Antigravity"));

  // In-flight tracking cleared on completion so a second refresh runs.
  provider.refreshEntry (request);
  QVERIFY (completed.wait (5000));
  QCOMPARE (completed.count (), 2);
}

void
ProviderRegistryTest::modelHasNoSelfTriggeredSettingsWatcher ()
{
  // Only the model writes its settings now; watching them would reload on
  // every own write.
  const QString header = readFile (QStringLiteral (SOURCE_DIR "/src/codingplanmodel.h"));
  QVERIFY (!header.contains (QStringLiteral ("QFileSystemWatcher")));
  QVERIFY (!header.contains (QStringLiteral ("watchExternalChanges")));
}

void
ProviderRegistryTest::appletStartsAutoRefresh ()
{
  const QString source = readFile (
      QStringLiteral (SOURCE_DIR "/src/codingplanapplet.cpp"));
  QVERIFY (source.contains (QStringLiteral ("startAutoRefresh")));
  QVERIFY (!source.contains (QStringLiteral ("WebSocketServer")));
}

QTEST_MAIN (ProviderRegistryTest)
#include "providerregistry_test.moc"
