#include "AppController.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QProcessEnvironment>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QUuid>
#include <QUrl>
#include <QUrlQuery>

namespace {
constexpr int MaxPaperChars = 70000;

QString valueToString(const QVariant &value)
{
    return value.isNull() ? QString() : value.toString();
}

QString clipped(const QString &text, int maxChars)
{
    if (text.size() <= maxChars) {
        return text;
    }
    return text.left(maxChars) + QStringLiteral("\n\n[全文已截断用于单次模型上下文；原始抽取文本已保存在本地数据库。]");
}

QString discoveredPdfToTextTool()
{
    const QStringList candidates = {
        QStringLiteral("E:/Git/mingw64/bin/pdftotext.exe"),
        QStringLiteral("C:/Program Files/poppler/Library/bin/pdftotext.exe"),
        QStringLiteral("C:/Program Files/poppler/bin/pdftotext.exe"),
        QStringLiteral("C:/Program Files (x86)/poppler/bin/pdftotext.exe")
    };
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return QDir::toNativeSeparators(candidate);
        }
    }
    return QStringLiteral("pdftotext");
}

QString quoteProcessArgument(const QString &arg)
{
    QString quoted = arg;
    quoted.replace(QStringLiteral("\""), QStringLiteral("\\\""));
    return QStringLiteral("\"%1\"").arg(quoted);
}

QString discoveredClaudeTool(const QString &configuredPath)
{
    const QString configured = configuredPath.trimmed();
    if (!configured.isEmpty() && configured != QStringLiteral("claude")) {
        const QFileInfo configuredInfo(configured);
        const QString lowerName = configuredInfo.fileName().toLower();
        if (lowerName == QStringLiteral("claude.ps1") || lowerName == QStringLiteral("claude.cmd") || lowerName == QStringLiteral("claude.bat")) {
            const QString directExe = configuredInfo.dir().filePath(QStringLiteral("node_modules/@anthropic-ai/claude-code/bin/claude.exe"));
            if (QFileInfo::exists(directExe)) {
                return QDir::toNativeSeparators(directExe);
            }
        }
        return configured;
    }

    const QStringList names = {
        QStringLiteral("claude.exe"),
        QStringLiteral("claude.ps1"),
        QStringLiteral("claude.cmd"),
        QStringLiteral("claude.bat"),
        QStringLiteral("claude")
    };
    for (const QString &name : names) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            return found;
        }
    }

    const QString home = QDir::homePath();
    const QString appData = qEnvironmentVariable("APPDATA");
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    const QStringList candidates = {
        QDir(appData).filePath(QStringLiteral("npm/node_modules/@anthropic-ai/claude-code/bin/claude.exe")),
        QDir(appData).filePath(QStringLiteral("npm/claude.ps1")),
        QDir(appData).filePath(QStringLiteral("npm/claude.cmd")),
        QDir(localAppData).filePath(QStringLiteral("Programs/Claude/claude.exe")),
        QDir(localAppData).filePath(QStringLiteral("AnthropicClaude/claude.exe")),
        QDir(home).filePath(QStringLiteral(".claude/local/claude.exe")),
        QDir(home).filePath(QStringLiteral(".local/bin/claude.exe")),
        QDir(home).filePath(QStringLiteral(".local/bin/claude.cmd"))
    };
    for (const QString &candidate : candidates) {
        if (!candidate.trimmed().isEmpty() && QFileInfo::exists(candidate)) {
            return QDir::toNativeSeparators(candidate);
        }
    }

    return configured.isEmpty() ? QStringLiteral("claude") : configured;
}

bool writeTextFile(const QString &path, const QString &content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    file.write(content.toUtf8());
    return true;
}
}

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_settings(QStringLiteral("PaperLearning"), QStringLiteral("PaperLearning"))
{
    initializeStorage();
    initializeDatabase();
    ensureReviewerPolicy();
    ensureTranslationPrompt();
    refreshAll();
}

void AppController::initializeStorage()
{
    m_dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (m_dataDir.isEmpty()) {
        m_dataDir = QDir::homePath() + QStringLiteral("/PaperLearning");
    }
    QDir dir(m_dataDir);
    dir.mkpath(QStringLiteral("."));
    dir.mkpath(QStringLiteral("papers"));
    dir.mkpath(QStringLiteral("exports"));
    dir.mkpath(QStringLiteral("translations"));
    dir.mkpath(QStringLiteral("agent_projects"));
}

void AppController::initializeDatabase()
{
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"));
    m_db.setDatabaseName(QDir(m_dataDir).filePath(QStringLiteral("paper_learning.sqlite")));
    if (!m_db.open()) {
        setStatus(QStringLiteral("数据库打开失败：%1").arg(m_db.lastError().text()));
        return;
    }

    execSql(QStringLiteral("PRAGMA foreign_keys = ON"));
    execSql(QStringLiteral("CREATE TABLE IF NOT EXISTS groups ("
                           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                           "name TEXT NOT NULL,"
                           "description TEXT,"
                           "created_at TEXT NOT NULL)"));
    execSql(QStringLiteral("CREATE TABLE IF NOT EXISTS papers ("
                           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                           "group_id INTEGER NOT NULL,"
                           "title TEXT NOT NULL,"
                           "authors TEXT,"
                           "venue_level TEXT,"
                           "level_source TEXT,"
                           "summary TEXT,"
                           "narrative TEXT,"
                           "innovation_text TEXT,"
                           "method_text TEXT,"
                           "uncertainty TEXT,"
                           "file_path TEXT NOT NULL,"
                           "original_path TEXT,"
                           "storage_mode TEXT,"
                           "full_text TEXT,"
                           "translation_path TEXT,"
                           "translation_status TEXT,"
                           "status TEXT,"
                           "created_at TEXT NOT NULL,"
                           "updated_at TEXT NOT NULL,"
                           "FOREIGN KEY(group_id) REFERENCES groups(id) ON DELETE CASCADE)"));
    const QVariantList paperColumns = queryRows(QStringLiteral("PRAGMA table_info(papers)"));
    bool hasTranslationPath = false;
    bool hasTranslationStatus = false;
    for (const QVariant &columnValue : paperColumns) {
        const QString name = columnValue.toMap().value(QStringLiteral("name")).toString();
        hasTranslationPath = hasTranslationPath || name == QStringLiteral("translation_path");
        hasTranslationStatus = hasTranslationStatus || name == QStringLiteral("translation_status");
    }
    if (!hasTranslationPath) {
        execSql(QStringLiteral("ALTER TABLE papers ADD COLUMN translation_path TEXT"));
    }
    if (!hasTranslationStatus) {
        execSql(QStringLiteral("ALTER TABLE papers ADD COLUMN translation_status TEXT"));
    }
    execSql(QStringLiteral("CREATE TABLE IF NOT EXISTS conversations ("
                           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                           "context_type TEXT NOT NULL,"
                           "context_id INTEGER NOT NULL,"
                           "title TEXT NOT NULL,"
                           "created_at TEXT NOT NULL)"));
    execSql(QStringLiteral("CREATE TABLE IF NOT EXISTS messages ("
                           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                           "conversation_id INTEGER NOT NULL,"
                           "role TEXT NOT NULL,"
                           "content TEXT NOT NULL,"
                           "created_at TEXT NOT NULL,"
                           "FOREIGN KEY(conversation_id) REFERENCES conversations(id) ON DELETE CASCADE)"));
    execSql(QStringLiteral("CREATE TABLE IF NOT EXISTS innovations ("
                           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                           "group_id INTEGER NOT NULL,"
                           "paper_id INTEGER NOT NULL,"
                           "title TEXT NOT NULL,"
                           "detail TEXT,"
                           "source_section TEXT,"
                           "x REAL DEFAULT 80,"
                           "y REAL DEFAULT 80,"
                           "created_at TEXT NOT NULL,"
                           "FOREIGN KEY(group_id) REFERENCES groups(id) ON DELETE CASCADE,"
                           "FOREIGN KEY(paper_id) REFERENCES papers(id) ON DELETE CASCADE)"));
    execSql(QStringLiteral("CREATE TABLE IF NOT EXISTS combinations ("
                           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                           "group_id INTEGER NOT NULL,"
                           "title TEXT NOT NULL,"
                           "card_ids TEXT NOT NULL,"
                           "tweak TEXT,"
                           "evaluation TEXT,"
                           "claude_session_id TEXT,"
                           "created_at TEXT NOT NULL,"
                           "FOREIGN KEY(group_id) REFERENCES groups(id) ON DELETE CASCADE)"));
    const QVariantList comboColumns = queryRows(QStringLiteral("PRAGMA table_info(combinations)"));
    bool hasClaudeSession = false;
    for (const QVariant &columnValue : comboColumns) {
        if (columnValue.toMap().value(QStringLiteral("name")).toString() == QStringLiteral("claude_session_id")) {
            hasClaudeSession = true;
            break;
        }
    }
    if (!hasClaudeSession) {
        execSql(QStringLiteral("ALTER TABLE combinations ADD COLUMN claude_session_id TEXT"));
    }
}

