#ifndef APPCONTROLLER_H
#define APPCONTROLLER_H

#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QSettings>
#include <QSqlDatabase>
#include <QVariantList>

class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList groups READ groups NOTIFY groupsChanged)
    Q_PROPERTY(QVariantList papers READ papers NOTIFY papersChanged)
    Q_PROPERTY(QVariantList conversations READ conversations NOTIFY conversationsChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(QVariantList innovations READ innovations NOTIFY innovationsChanged)
    Q_PROPERTY(QVariantList combinations READ combinations NOTIFY combinationsChanged)
    Q_PROPERTY(int selectedGroupId READ selectedGroupId WRITE setSelectedGroupId NOTIFY selectedGroupIdChanged)
    Q_PROPERTY(int selectedPaperId READ selectedPaperId WRITE setSelectedPaperId NOTIFY selectedPaperIdChanged)
    Q_PROPERTY(int selectedConversationId READ selectedConversationId WRITE setSelectedConversationId NOTIFY selectedConversationIdChanged)
    Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY settingsChanged)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY settingsChanged)
    Q_PROPERTY(QString pdftotextPath READ pdftotextPath WRITE setPdftotextPath NOTIFY settingsChanged)
    Q_PROPERTY(QString claudePath READ claudePath WRITE setClaudePath NOTIFY settingsChanged)
    Q_PROPERTY(QString claudeBaseUrl READ claudeBaseUrl WRITE setClaudeBaseUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString claudeAuthToken READ claudeAuthToken WRITE setClaudeAuthToken NOTIFY settingsChanged)
    Q_PROPERTY(QString claudeModel READ claudeModel WRITE setClaudeModel NOTIFY settingsChanged)
    Q_PROPERTY(QString claudeSonnetModel READ claudeSonnetModel WRITE setClaudeSonnetModel NOTIFY settingsChanged)
    Q_PROPERTY(QString claudeHaikuModel READ claudeHaikuModel WRITE setClaudeHaikuModel NOTIFY settingsChanged)
    Q_PROPERTY(QString claudeSubagentModel READ claudeSubagentModel WRITE setClaudeSubagentModel NOTIFY settingsChanged)
    Q_PROPERTY(QString claudeEffortLevel READ claudeEffortLevel WRITE setClaudeEffortLevel NOTIFY settingsChanged)
    Q_PROPERTY(QString dataDir READ dataDir CONSTANT)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QVariantMap currentPaper READ currentPaper NOTIFY currentPaperChanged)
    Q_PROPERTY(QVariantMap currentGroup READ currentGroup NOTIFY currentGroupChanged)

public:
    explicit AppController(QObject *parent = nullptr);

    QVariantList groups() const { return m_groups; }
    QVariantList papers() const { return m_papers; }
    QVariantList conversations() const { return m_conversations; }
    QVariantList messages() const { return m_messages; }
    QVariantList innovations() const { return m_innovations; }
    QVariantList combinations() const { return m_combinations; }

    int selectedGroupId() const { return m_selectedGroupId; }
    int selectedPaperId() const { return m_selectedPaperId; }
    int selectedConversationId() const { return m_selectedConversationId; }
    QString apiKey() const { return m_settings.value(QStringLiteral("deepseek/apiKey")).toString(); }
    QString model() const { return m_settings.value(QStringLiteral("deepseek/model"), QStringLiteral("deepseek-v4-flash")).toString(); }
    QString pdftotextPath() const { return m_settings.value(QStringLiteral("tools/pdftotextPath")).toString(); }
    QString claudePath() const { return m_settings.value(QStringLiteral("claude/path"), QStringLiteral("claude")).toString(); }
    QString claudeBaseUrl() const { return m_settings.value(QStringLiteral("claude/baseUrl"), QStringLiteral("https://api.deepseek.com/anthropic")).toString(); }
    QString claudeAuthToken() const { return m_settings.value(QStringLiteral("claude/authToken"), apiKey()).toString(); }
    QString claudeModel() const { return m_settings.value(QStringLiteral("claude/model"), QStringLiteral("deepseek-v4-pro[1m]")).toString(); }
    QString claudeSonnetModel() const { return m_settings.value(QStringLiteral("claude/sonnetModel"), QStringLiteral("deepseek-v4-pro[1m]")).toString(); }
    QString claudeHaikuModel() const { return m_settings.value(QStringLiteral("claude/haikuModel"), QStringLiteral("deepseek-v4-flash")).toString(); }
    QString claudeSubagentModel() const { return m_settings.value(QStringLiteral("claude/subagentModel"), QStringLiteral("deepseek-v4-flash")).toString(); }
    QString claudeEffortLevel() const { return m_settings.value(QStringLiteral("claude/effortLevel"), QStringLiteral("max")).toString(); }
    QString dataDir() const { return m_dataDir; }
    QString statusMessage() const { return m_statusMessage; }

    Q_INVOKABLE void addGroup(const QString &name, const QString &description);
    Q_INVOKABLE void deleteGroup(int groupId);
    Q_INVOKABLE void renameGroup(int groupId, const QString &name, const QString &description);
    Q_INVOKABLE void importPapers(const QVariantList &fileUrls, bool copyIntoLibrary);
    Q_INVOKABLE void deletePaper(int paperId);
    Q_INVOKABLE void openPaperFile(int paperId);
    Q_INVOKABLE void openPaperTranslation(int paperId);
    Q_INVOKABLE void translatePaper(int paperId);
    Q_INVOKABLE QString paperTranslationText(int paperId) const;
    Q_INVOKABLE void updatePaperLevel(int paperId, const QString &level, const QString &source);
    Q_INVOKABLE void analyzePaper(int paperId);
    Q_INVOKABLE int createPaperConversation(int paperId, const QString &title);
    Q_INVOKABLE void sendPaperMessage(int conversationId, const QString &message);
    Q_INVOKABLE void applySuggestedPaperUpdate(int paperId, const QVariantMap &after);
    Q_INVOKABLE void rejectSuggestedPaperUpdate();
    Q_INVOKABLE void updateInnovationPosition(int innovationId, double x, double y);
    Q_INVOKABLE void evaluateInnovationCombination(const QVariantList &innovationIds, const QString &tweak, const QVariantList &visiblePaperIds);
    Q_INVOKABLE void sendCombinationFollowup(int combinationId, const QString &message);
    Q_INVOKABLE void deleteCombination(int combinationId);
    Q_INVOKABLE void saveSettings(const QString &apiKey, const QString &model, const QString &pdftotextPath);
    Q_INVOKABLE void saveClaudeSettings(const QString &path, const QString &baseUrl, const QString &authToken, const QString &model,
                                        const QString &sonnetModel, const QString &haikuModel, const QString &subagentModel,
                                        const QString &effortLevel);
    Q_INVOKABLE void testPdfTextTool();
    Q_INVOKABLE void testClaudeTool();
    Q_INVOKABLE void syncClaudeProject();
    Q_INVOKABLE void openCombinationConversation(int combinationId);
    Q_INVOKABLE QString reviewerPolicy() const;
    Q_INVOKABLE QString translationPromptTemplate() const;
    QVariantMap currentPaper() const;
    QVariantMap currentGroup() const;