void AppController::ensureReviewerPolicy()
{
    const QString policyPath = QDir(m_dataDir).filePath(QStringLiteral("reviewer_skill.md"));
    if (QFile::exists(policyPath)) {
        return;
    }

    QFile file(policyPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return;
    }
    const QByteArray policy =
        "# reviewer_skill\n\n"
        "你是严肃中立、客观冷静的硕士/博士生导师与论文审稿人。\n"
        "所有回答必须遵守：\n"
        "1. 不虚构论文内容、作者、出处、级别或实验结果。\n"
        "2. 涉及论文事实时，优先基于用户导入 PDF 的全文内容，不得只依据摘要。\n"
        "3. 涉及期刊、会议、分区、CCF、JCR、中科院分区等外部事实时，必须说明证据来源、置信度与无法确认之处。\n"
        "4. 若信息不足，明确写出“不确定/无法从当前材料确认”，并说明还需要什么证据。\n"
        "5. 评价创新组合时，从创新性、可行度、实现难度、潜在风险、验证路线、可能审稿质疑六个方面进行冷静判断。\n"
        "6. 生成答案后自检一遍，把可能过度推断、证据不足或需联网核验的位置列出来。\n";
    file.write(policy);
}

void AppController::ensureTranslationPrompt()
{
    const QString path = QDir(m_dataDir).filePath(QStringLiteral("translation_prompt.md"));
    if (QFile::exists(path)) {
        return;
    }
    const QByteArray prompt =
        "# Role\n"
        "你是一位兼具顶尖科研翻译专家与资深会议审稿人（ICML/ICLR/NeurIPS/ACL 等）双重身份的助手。你的学术品味极高，对术语误译、逻辑遗漏和语言含混零容忍。\n\n"
        "# Task\n"
        "请处理我提供的【英文论文全文分页文本】，将其翻译并润色为适合中文论文阅读、笔记整理和方法复现的【中文学术译文】。\n\n"
        "# Constraints\n"
        "1. 视觉与排版：\n"
        "   - 必须保留页码结构，每页使用“第 X 页”作为页标题。\n"
        "   - 不要使用复杂 Markdown 排版，不要使用代码块。\n"
        "   - 公式、变量名、模型名、数据集名、方法名、引用编号、图表编号保持原样。\n\n"
        "2. 风格与逻辑：\n"
        "   - 中文表达必须准确、凝练、自然，符合研究生阅读论文的表达习惯。\n"
        "   - 专业术语首次出现时可保留英文括注，例如 注意力机制（attention mechanism）。\n"
        "   - 不得扩写、删改、编造论文内容；遇到无法判断的术语或残缺文本，明确标注“译者注：此处原文抽取可能不完整”。\n"
        "   - 尽量不要使用破折号，优先使用从句或括注。\n\n"
        "3. 输出格式：\n"
        "   - 对每一页输出：第 X 页、原文、中文翻译。\n"
        "   - 原文部分保留我给出的英文分页文本，中文翻译紧随其后，方便对照阅读。\n"
        "   - 除分页对照内容外，不要输出多余寒暄或解释。\n\n"
        "# Execution Protocol\n"
        "在输出最终结果前，请在后台自检：是否漏译、是否擅自补充、是否误改公式变量、是否遗漏页码。发现问题后立即纠正。\n\n"
        "# Input\n"
        "[在此处粘贴英文论文分页文本]\n";
    writeTextFile(path, QString::fromUtf8(prompt));
}

QString AppController::reviewerPolicy() const
{
    QFile file(QDir(m_dataDir).filePath(QStringLiteral("reviewer_skill.md")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

QString AppController::translationPromptTemplate() const
{
    QFile file(QDir(m_dataDir).filePath(QStringLiteral("translation_prompt.md")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

void AppController::testPdfTextTool()
{
    QProcess process;
    const QString configured = pdftotextPath().trimmed();
    const QString tool = configured.isEmpty() ? discoveredPdfToTextTool() : configured;
    process.start(tool, {QStringLiteral("-v")});
    if (!process.waitForStarted(3000)) {
        setStatus(QStringLiteral("pdftotext 启动失败：%1。请在设置中填写 pdftotext.exe 完整路径。").arg(tool));
        return;
    }
    process.waitForFinished(5000);
    const QString output = (QString::fromUtf8(process.readAllStandardOutput()) + QString::fromUtf8(process.readAllStandardError())).trimmed();
    if (output.contains(QStringLiteral("pdftotext"), Qt::CaseInsensitive)) {
        setStatus(QStringLiteral("pdftotext 可用：%1；%2").arg(tool, output.section('\n', 0, 0)));
    } else {
        setStatus(QStringLiteral("pdftotext 已启动但返回异常：%1；%2").arg(tool, output));
    }
}

void AppController::testClaudeTool()
{
    const QString projectDir = syncClaudeProjectForGroup(m_selectedGroupId);
    const QString workDir = projectDir.isEmpty() ? m_dataDir : projectDir;
    setStatus(QStringLiteral("正在测试 Claude Code。"));
    callClaude(workDir,
               QStringLiteral("请用一句话说明 Claude Code 已经可以通过当前 Qt 配置工作，并说明当前方向项目目录是否可读。"),
               QString(),
               [=](const QString &content, const QString &, const QString &error) {
        if (!error.isEmpty()) {
            setStatus(error);
            return;
        }
        setStatus(QStringLiteral("Claude Code 测试成功：%1").arg(content.left(160)));
    });
}

void AppController::syncClaudeProject()
{
    const QString projectDir = syncClaudeProjectForGroup(m_selectedGroupId);
    if (projectDir.isEmpty()) {
        return;
    }
    setStatus(QStringLiteral("当前方向 Claude 项目已同步：%1").arg(projectDir));
}

void AppController::refreshAll()
{
    refreshGroups();
    if (m_selectedGroupId < 0 && !m_groups.isEmpty()) {
        m_selectedGroupId = m_groups.first().toMap().value(QStringLiteral("id")).toInt();
        emit selectedGroupIdChanged();
    }
    refreshPapers();
    if (m_selectedPaperId < 0 && !m_papers.isEmpty()) {
        m_selectedPaperId = m_papers.first().toMap().value(QStringLiteral("id")).toInt();
        emit selectedPaperIdChanged();
    }
    refreshConversations();
    refreshMessages();
    refreshInnovations();
    refreshCombinations();
}

void AppController::refreshGroups()
{
    m_groups = queryRows(QStringLiteral("SELECT * FROM groups ORDER BY created_at DESC"));
    emit groupsChanged();
    emit currentGroupChanged();
}

void AppController::refreshPapers()
{
    m_papers = m_selectedGroupId < 0
        ? QVariantList()
        : queryRows(QStringLiteral("SELECT * FROM papers WHERE group_id=? ORDER BY updated_at DESC"), {m_selectedGroupId});
    emit papersChanged();
    emit currentPaperChanged();
}

void AppController::refreshConversations()
{
    if (m_selectedPaperId > 0) {
        m_conversations = queryRows(QStringLiteral("SELECT * FROM conversations WHERE context_type='paper' AND context_id=? ORDER BY created_at DESC"), {m_selectedPaperId});
    } else {
        m_conversations = QVariantList();
    }
    if (m_selectedConversationId < 0 && !m_conversations.isEmpty()) {
        m_selectedConversationId = m_conversations.first().toMap().value(QStringLiteral("id")).toInt();
        emit selectedConversationIdChanged();
    }
    emit conversationsChanged();
}

void AppController::refreshMessages()
{
    m_messages = m_selectedConversationId > 0
        ? queryRows(QStringLiteral("SELECT * FROM messages WHERE conversation_id=? ORDER BY id ASC"), {m_selectedConversationId})
        : QVariantList();
    emit messagesChanged();
}

void AppController::refreshInnovations()
{
    m_innovations = m_selectedGroupId < 0
        ? QVariantList()
        : queryRows(QStringLiteral("SELECT i.*, 'I-' || i.id AS stable_label, p.title AS paper_title FROM innovations i "
                                   "JOIN papers p ON p.id=i.paper_id WHERE i.group_id=? ORDER BY i.id ASC"), {m_selectedGroupId});
    emit innovationsChanged();
}

void AppController::refreshCombinations()
{
    m_combinations = m_selectedGroupId < 0
        ? QVariantList()
        : queryRows(QStringLiteral("SELECT * FROM combinations WHERE group_id=? ORDER BY created_at DESC"), {m_selectedGroupId});
    emit combinationsChanged();
}

void AppController::setSelectedGroupId(int groupId)
{
    if (m_selectedGroupId == groupId) {
        return;
    }
    m_selectedGroupId = groupId;
    m_selectedPaperId = -1;
    m_selectedConversationId = -1;
    emit selectedGroupIdChanged();
    emit selectedPaperIdChanged();
    emit selectedConversationIdChanged();
    refreshPapers();
    if (!m_papers.isEmpty()) {
        m_selectedPaperId = m_papers.first().toMap().value(QStringLiteral("id")).toInt();
        emit selectedPaperIdChanged();
    }
    refreshConversations();
    refreshMessages();
    refreshInnovations();
    refreshCombinations();
}

void AppController::setSelectedPaperId(int paperId)
{
    if (m_selectedPaperId == paperId) {
        return;
    }
    m_selectedPaperId = paperId;
    m_selectedConversationId = -1;
    emit selectedPaperIdChanged();
    emit currentPaperChanged();
    emit selectedConversationIdChanged();
    refreshConversations();
    refreshMessages();
}

void AppController::setSelectedConversationId(int conversationId)
{
    if (m_selectedConversationId == conversationId) {
        return;
    }
    m_selectedConversationId = conversationId;
    emit selectedConversationIdChanged();
    refreshMessages();
}

void AppController::setApiKey(const QString &apiKey)
{
    m_settings.setValue(QStringLiteral("deepseek/apiKey"), apiKey.trimmed());
    emit settingsChanged();
}

void AppController::setModel(const QString &model)
{
    m_settings.setValue(QStringLiteral("deepseek/model"), model);
    emit settingsChanged();
}

void AppController::setPdftotextPath(const QString &pdftotextPath)
{
    m_settings.setValue(QStringLiteral("tools/pdftotextPath"), pdftotextPath.trimmed());
    emit settingsChanged();
}

void AppController::setClaudePath(const QString &path)
{
    m_settings.setValue(QStringLiteral("claude/path"), path.trimmed().isEmpty() ? QStringLiteral("claude") : path.trimmed());
    emit settingsChanged();
}

void AppController::setClaudeBaseUrl(const QString &baseUrl)
{
    m_settings.setValue(QStringLiteral("claude/baseUrl"), baseUrl.trimmed());
    emit settingsChanged();
}

void AppController::setClaudeAuthToken(const QString &authToken)
{
    m_settings.setValue(QStringLiteral("claude/authToken"), authToken.trimmed());
    emit settingsChanged();
}

void AppController::setClaudeModel(const QString &model)
{
    m_settings.setValue(QStringLiteral("claude/model"), model.trimmed());
    emit settingsChanged();
}

void AppController::setClaudeSonnetModel(const QString &model)
{
    m_settings.setValue(QStringLiteral("claude/sonnetModel"), model.trimmed());
    emit settingsChanged();
}

void AppController::setClaudeHaikuModel(const QString &model)
{
    m_settings.setValue(QStringLiteral("claude/haikuModel"), model.trimmed());
    emit settingsChanged();
}

void AppController::setClaudeSubagentModel(const QString &model)
{
    m_settings.setValue(QStringLiteral("claude/subagentModel"), model.trimmed());
    emit settingsChanged();
}

void AppController::setClaudeEffortLevel(const QString &level)
{
    m_settings.setValue(QStringLiteral("claude/effortLevel"), level.trimmed().isEmpty() ? QStringLiteral("max") : level.trimmed());
    emit settingsChanged();
}

void AppController::saveSettings(const QString &apiKey, const QString &model, const QString &pdftotextPath)
{
    setApiKey(apiKey);
    setModel(model);
    setPdftotextPath(pdftotextPath);
    setStatus(QStringLiteral("DeepSeek 设置已保存。"));
}

void AppController::saveClaudeSettings(const QString &path, const QString &baseUrl, const QString &authToken, const QString &model,
                                       const QString &sonnetModel, const QString &haikuModel, const QString &subagentModel,
                                       const QString &effortLevel)
{
    setClaudePath(path);
    setClaudeBaseUrl(baseUrl);
    setClaudeAuthToken(authToken);
    setClaudeModel(model);
    setClaudeSonnetModel(sonnetModel);
    setClaudeHaikuModel(haikuModel);
    setClaudeSubagentModel(subagentModel);
    setClaudeEffortLevel(effortLevel);
    setStatus(QStringLiteral("Claude Code 设置已保存。"));
}

void AppController::addGroup(const QString &name, const QString &description)
{
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty()) {
        setStatus(QStringLiteral("分组名称不能为空。"));
        return;
    }
    const int id = insertAndReturnId(QStringLiteral("INSERT INTO groups(name, description, created_at) VALUES(?,?,?)"),
                                     {cleanName, description.trimmed(), nowIso()});
    refreshGroups();
    setSelectedGroupId(id);
}

void AppController::deleteGroup(int groupId)
{
    execSql(QStringLiteral("DELETE FROM groups WHERE id=?"), {groupId});
    if (m_selectedGroupId == groupId) {
        m_selectedGroupId = -1;
        emit selectedGroupIdChanged();
    }
    refreshAll();
}

void AppController::renameGroup(int groupId, const QString &name, const QString &description)
{
    execSql(QStringLiteral("UPDATE groups SET name=?, description=? WHERE id=?"), {name.trimmed(), description.trimmed(), groupId});
    refreshGroups();
}

void AppController::importPapers(const QVariantList &fileUrls, bool copyIntoLibrary)
{
    if (m_selectedGroupId < 0) {
        setStatus(QStringLiteral("请先新建或选择一个思路分组。"));
        return;
    }
    if (fileUrls.isEmpty()) {
        setStatus(QStringLiteral("未收到 PDF 文件路径。请重新选择文件。"));
        return;
    }

    int imported = 0;
    int skipped = 0;
    for (const QVariant &item : fileUrls) {
        const QString sourcePath = localPathFromUrl(item.toString());
        if (sourcePath.isEmpty() || !QFileInfo::exists(sourcePath)) {
            ++skipped;
            continue;
        }
        const QFileInfo info(sourcePath);
        const QString storedPath = copyIntoLibrary ? copyPaperIntoLibrary(sourcePath) : sourcePath;
        if (storedPath.isEmpty()) {
            ++skipped;
            continue;
        }
        insertAndReturnId(QStringLiteral("INSERT INTO papers(group_id,title,authors,venue_level,level_source,summary,narrative,"
                                         "innovation_text,method_text,uncertainty,file_path,original_path,storage_mode,full_text,status,created_at,updated_at) "
                                         "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"),
                          {m_selectedGroupId,
                           info.completeBaseName(),
                           QString(),
                           QStringLiteral("待检索"),
                           QStringLiteral("尚未执行联网/AI 标注"),
                           QString(),
                           QString(),
                           QString(),
                           QString(),
                           QString(),
                           storedPath,
                           sourcePath,
                           copyIntoLibrary ? QStringLiteral("library-copy") : QStringLiteral("reference"),
                           QString(),
                           QStringLiteral("已导入，待全文抽取与 AI 分析"),
                           nowIso(),
                           nowIso()});
        ++imported;
    }

    refreshPapers();
    setStatus(QStringLiteral("已导入 %1 篇论文，跳过 %2 个文件。").arg(imported).arg(skipped));
}

void AppController::deletePaper(int paperId)
{
    execSql(QStringLiteral("DELETE FROM papers WHERE id=?"), {paperId});
    if (m_selectedPaperId == paperId) {
        m_selectedPaperId = -1;
        emit selectedPaperIdChanged();
    }
    refreshPapers();
    refreshConversations();
    refreshInnovations();
}

void AppController::openPaperFile(int paperId)
{
    const QVariantMap paper = paperById(paperId);
    const QString path = paper.value(QStringLiteral("file_path")).toString();
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        setStatus(QStringLiteral("论文原件不存在或路径无效。"));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        setStatus(QStringLiteral("无法打开论文原件：%1").arg(path));
    }
}

void AppController::openPaperTranslation(int paperId)
{
    const QVariantMap paper = paperById(paperId);
    QString path = paper.value(QStringLiteral("translation_path")).toString();
    if (path.isEmpty()) {
        path = translationPathForPaper(paperId);
    }
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        setStatus(QStringLiteral("尚未生成中文翻译文件，请先点击“翻译论文”。"));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        setStatus(QStringLiteral("无法打开中文翻译文件：%1").arg(path));
    }
}

void AppController::translatePaper(int paperId)
{
    const QVariantMap paper = paperById(paperId);
    if (paper.isEmpty()) {
        return;
    }
    if (apiKey().isEmpty()) {
        setStatus(QStringLiteral("请先在设置中保存 DeepSeek API Key。"));
        return;
    }

    QString error;
    const QString fullText = paperTextForAnalysis(paperId, &error);
    if (!error.isEmpty()) {
        setStatus(error);
        return;
    }

    const QString labeledText = pageLabeledText(fullText);
    const QString resultPath = translationPathForPaper(paperId);
    const QString sourcePath = resultPath + QStringLiteral(".source.txt");
    const QString comparePath = resultPath;
    QString compareTxtPath = comparePath;
    compareTxtPath.replace(QStringLiteral("_translation_zh.md"), QStringLiteral("_translation_compare.txt"));
    if (compareTxtPath == comparePath) {
        compareTxtPath += QStringLiteral(".compare.txt");
    }
    writeTextFile(sourcePath, labeledText);

    const QString prompt = QStringLiteral(
        "%1\n\n"
        "请根据以上固定模板翻译下面的英文论文分页文本，但本次输出只保留中文译文内容。"
        "每一页必须保留“第 X 页”页标题，不要输出原文，不要输出英文 Draft，不要输出解释性前言。\n\n"
        "论文标题：%2\n作者：%3\n\n%4")
                               .arg(translationPromptTemplate(),
                                    paper.value(QStringLiteral("title")).toString(),
                                    paper.value(QStringLiteral("authors")).toString(),
                                    labeledText);

    QJsonArray messages;
    messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                                {QStringLiteral("content"), QStringLiteral("你是严格的英文学术论文中文翻译助手。必须按用户提供的翻译模板执行，不得虚构论文内容。")}});
    messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                {QStringLiteral("content"), prompt}});

    execSql(QStringLiteral("UPDATE papers SET translation_status=?, updated_at=? WHERE id=?"),
            {QStringLiteral("正在翻译..."), nowIso(), paperId});
    refreshPapers();
    setStatus(QStringLiteral("正在翻译论文：%1").arg(paper.value(QStringLiteral("title")).toString()));

    callDeepSeek(messages, [=](const QString &content, const QString &apiError) {
        if (!apiError.isEmpty()) {
            execSql(QStringLiteral("UPDATE papers SET translation_status=?, updated_at=? WHERE id=?"),
                    {apiError, nowIso(), paperId});
            refreshPapers();
            setStatus(apiError);
            return;
        }

        const QString chineseOnly = content.trimmed() + QStringLiteral("\n");
        const QString compareText = QStringLiteral("论文标题：%1\n原 PDF：%2\n分页原文文件：%3\n中文译文文件：%4\n生成时间：%5\n\n================ 分页原文 ================\n\n%6\n\n================ 中文译文 ================\n\n%7\n")
                                        .arg(paper.value(QStringLiteral("title")).toString(),
                                             paper.value(QStringLiteral("file_path")).toString(),
                                             sourcePath,
                                             resultPath,
                                             nowIso(),
                                             labeledText,
                                             chineseOnly);
        writeTextFile(resultPath, chineseOnly);
        writeTextFile(compareTxtPath, compareText);
        execSql(QStringLiteral("UPDATE papers SET translation_path=?, translation_status=?, updated_at=? WHERE id=?"),
                {resultPath, QStringLiteral("翻译完成"), nowIso(), paperId});
        refreshPapers();
        setStatus(QStringLiteral("论文翻译完成。中文译文：%1；对照文本：%2").arg(resultPath, compareTxtPath));
    });
}