public slots:
    void setSelectedGroupId(int groupId);
    void setSelectedPaperId(int paperId);
    void setSelectedConversationId(int conversationId);
    void setApiKey(const QString &apiKey);
    void setModel(const QString &model);
    void setPdftotextPath(const QString &pdftotextPath);
    void setClaudePath(const QString &path);
    void setClaudeBaseUrl(const QString &baseUrl);
    void setClaudeAuthToken(const QString &authToken);
    void setClaudeModel(const QString &model);
    void setClaudeSonnetModel(const QString &model);
    void setClaudeHaikuModel(const QString &model);
    void setClaudeSubagentModel(const QString &model);
    void setClaudeEffortLevel(const QString &level);

signals:
    void groupsChanged();
    void papersChanged();
    void conversationsChanged();
    void messagesChanged();
    void innovationsChanged();
    void combinationsChanged();
    void selectedGroupIdChanged();
    void selectedPaperIdChanged();
    void selectedConversationIdChanged();
    void settingsChanged();
    void statusMessageChanged();
    void paperUpdateSuggested(int paperId, QVariantMap before, QVariantMap after);
    void currentPaperChanged();
    void currentGroupChanged();

private:
    void initializeStorage();
    void initializeDatabase();
    void ensureReviewerPolicy();
    void refreshAll();
    void refreshGroups();
    void refreshPapers();
    void refreshConversations();
    void refreshMessages();
    void refreshInnovations();
    void refreshCombinations();
    void setStatus(const QString &message);
    QString nowIso() const;
    QString localPathFromUrl(const QString &fileUrl) const;
    QString copyPaperIntoLibrary(const QString &sourcePath) const;
    QString extractPdfText(const QString &pdfPath, QString *error) const;
    QString paperTextForAnalysis(int paperId, QString *error);
    QString pageLabeledText(const QString &fullText) const;
    QString translationPathForPaper(int paperId) const;
    void ensureTranslationPrompt();
    QVariantMap paperById(int paperId) const;
    QVariantMap groupById(int groupId) const;
    QVariantList queryRows(const QString &sql, const QVariantList &binds = {}) const;
    bool execSql(const QString &sql, const QVariantList &binds = {});
    int insertAndReturnId(const QString &sql, const QVariantList &binds = {});
    void callDeepSeek(const QJsonArray &messages, const std::function<void(const QString &, const QString &)> &callback);
    void callClaude(const QString &projectDir, const QString &prompt, const QString &resumeSessionId,
                    const std::function<void(const QString &, const QString &, const QString &)> &callback);
    QProcessEnvironment claudeEnvironment() const;
    QString syncClaudeProjectForGroup(int groupId);
    QString claudeProjectDirForGroup(int groupId) const;
    QString selectedInnovationPrompt(const QVariantList &innovationIds, const QString &tweak, QStringList *ids, QStringList *titles) const;
    QString combinationConversationSessionId(int combinationId) const;
    void saveCombinationSessionId(int combinationId, const QString &sessionId);
    void lookupPublicationEvidence(const QString &title, const QString &authors, const std::function<void(const QString &)> &callback);
    void upsertInnovationCards(int paperId, int groupId, const QJsonArray &innovations);
    void saveMessage(int conversationId, const QString &role, const QString &content);
    QJsonArray conversationMessagesForApi(int conversationId, const QString &systemContext) const;
    QString buildSystemPrompt(const QString &taskContext) const;
    QVariantMap extractSuggestedAfter(const QString &content) const;

    QSqlDatabase m_db;
    QNetworkAccessManager m_network;
    QSettings m_settings;
    QString m_dataDir;
    QString m_statusMessage;
    QVariantList m_groups;
    QVariantList m_papers;
    QVariantList m_conversations;
    QVariantList m_messages;
    QVariantList m_innovations;
    QVariantList m_combinations;
    QVariantMap m_pendingSuggestedUpdate;
    int m_selectedGroupId = -1;
    int m_selectedPaperId = -1;
    int m_selectedConversationId = -1;
};

#endif // APPCONTROLLER_H