QString AppController::paperTranslationText(int paperId) const
{
    const QVariantMap paper = paperById(paperId);
    QString path = paper.value(QStringLiteral("translation_path")).toString();
    if (path.isEmpty()) {
        path = translationPathForPaper(paperId);
    }
    QString comparePath = path;
    comparePath.replace(QStringLiteral("_translation_zh.md"), QStringLiteral("_translation_compare.txt"));
    if (QFileInfo::exists(comparePath)) {
        path = comparePath;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QStringLiteral("尚未生成翻译对照，或翻译文件不存在。");
    }
    return QString::fromUtf8(file.readAll());
}

void AppController::updatePaperLevel(int paperId, const QString &level, const QString &source)
{
    execSql(QStringLiteral("UPDATE papers SET venue_level=?, level_source=?, updated_at=? WHERE id=?"),
            {level.trimmed(), source.trimmed(), nowIso(), paperId});
    refreshPapers();
}

void AppController::analyzePaper(int paperId)
{
    const QVariantMap paper = paperById(paperId);
    if (paper.isEmpty()) {
        return;
    }
    if (apiKey().isEmpty()) {
        setStatus(QStringLiteral("请先在设置中保存 DeepSeek API Key。"));
        return;
    }

    QString error;
    const QString fullText = paperTextForAnalysis(paperId, &error);
    if (!error.isEmpty()) {
        setStatus(error);
        return;
    }

    setStatus(QStringLiteral("正在检索公开论文元数据：%1").arg(valueToString(paper.value(QStringLiteral("title")))));
    lookupPublicationEvidence(valueToString(paper.value(QStringLiteral("title"))),
                              valueToString(paper.value(QStringLiteral("authors"))),
                              [=](const QString &evidence) {
        const QString prompt = QStringLiteral(
            "请分析下面这篇论文。要求：\n"
            "1. 先根据论文题名、作者、全文线索和公开检索证据给出期刊/会议级别标注候选，等级格式覆盖中科院分区、JCR SCI 分区、CCF A/B/C；无法确认必须说明。\n"
            "2. 必须基于全文，不得只读摘要。\n"
            "3. OpenAlex 等公开来源通常不直接提供中科院/JCR/CCF 等级，不能凭空补齐；只能在证据足够时标注，否则写“待人工核验”。\n"
            "4. 输出严格 JSON，字段为 title, authors, publication_level, level_evidence, summary, narrative, innovations, methods, uncertainty。\n"
            "5. innovations 为数组，每项包含 title, detail, source_section。\n\n"
            "论文文件名/题名：%1\n作者现有记录：%2\n公开检索证据：\n%3\n\n全文抽取内容：\n%4")
                .arg(valueToString(paper.value(QStringLiteral("title"))),
                     valueToString(paper.value(QStringLiteral("authors"))),
                     evidence,
                     clipped(fullText, MaxPaperChars));

        setStatus(QStringLiteral("正在调用 DeepSeek 分析论文：%1").arg(valueToString(paper.value(QStringLiteral("title")))));
        QJsonArray messages;
        messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                                    {QStringLiteral("content"), buildSystemPrompt(QStringLiteral("论文全文分析与等级检索标注"))}});
        messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), prompt}});

        callDeepSeek(messages, [=](const QString &content, const QString &apiError) {
        if (!apiError.isEmpty()) {
            setStatus(apiError);
            return;
        }

        QJsonParseError parseError;
        QJsonDocument doc = QJsonDocument::fromJson(content.toUtf8(), &parseError);
        if (!doc.isObject()) {
            const QRegularExpression jsonBlock(QStringLiteral("\\{[\\s\\S]*\\}"));
            const QRegularExpressionMatch match = jsonBlock.match(content);
            if (match.hasMatch()) {
                doc = QJsonDocument::fromJson(match.captured(0).toUtf8(), &parseError);
            }
        }

        if (!doc.isObject()) {
            execSql(QStringLiteral("UPDATE papers SET summary=?, status=?, updated_at=? WHERE id=?"),
                    {content, QStringLiteral("AI 已返回，但不是严格 JSON；已保存原文。"), nowIso(), paperId});
            refreshPapers();
            setStatus(QStringLiteral("AI 分析已保存为原文结果，请检查格式。"));
            return;
        }

        const QJsonObject obj = doc.object();
        const QJsonArray innovations = obj.value(QStringLiteral("innovations")).toArray();
        QString innovationText;
        for (const QJsonValue &value : innovations) {
            const QJsonObject item = value.toObject();
            innovationText += QStringLiteral("- %1：%2（%3）\n")
                                  .arg(item.value(QStringLiteral("title")).toString(),
                                       item.value(QStringLiteral("detail")).toString(),
                                       item.value(QStringLiteral("source_section")).toString());
        }

        execSql(QStringLiteral("UPDATE papers SET title=?, authors=?, venue_level=?, level_source=?, summary=?, narrative=?,"
                               "innovation_text=?, method_text=?, uncertainty=?, status=?, updated_at=? WHERE id=?"),
                {obj.value(QStringLiteral("title")).toString(valueToString(paper.value(QStringLiteral("title")))),
                 obj.value(QStringLiteral("authors")).toString(valueToString(paper.value(QStringLiteral("authors")))),
                 obj.value(QStringLiteral("publication_level")).toString(QStringLiteral("无法确认")),
                 obj.value(QStringLiteral("level_evidence")).toString(QStringLiteral("AI 未提供可靠证据")),
                 obj.value(QStringLiteral("summary")).toString(),
                 obj.value(QStringLiteral("narrative")).toString(),
                 innovationText.trimmed(),
                 obj.value(QStringLiteral("methods")).toString(),
                 obj.value(QStringLiteral("uncertainty")).toString(),
                 QStringLiteral("AI 分析完成，请人工核对等级与事实"),
                 nowIso(),
                 paperId});
        upsertInnovationCards(paperId, paper.value(QStringLiteral("group_id")).toInt(), innovations);
        refreshPapers();
        refreshInnovations();
        setStatus(QStringLiteral("论文分析完成：%1").arg(obj.value(QStringLiteral("title")).toString()));
        });
    });
}

int AppController::createPaperConversation(int paperId, const QString &title)
{
    const QVariantMap paper = paperById(paperId);
    if (paper.isEmpty()) {
        return -1;
    }
    const int id = insertAndReturnId(QStringLiteral("INSERT INTO conversations(context_type,context_id,title,created_at) VALUES('paper',?,?,?)"),
                                     {paperId, title.trimmed().isEmpty() ? QStringLiteral("论文问答") : title.trimmed(), nowIso()});
    setSelectedPaperId(paperId);
    setSelectedConversationId(id);
    refreshConversations();
    return id;
}

void AppController::sendPaperMessage(int conversationId, const QString &message)
{
    const QString clean = message.trimmed();
    if (clean.isEmpty()) {
        return;
    }
    if (apiKey().isEmpty()) {
        setStatus(QStringLiteral("请先在设置中保存 DeepSeek API Key。"));
        return;
    }

    const QVariantList rows = queryRows(QStringLiteral("SELECT context_id FROM conversations WHERE id=? AND context_type='paper'"), {conversationId});
    if (rows.isEmpty()) {
        return;
    }
    const int paperId = rows.first().toMap().value(QStringLiteral("context_id")).toInt();
    const QVariantMap paper = paperById(paperId);
    saveMessage(conversationId, QStringLiteral("user"), clean);
    refreshMessages();

    QString error;
    const QString fullText = paperTextForAnalysis(paperId, &error);
    if (!error.isEmpty()) {
        setStatus(error);
        return;
    }

    const QString context = QStringLiteral("当前论文：%1\n作者：%2\n等级记录：%3\n当前摘要：%4\n叙述思路：%5\n创新点：%6\n方法：%7\n全文：\n%8")
                                .arg(valueToString(paper.value(QStringLiteral("title"))),
                                     valueToString(paper.value(QStringLiteral("authors"))),
                                     valueToString(paper.value(QStringLiteral("venue_level"))),
                                     valueToString(paper.value(QStringLiteral("summary"))),
                                     valueToString(paper.value(QStringLiteral("narrative"))),
                                     valueToString(paper.value(QStringLiteral("innovation_text"))),
                                     valueToString(paper.value(QStringLiteral("method_text"))),
                                     clipped(fullText, MaxPaperChars));
    QJsonArray apiMessages = conversationMessagesForApi(conversationId,
        buildSystemPrompt(QStringLiteral("围绕单篇论文的持续问答。若你的回答发现当前条目摘要、叙述思路、创新点或方法需要更新，请在答案末尾附加 JSON：{\"suggested_updates\":{\"summary\":\"...\",\"narrative\":\"...\",\"innovation_text\":\"...\",\"method_text\":\"...\",\"uncertainty\":\"...\"}}。")));
    apiMessages.prepend(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                                    {QStringLiteral("content"), context}});

    setStatus(QStringLiteral("正在生成论文问答回复。"));
    callDeepSeek(apiMessages, [=](const QString &content, const QString &apiError) {
        if (!apiError.isEmpty()) {
            setStatus(apiError);
            return;
        }
        saveMessage(conversationId, QStringLiteral("assistant"), content);
        refreshMessages();

        const QVariantMap after = extractSuggestedAfter(content);
        if (!after.isEmpty()) {
            QVariantMap before;
            before.insert(QStringLiteral("summary"), paper.value(QStringLiteral("summary")));
            before.insert(QStringLiteral("narrative"), paper.value(QStringLiteral("narrative")));
            before.insert(QStringLiteral("innovation_text"), paper.value(QStringLiteral("innovation_text")));
            before.insert(QStringLiteral("method_text"), paper.value(QStringLiteral("method_text")));
            before.insert(QStringLiteral("uncertainty"), paper.value(QStringLiteral("uncertainty")));
            m_pendingSuggestedUpdate = after;
            emit paperUpdateSuggested(paperId, before, after);
        }
        setStatus(QStringLiteral("论文问答回复完成。"));
    });
}

void AppController::applySuggestedPaperUpdate(int paperId, const QVariantMap &after)
{
    execSql(QStringLiteral("UPDATE papers SET summary=COALESCE(NULLIF(?,''),summary), narrative=COALESCE(NULLIF(?,''),narrative),"
                           "innovation_text=COALESCE(NULLIF(?,''),innovation_text), method_text=COALESCE(NULLIF(?,''),method_text),"
                           "uncertainty=COALESCE(NULLIF(?,''),uncertainty), updated_at=? WHERE id=?"),
            {after.value(QStringLiteral("summary")).toString(),
             after.value(QStringLiteral("narrative")).toString(),
             after.value(QStringLiteral("innovation_text")).toString(),
             after.value(QStringLiteral("method_text")).toString(),
             after.value(QStringLiteral("uncertainty")).toString(),
             nowIso(),
             paperId});
    m_pendingSuggestedUpdate.clear();
    refreshPapers();
    setStatus(QStringLiteral("已应用 AI 建议的条目更新。"));
}

void AppController::rejectSuggestedPaperUpdate()
{
    m_pendingSuggestedUpdate.clear();
    setStatus(QStringLiteral("已保留原有论文条目信息。"));
}

void AppController::updateInnovationPosition(int innovationId, double x, double y)
{
    execSql(QStringLiteral("UPDATE innovations SET x=?, y=? WHERE id=?"), {x, y, innovationId});
}

void AppController::evaluateInnovationCombination(const QVariantList &innovationIds, const QString &tweak, const QVariantList &visiblePaperIds)
{
    if (m_selectedGroupId < 0 || innovationIds.size() < 2) {
        setStatus(QStringLiteral("请至少选择两个创新点卡片再组合。"));
        return;
    }
    if (claudeAuthToken().isEmpty()) {
        setStatus(QStringLiteral("请先在设置中保存 Claude Code 的 ANTHROPIC_AUTH_TOKEN。"));
        return;
    }

    QStringList ids;
    QStringList titles;
    QString prompt = selectedInnovationPrompt(innovationIds, tweak, &ids, &titles);
    if (prompt.isEmpty()) {
        setStatus(QStringLiteral("没有找到可评价的创新点卡片。"));
        return;
    }
    QStringList visiblePaperIdTexts;
    for (const QVariant &paperId : visiblePaperIds) {
        visiblePaperIdTexts << paperId.toString();
    }
    prompt += QStringLiteral("\n\n当前创新组合图中勾选显示的论文 ID：%1\n请把这视为用户当前图上筛选状态，并优先围绕这些论文对应的创新点解释图上组合关系；必要时可引用方向项目中的其他论文作为背景，但要明确说明。")
                  .arg(visiblePaperIdTexts.isEmpty() ? QStringLiteral("无") : visiblePaperIdTexts.join(QStringLiteral(", ")));

    const QString projectDir = syncClaudeProjectForGroup(m_selectedGroupId);
    if (projectDir.isEmpty()) {
        return;
    }

    const int combinationId = insertAndReturnId(QStringLiteral("INSERT INTO combinations(group_id,title,card_ids,tweak,evaluation,created_at) VALUES(?,?,?,?,?,?)"),
                                                {m_selectedGroupId,
                                                 titles.join(QStringLiteral(" + ")).left(160),
                                                 ids.join(QStringLiteral(",")),
                                                 tweak.trimmed(),
                                                 QStringLiteral("Claude Code 正在评价..."),
                                                 nowIso()});
    refreshCombinations();

    const int conversationId = insertAndReturnId(QStringLiteral("INSERT INTO conversations(context_type,context_id,title,created_at) VALUES('combination',?,?,?)"),
                                                 {combinationId, QStringLiteral("Claude 组合评价：%1").arg(titles.join(QStringLiteral(" + ")).left(80)), nowIso()});
    saveMessage(conversationId, QStringLiteral("user"), prompt);
    setSelectedConversationId(conversationId);

    setStatus(QStringLiteral("Claude Code 正在基于方向项目评价创新组合。"));
    callClaude(projectDir, prompt, QString(), [=](const QString &content, const QString &sessionId, const QString &apiError) {
        const QString evaluation = apiError.isEmpty() ? content : apiError;
        execSql(QStringLiteral("UPDATE combinations SET evaluation=? WHERE id=?"), {evaluation, combinationId});
        if (!sessionId.isEmpty()) {
            saveCombinationSessionId(combinationId, sessionId);
        }
        saveMessage(conversationId, QStringLiteral("assistant"), evaluation);
        setSelectedConversationId(conversationId);
        refreshCombinations();
        refreshMessages();
        setStatus(apiError.isEmpty() ? QStringLiteral("Claude 创新组合评价已完成并保存历史。") : QStringLiteral("Claude 创新组合评价失败，错误已保存。"));
    });
}

void AppController::sendCombinationFollowup(int combinationId, const QString &message)
{
    const QString clean = message.trimmed();
    if (clean.isEmpty()) {
        return;
    }
    if (claudeAuthToken().isEmpty()) {
        setStatus(QStringLiteral("请先在设置中保存 Claude Code 的 ANTHROPIC_AUTH_TOKEN。"));
        return;
    }
    const QString projectDir = syncClaudeProjectForGroup(m_selectedGroupId);
    if (projectDir.isEmpty()) {
        return;
    }
    QVariantList conversations = queryRows(QStringLiteral("SELECT id FROM conversations WHERE context_type='combination' AND context_id=? ORDER BY id DESC LIMIT 1"), {combinationId});
    int conversationId = conversations.isEmpty()
        ? insertAndReturnId(QStringLiteral("INSERT INTO conversations(context_type,context_id,title,created_at) VALUES('combination',?,?,?)"),
                            {combinationId, QStringLiteral("Claude 组合追问"), nowIso()})
        : conversations.first().toMap().value(QStringLiteral("id")).toInt();
    saveMessage(conversationId, QStringLiteral("user"), clean);
    setSelectedConversationId(conversationId);
    refreshMessages();

    const QVariantMap combo = queryRows(QStringLiteral("SELECT * FROM combinations WHERE id=?"), {combinationId}).value(0).toMap();
    const QString prompt = QStringLiteral("请继续围绕当前创新组合进行方向级追问。你必须读取/参考项目目录中的 CLAUDE.md、manifest.json、papers、innovations.json、combinations.json。"
                                          "不要虚构论文内容；不确定处必须说明。\n\n当前组合历史评价：\n%1\n\n用户追问：\n%2")
                               .arg(combo.value(QStringLiteral("evaluation")).toString(), clean);
    const QString sessionId = combinationConversationSessionId(combinationId);
    setStatus(QStringLiteral("Claude Code 正在继续组合对话。"));
    callClaude(projectDir, prompt, sessionId, [=](const QString &content, const QString &newSessionId, const QString &apiError) {
        const QString reply = apiError.isEmpty() ? content : apiError;
        saveMessage(conversationId, QStringLiteral("assistant"), reply);
        if (!newSessionId.isEmpty()) {
            saveCombinationSessionId(combinationId, newSessionId);
        }
        refreshMessages();
        refreshCombinations();
        setStatus(apiError.isEmpty() ? QStringLiteral("Claude 组合追问完成。") : QStringLiteral("Claude 组合追问失败，错误已保存。"));
    });
}

void AppController::deleteCombination(int combinationId)
{
    execSql(QStringLiteral("DELETE FROM combinations WHERE id=?"), {combinationId});
    execSql(QStringLiteral("DELETE FROM conversations WHERE context_type='combination' AND context_id=?"), {combinationId});
    refreshCombinations();
}

void AppController::openCombinationConversation(int combinationId)
{
    const QVariantList conversations = queryRows(QStringLiteral("SELECT id FROM conversations WHERE context_type='combination' AND context_id=? ORDER BY id DESC LIMIT 1"), {combinationId});
    if (conversations.isEmpty()) {
        setStatus(QStringLiteral("该组合还没有 Claude 对话历史。"));
        return;
    }
    setSelectedConversationId(conversations.first().toMap().value(QStringLiteral("id")).toInt());
}

QVariantMap AppController::currentPaper() const
{
    return paperById(m_selectedPaperId);
}

QVariantMap AppController::currentGroup() const
{
    return groupById(m_selectedGroupId);
}

void AppController::setStatus(const QString &message)
{
    m_statusMessage = message;
    emit statusMessageChanged();
}

QString AppController::nowIso() const
{
    return QDateTime::currentDateTime().toString(Qt::ISODate);
}

QString AppController::localPathFromUrl(const QString &fileUrl) const
{
    const QUrl url(fileUrl);
    return url.isLocalFile() ? url.toLocalFile() : fileUrl;
}

QString AppController::copyPaperIntoLibrary(const QString &sourcePath) const
{
    const QFileInfo info(sourcePath);
    const QString suffix = info.suffix().isEmpty() ? QStringLiteral("pdf") : info.suffix();
    const QString target = QDir(m_dataDir).filePath(QStringLiteral("papers/%1.%2").arg(QUuid::createUuid().toString(QUuid::WithoutBraces), suffix));
    if (!QFile::copy(sourcePath, target)) {
        return QString();
    }
    return target;
}

QString AppController::extractPdfText(const QString &pdfPath, QString *error) const
{
    QProcess process;
    const QString configured = pdftotextPath().trimmed();
    const QString tool = configured.isEmpty() ? discoveredPdfToTextTool() : configured;
    process.start(tool, {QStringLiteral("-layout"), QStringLiteral("-enc"), QStringLiteral("UTF-8"), pdfPath, QStringLiteral("-")});
    if (!process.waitForStarted(3000)) {
        if (error) {
            *error = QStringLiteral("无法启动 pdftotext。请确认本机已安装 Poppler，或在设置中填写 pdftotext.exe 完整路径。");
        }
        return QString();
    }
    if (!process.waitForFinished(120000)) {
        process.kill();
        if (error) {
            *error = QStringLiteral("PDF 全文抽取超时：%1").arg(pdfPath);
        }
        return QString();
    }
    const QString output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (output.isEmpty() && error) {
        *error = QStringLiteral("未能从 PDF 抽取可复制文本。pdftotext 输出：%1").arg(stderrText);
    }
    return output;
}

QString AppController::paperTextForAnalysis(int paperId, QString *error)
{
    const QVariantMap paper = paperById(paperId);
    QString fullText = paper.value(QStringLiteral("full_text")).toString();
    if (!fullText.trimmed().isEmpty()) {
        return fullText;
    }
    fullText = extractPdfText(paper.value(QStringLiteral("file_path")).toString(), error);
    if (!fullText.isEmpty()) {
        execSql(QStringLiteral("UPDATE papers SET full_text=?, status=?, updated_at=? WHERE id=?"),
                {fullText, QStringLiteral("全文抽取完成"), nowIso(), paperId});
        refreshPapers();
    }
    return fullText;
}

QString AppController::pageLabeledText(const QString &fullText) const
{
    const QString normalized = fullText;
    const QStringList pages = normalized.split(QChar::fromLatin1('\f'), Qt::KeepEmptyParts);
    QString labeled;
    int pageNumber = 1;
    for (const QString &page : pages) {
        const QString cleanPage = page.trimmed();
        if (cleanPage.isEmpty()) {
            ++pageNumber;
            continue;
        }
        labeled += QStringLiteral("第 %1 页\n%2\n\n").arg(pageNumber).arg(cleanPage);
        ++pageNumber;
    }
    if (labeled.trimmed().isEmpty()) {
        return QStringLiteral("第 1 页\n%1\n").arg(fullText.trimmed());
    }
    return labeled.trimmed();
}

QString AppController::translationPathForPaper(int paperId) const
{
    return QDir(m_dataDir).filePath(QStringLiteral("translations/paper_%1_translation_zh.md").arg(paperId));
}

QVariantMap AppController::paperById(int paperId) const
{
    const QVariantList rows = queryRows(QStringLiteral("SELECT * FROM papers WHERE id=?"), {paperId});
    return rows.isEmpty() ? QVariantMap() : rows.first().toMap();
}

QVariantMap AppController::groupById(int groupId) const
{
    const QVariantList rows = queryRows(QStringLiteral("SELECT * FROM groups WHERE id=?"), {groupId});
    return rows.isEmpty() ? QVariantMap() : rows.first().toMap();
}

QVariantList AppController::queryRows(const QString &sql, const QVariantList &binds) const
{
    QVariantList rows;
    QSqlQuery query(m_db);
    query.prepare(sql);
    for (const QVariant &bind : binds) {
        query.addBindValue(bind);
    }
    if (!query.exec()) {
        return rows;
    }
    while (query.next()) {
        QVariantMap row;
        const QSqlRecord record = query.record();
        for (int i = 0; i < record.count(); ++i) {
            row.insert(record.fieldName(i), query.value(i));
        }
        rows.append(row);
    }
    return rows;
}

bool AppController::execSql(const QString &sql, const QVariantList &binds)
{
    QSqlQuery query(m_db);
    query.prepare(sql);
    for (const QVariant &bind : binds) {
        query.addBindValue(bind);
    }
    const bool ok = query.exec();
    if (!ok) {
        setStatus(QStringLiteral("数据库操作失败：%1").arg(query.lastError().text()));
    }
    return ok;
}

int AppController::insertAndReturnId(const QString &sql, const QVariantList &binds)
{
    QSqlQuery query(m_db);
    query.prepare(sql);
    for (const QVariant &bind : binds) {
        query.addBindValue(bind);
    }
    if (!query.exec()) {
        setStatus(QStringLiteral("数据库写入失败：%1").arg(query.lastError().text()));
        return -1;
    }
    return query.lastInsertId().toInt();
}

void AppController::callDeepSeek(const QJsonArray &messages, const std::function<void(const QString &, const QString &)> &callback)
{
    QNetworkRequest request(QUrl(QStringLiteral("https://api.deepseek.com/chat/completions")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(apiKey()).toUtf8());

    QJsonObject payload;
    payload.insert(QStringLiteral("model"), model());
    payload.insert(QStringLiteral("messages"), messages);
    payload.insert(QStringLiteral("temperature"), 0.2);
    payload.insert(QStringLiteral("stream"), false);

    QNetworkReply *reply = m_network.post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        const QByteArray bytes = reply->readAll();
        const QString networkError = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();
        if (!networkError.isEmpty()) {
            callback(QString(), QStringLiteral("DeepSeek 请求失败：%1\n%2").arg(networkError, QString::fromUtf8(bytes)));
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(bytes);
        const QJsonArray choices = doc.object().value(QStringLiteral("choices")).toArray();
        if (choices.isEmpty()) {
            callback(QString(), QStringLiteral("DeepSeek 返回格式异常：%1").arg(QString::fromUtf8(bytes)));
            return;
        }
        const QString content = choices.first().toObject().value(QStringLiteral("message")).toObject().value(QStringLiteral("content")).toString();
        callback(content, QString());
    });
}

void AppController::callClaude(const QString &projectDir, const QString &prompt, const QString &resumeSessionId,
                               const std::function<void(const QString &, const QString &, const QString &)> &callback)
{
    QProcess *process = new QProcess(this);
    process->setWorkingDirectory(projectDir);
    process->setProcessEnvironment(claudeEnvironment());

    QStringList arguments;
    arguments << QStringLiteral("-p") << prompt << QStringLiteral("--output-format") << QStringLiteral("json");
    if (!resumeSessionId.trimmed().isEmpty()) {
        arguments << QStringLiteral("--resume") << resumeSessionId.trimmed();
    }

    const QString tool = discoveredClaudeTool(claudePath());
    QString program = tool;
    QStringList processArguments = arguments;
    QString launchDescription = tool;

    const QString lowerTool = tool.toLower();
    if (lowerTool.endsWith(QStringLiteral(".cmd")) || lowerTool.endsWith(QStringLiteral(".bat")) || tool == QStringLiteral("claude")) {
        program = QStringLiteral("cmd.exe");
        processArguments = {QStringLiteral("/D"), QStringLiteral("/C"), QStringLiteral("call"), tool};
        processArguments.append(arguments);
        launchDescription = QStringLiteral("%1 /D /C call %2").arg(program, tool);
    } else if (lowerTool.endsWith(QStringLiteral(".ps1"))) {
        program = QStringLiteral("powershell.exe");
        processArguments = {QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"), QStringLiteral("-File"), tool};
        processArguments.append(arguments);
        launchDescription = QStringLiteral("%1 -File %2").arg(program, tool);
    }

    connect(process, &QProcess::finished, this, [process, callback, launchDescription](int exitCode, QProcess::ExitStatus exitStatus) {
        const QString stdoutText = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        const QString stderrText = QString::fromUtf8(process->readAllStandardError()).trimmed();
        process->deleteLater();

        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            callback(QString(), QString(), QStringLiteral("Claude Code 调用失败：exit=%1\n启动入口：%2\n%3\n%4").arg(exitCode).arg(launchDescription, stderrText, stdoutText));
            return;
        }

        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(stdoutText.toUtf8(), &parseError);
        if (!doc.isObject()) {
            callback(stdoutText, QString(), QString());
            return;
        }

        const QJsonObject obj = doc.object();
        QString result = obj.value(QStringLiteral("result")).toString();
        if (result.isEmpty()) {
            result = obj.value(QStringLiteral("content")).toString();
        }
        if (result.isEmpty()) {
            const QJsonArray messages = obj.value(QStringLiteral("messages")).toArray();
            for (const QJsonValue &value : messages) {
                const QJsonObject message = value.toObject();
                if (message.value(QStringLiteral("role")).toString() == QStringLiteral("assistant")) {
                    result += message.value(QStringLiteral("content")).toString() + QStringLiteral("\n");
                }
            }
        }
        if (result.trimmed().isEmpty()) {
            result = stdoutText;
        }

        QString sessionId = obj.value(QStringLiteral("session_id")).toString();
        if (sessionId.isEmpty()) {
            sessionId = obj.value(QStringLiteral("sessionId")).toString();
        }
        callback(result.trimmed(), sessionId, QString());
    });

    process->start(program, processArguments);
    if (!process->waitForStarted(5000)) {
        const QString error = process->errorString();
        process->deleteLater();
        callback(QString(), QString(), QStringLiteral("无法启动 Claude Code：%1。\n已尝试入口：%2\n请在设置中填写 claude.exe / claude.cmd 的完整路径。").arg(error, launchDescription));
    }
}

QProcessEnvironment AppController::claudeEnvironment() const
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("ANTHROPIC_BASE_URL"), claudeBaseUrl());
    env.insert(QStringLiteral("ANTHROPIC_AUTH_TOKEN"), claudeAuthToken());
    env.insert(QStringLiteral("ANTHROPIC_MODEL"), claudeModel());
    env.insert(QStringLiteral("ANTHROPIC_DEFAULT_OPUS_MODEL"), claudeModel());
    env.insert(QStringLiteral("ANTHROPIC_DEFAULT_SONNET_MODEL"), claudeSonnetModel());
    env.insert(QStringLiteral("ANTHROPIC_DEFAULT_HAIKU_MODEL"), claudeHaikuModel());
    env.insert(QStringLiteral("CLAUDE_CODE_SUBAGENT_MODEL"), claudeSubagentModel());
    env.insert(QStringLiteral("CLAUDE_CODE_EFFORT_LEVEL"), claudeEffortLevel());
    return env;
}

QString AppController::claudeProjectDirForGroup(int groupId) const
{
    if (groupId <= 0) {
        return QString();
    }
    return QDir(m_dataDir).filePath(QStringLiteral("agent_projects/group_%1").arg(groupId));
}

QString AppController::syncClaudeProjectForGroup(int groupId)
{
    if (groupId <= 0) {
        setStatus(QStringLiteral("请先选择一个方向分组。"));
        return QString();
    }

    const QVariantMap group = groupById(groupId);
    const QString projectDir = claudeProjectDirForGroup(groupId);
    QDir dir(projectDir);
    dir.mkpath(QStringLiteral("."));
    dir.mkpath(QStringLiteral("papers"));
    dir.mkpath(QStringLiteral("summaries"));

    const QString claudeMd = QStringLiteral(
        "# PaperLearning Direction Agent\n\n"
        "方向名称：%1\n\n方向说明：%2\n\n"
        "你是该方向的长期论文统筹 Agent。必须优先读取本项目目录内的 manifest.json、papers/*.md、innovations.json、combinations.json，并在回答中区分：论文全文事实、用户假设、你的推理、需要外部检索核验的信息。\n\n"
        "除非文件中存在依据，不得编造论文内容、作者、实验结果、期刊会议等级或创新点来源。\n\n"
        "## reviewer_skill\n\n%3\n")
                                  .arg(group.value(QStringLiteral("name")).toString(),
                                       group.value(QStringLiteral("description")).toString(),
                                       reviewerPolicy());
    writeTextFile(dir.filePath(QStringLiteral("CLAUDE.md")), claudeMd);

    const QVariantList papers = queryRows(QStringLiteral("SELECT * FROM papers WHERE group_id=? ORDER BY id ASC"), {groupId});
    QJsonArray paperManifest;
    for (const QVariant &paperValue : papers) {
        const QVariantMap paper = paperValue.toMap();
        const int paperId = paper.value(QStringLiteral("id")).toInt();
        QString error;
        QString fullText = paper.value(QStringLiteral("full_text")).toString();
        if (fullText.trimmed().isEmpty()) {
            fullText = paperTextForAnalysis(paperId, &error);
        }

        QJsonObject paperObj;
        paperObj.insert(QStringLiteral("id"), paperId);
        paperObj.insert(QStringLiteral("title"), paper.value(QStringLiteral("title")).toString());
        paperObj.insert(QStringLiteral("authors"), paper.value(QStringLiteral("authors")).toString());
        paperObj.insert(QStringLiteral("venue_level"), paper.value(QStringLiteral("venue_level")).toString());
        paperObj.insert(QStringLiteral("level_source"), paper.value(QStringLiteral("level_source")).toString());
        paperObj.insert(QStringLiteral("file"), QStringLiteral("papers/paper_%1.md").arg(paperId));
        paperObj.insert(QStringLiteral("full_text_available"), !fullText.trimmed().isEmpty());
        if (!error.isEmpty()) {
            paperObj.insert(QStringLiteral("extraction_error"), error);
        }
        paperManifest.append(paperObj);

        const QString paperMd = QStringLiteral(
            "# %1\n\n"
            "- Paper ID: %2\n- Authors: %3\n- Venue/Level: %4\n- Level Evidence: %5\n- Original File: %6\n\n"
            "## Summary\n%7\n\n## Narrative\n%8\n\n## Innovations\n%9\n\n## Methods\n%10\n\n## Uncertainty\n%11\n\n## Full Text\n%12\n")
                                    .arg(paper.value(QStringLiteral("title")).toString(),
                                         QString::number(paperId),
                                         paper.value(QStringLiteral("authors")).toString(),
                                         paper.value(QStringLiteral("venue_level")).toString(),
                                         paper.value(QStringLiteral("level_source")).toString(),
                                         paper.value(QStringLiteral("file_path")).toString(),
                                         paper.value(QStringLiteral("summary")).toString(),
                                         paper.value(QStringLiteral("narrative")).toString(),
                                         paper.value(QStringLiteral("innovation_text")).toString(),
                                         paper.value(QStringLiteral("method_text")).toString(),
                                         paper.value(QStringLiteral("uncertainty")).toString(),
                                         fullText.isEmpty() ? QStringLiteral("全文尚未抽取或抽取失败。") : fullText);
        writeTextFile(dir.filePath(QStringLiteral("papers/paper_%1.md").arg(paperId)), paperMd);
    }

    QJsonObject manifest;
    manifest.insert(QStringLiteral("group_id"), groupId);
    manifest.insert(QStringLiteral("group_name"), group.value(QStringLiteral("name")).toString());
    manifest.insert(QStringLiteral("description"), group.value(QStringLiteral("description")).toString());
    manifest.insert(QStringLiteral("synced_at"), nowIso());
    manifest.insert(QStringLiteral("papers"), paperManifest);
    writeTextFile(dir.filePath(QStringLiteral("manifest.json")), QString::fromUtf8(QJsonDocument(manifest).toJson(QJsonDocument::Indented)));

    const QVariantList innovations = queryRows(QStringLiteral("SELECT i.*, 'I-' || i.id AS stable_label, p.title AS paper_title FROM innovations i JOIN papers p ON p.id=i.paper_id WHERE i.group_id=? ORDER BY i.id ASC"), {groupId});
    writeTextFile(dir.filePath(QStringLiteral("innovations.json")),
                  QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList(innovations)).toJson(QJsonDocument::Indented)));

    const QVariantList combinations = queryRows(QStringLiteral("SELECT * FROM combinations WHERE group_id=? ORDER BY id ASC"), {groupId});
    writeTextFile(dir.filePath(QStringLiteral("combinations.json")),
                  QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList(combinations)).toJson(QJsonDocument::Indented)));

    return projectDir;
}

QString AppController::selectedInnovationPrompt(const QVariantList &innovationIds, const QString &tweak, QStringList *ids, QStringList *titles) const
{
    QStringList idList;
    for (const QVariant &id : innovationIds) {
        idList << QString::number(id.toInt());
    }
    if (idList.isEmpty()) {
        return QString();
    }

    const QVariantList cards = queryRows(QStringLiteral("SELECT i.*, 'I-' || i.id AS stable_label, p.title AS paper_title FROM innovations i JOIN papers p ON p.id=i.paper_id "
                                                        "WHERE i.id IN (%1)").arg(idList.join(',')));
    QString cardText;
    for (const QVariant &cardValue : cards) {
        const QVariantMap card = cardValue.toMap();
        if (ids) {
            ids->append(card.value(QStringLiteral("id")).toString());
        }
        if (titles) {
            titles->append(card.value(QStringLiteral("title")).toString());
        }
        const QString label = card.value(QStringLiteral("stable_label")).toString().isEmpty()
            ? QStringLiteral("I-%1").arg(card.value(QStringLiteral("id")).toString())
            : card.value(QStringLiteral("stable_label")).toString();
        cardText += QStringLiteral("卡片编号 %1（数据库 ID %2）：%3\n来源论文：%4\n位置：%5\n内容：%6\n\n")
                        .arg(label,
                             card.value(QStringLiteral("id")).toString(),
                             card.value(QStringLiteral("title")).toString(),
                             card.value(QStringLiteral("paper_title")).toString(),
                             card.value(QStringLiteral("source_section")).toString(),
                             card.value(QStringLiteral("detail")).toString());
    }
    if (cardText.trimmed().isEmpty()) {
        return QString();
    }

    return QStringLiteral(
        "请作为方向级论文统筹 Agent，基于当前项目目录中的全部论文全文、创新点稳定编号和历史资料，评价以下创新点组合。\n\n"
        "必须读取/参考：CLAUDE.md、manifest.json、papers/*.md、innovations.json、combinations.json。\n"
        "回答中引用创新点时必须使用图上显示的稳定编号，例如 I-23。不要自行重排编号。\n"
        "请重点说明：创新性、可行度、实现难度、大体实现方法、验证路线、潜在审稿质疑、与本方向已有论文的关系、事实不确定性。\n"
        "不得只评价卡片文字；必须结合该方向下所有已导入论文的全文和结构化信息。\n\n"
        "用户微调想法：%1\n\n选中的创新点：\n%2")
        .arg(tweak.trimmed().isEmpty() ? QStringLiteral("无") : tweak.trimmed(), cardText.trimmed());
}

QString AppController::combinationConversationSessionId(int combinationId) const
{
    const QVariantList rows = queryRows(QStringLiteral("SELECT claude_session_id FROM combinations WHERE id=?"), {combinationId});
    return rows.isEmpty() ? QString() : rows.first().toMap().value(QStringLiteral("claude_session_id")).toString();
}

void AppController::saveCombinationSessionId(int combinationId, const QString &sessionId)
{
    if (sessionId.trimmed().isEmpty()) {
        return;
    }
    execSql(QStringLiteral("UPDATE combinations SET claude_session_id=? WHERE id=?"), {sessionId.trimmed(), combinationId});
}

void AppController::lookupPublicationEvidence(const QString &title, const QString &authors, const std::function<void(const QString &)> &callback)
{
    QUrl url(QStringLiteral("https://api.openalex.org/works"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("search"), title);
    query.addQueryItem(QStringLiteral("per-page"), QStringLiteral("3"));
    query.addQueryItem(QStringLiteral("mailto"), QStringLiteral("local-paper-learning@example.com"));
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PaperLearning/0.1 local research assistant"));
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, title, authors, callback]() {
        const QByteArray bytes = reply->readAll();
        const QString networkError = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();
        if (!networkError.isEmpty()) {
            callback(QStringLiteral("OpenAlex 检索失败：%1。题名：%2；作者记录：%3。等级与出处必须待人工核验。")
                         .arg(networkError, title, authors));
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(bytes);
        const QJsonArray results = doc.object().value(QStringLiteral("results")).toArray();
        if (results.isEmpty()) {
            callback(QStringLiteral("OpenAlex 未检索到高置信候选。题名：%1；作者记录：%2。").arg(title, authors));
            return;
        }

        QString evidence;
        int index = 1;
        for (const QJsonValue &value : results) {
            const QJsonObject work = value.toObject();
            const QJsonObject primary = work.value(QStringLiteral("primary_location")).toObject();
            const QJsonObject source = primary.value(QStringLiteral("source")).toObject();
            QStringList authorNames;
            const QJsonArray auths = work.value(QStringLiteral("authorships")).toArray();
            for (int i = 0; i < auths.size() && i < 6; ++i) {
                authorNames << auths.at(i).toObject().value(QStringLiteral("author")).toObject().value(QStringLiteral("display_name")).toString();
            }
            evidence += QStringLiteral("候选 %1\n题名：%2\n作者：%3\n年份：%4\nDOI：%5\n来源：%6\n来源类型：%7\nOpenAlex：%8\n\n")
                            .arg(index++)
                            .arg(work.value(QStringLiteral("display_name")).toString())
                            .arg(authorNames.join(QStringLiteral("; ")))
                            .arg(work.value(QStringLiteral("publication_year")).toInt())
                            .arg(work.value(QStringLiteral("doi")).toString())
                            .arg(source.value(QStringLiteral("display_name")).toString())
                            .arg(source.value(QStringLiteral("type")).toString())
                            .arg(work.value(QStringLiteral("id")).toString());
        }
        callback(evidence.trimmed());
    });
}

void AppController::upsertInnovationCards(int paperId, int groupId, const QJsonArray &innovations)
{
    execSql(QStringLiteral("DELETE FROM innovations WHERE paper_id=?"), {paperId});
    int index = 0;
    for (const QJsonValue &value : innovations) {
        const QJsonObject item = value.toObject();
        const QString title = item.value(QStringLiteral("title")).toString();
        if (title.trimmed().isEmpty()) {
            continue;
        }
        insertAndReturnId(QStringLiteral("INSERT INTO innovations(group_id,paper_id,title,detail,source_section,x,y,created_at) VALUES(?,?,?,?,?,?,?,?)"),
                          {groupId,
                           paperId,
                           title,
                           item.value(QStringLiteral("detail")).toString(),
                           item.value(QStringLiteral("source_section")).toString(),
                           80 + (index % 4) * 230,
                           80 + (index / 4) * 160,
                           nowIso()});
        ++index;
    }
}

void AppController::saveMessage(int conversationId, const QString &role, const QString &content)
{
    insertAndReturnId(QStringLiteral("INSERT INTO messages(conversation_id,role,content,created_at) VALUES(?,?,?,?)"),
                      {conversationId, role, content, nowIso()});
}

QJsonArray AppController::conversationMessagesForApi(int conversationId, const QString &systemContext) const
{
    QJsonArray result;
    result.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), systemContext}});
    const QVariantList rows = queryRows(QStringLiteral("SELECT role, content FROM messages WHERE conversation_id=? ORDER BY id ASC LIMIT 30"), {conversationId});
    for (const QVariant &rowValue : rows) {
        const QVariantMap row = rowValue.toMap();
        result.append(QJsonObject{{QStringLiteral("role"), row.value(QStringLiteral("role")).toString()},
                                  {QStringLiteral("content"), row.value(QStringLiteral("content")).toString()}});
    }
    return result;
}

QString AppController::buildSystemPrompt(const QString &taskContext) const
{
    return QStringLiteral("%1\n\n当前任务：%2\n请在回复末尾进行简短自检，列出无法确认、证据不足、需联网核验的位置。")
        .arg(reviewerPolicy(), taskContext);
}

QVariantMap AppController::extractSuggestedAfter(const QString &content) const
{
    const QRegularExpression re(QStringLiteral("\\{\\s*\"suggested_updates\"\\s*:\\s*\\{[\\s\\S]*\\}\\s*\\}"));
    const QRegularExpressionMatch match = re.match(content);
    if (!match.hasMatch()) {
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(match.captured(0).toUtf8());
    const QJsonObject obj = doc.object().value(QStringLiteral("suggested_updates")).toObject();
    QVariantMap map;
    for (const QString &key : obj.keys()) {
        map.insert(key, obj.value(key).toString());
    }
    return map;
}
